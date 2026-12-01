/*
 * XML-детектор и фильтр на XDP: ищет XML в прикладной нагрузке IPv4 TCP/UDP.
 * Режим block_mode=1 отбрасывает такие пакеты, 0 — только сообщает о них.
 *
 * Нагрузка разбирается конечным автоматом по одному байту (bpf_loop). Для TCP
 * состояние автомата переносится между идущими подряд сегментами, поэтому
 * сигнатура, разрезанная на несколько пакетов, тоже находится.
 */
#include <linux/bpf.h>
#include <linux/if_ether.h>
#include <linux/in.h>
#include <linux/ip.h>
#include <linux/tcp.h>
#include <linux/udp.h>

#include "../common/lab_common.h"
#include "../common/lab_common.h"
#include "xml.h"

#define IP_MF 0x2000
#define IP_OFFSET 0x1fff
#define SCAN_MASK 0x7fff /* предел смещения внутри пакета, виден verifier'у */

volatile __u32 block_mode = 1;

/* Состояние автомата. Целиком из байт: никакого выравнивания и дыр. */
struct scan_state {
  __u8 decl;      /* сколько символов "<?xml" уже совпало (5 = ждём пробел) */
  __u8 header;    /* сколько символов "\ncontent-type:" совпало */
  __u8 in_ctype;  /* читаем значение Content-Type */
  __u8 subtype;   /* 0; 1 после '/' или '+'; 2 после x; 3 после xm */
  __u8 crlf;      /* сколько символов "\r\n\r\n" совпало */
  __u8 doc;       /* разбор начала документа, см. enum doc_state */
  __u8 name_len;  /* длина имени корневого элемента (с насыщением) */
  __u8 html;      /* сколько первых символов имени совпало с "html" */
  __u8 first;     /* первый байт документа — для UTF-16 BOM */
};

enum doc_state {
  DOC_OFF,      /* не в начале документа */
  DOC_START,    /* ждём BOM, пробелы или '<' */
  DOC_BOM8_1,   /* видели EF */
  DOC_BOM8_2,   /* видели EF BB */
  DOC_BOM16_1,  /* видели FF или FE */
  DOC_BOM16_2,  /* видели полный BOM UTF-16 */
  DOC_BOM16_3,  /* BE: после BOM идёт 00 */
  DOC_LT,       /* видели '<' */
  DOC_NAME,     /* читаем имя элемента */
};

struct flow_key {
  __u32 saddr, daddr;
  __u16 sport, dport;
};

struct flow_state {
  __u32 next_seq;
  struct scan_state s;
};

struct work {
  struct scan_state s;
  __u32 reason;
  __u32 match_offset;
};

SEC("maps") struct map_def flows = {
    .type = BPF_MAP_TYPE_LRU_HASH,
    .key_size = sizeof(struct flow_key),
    .value_size = sizeof(struct flow_state),
    .max_entries = 16384,
};
SEC("maps") struct map_def scratch = {
    .type = BPF_MAP_TYPE_PERCPU_ARRAY,
    .key_size = sizeof(__u32),
    .value_size = sizeof(struct work),
    .max_entries = 1,
};
SEC("maps") struct map_def counters = {
    .type = BPF_MAP_TYPE_ARRAY,
    .key_size = sizeof(__u32),
    .value_size = sizeof(__u64),
    .max_entries = CNT_MAX,
};
SEC("maps") struct map_def events = {
    .type = BPF_MAP_TYPE_RINGBUF,
    .max_entries = RINGBUF_SIZE,
};

static __always_inline void count(__u32 idx) {
  __u64 *v = bpf_map_lookup_elem(&counters, &idx);
  if (v)
    __sync_fetch_and_add(v, 1);
}

static __always_inline int is_space(__u8 c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
static __always_inline __u8 lower(__u8 c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
static __always_inline int name_start(__u8 c) {
  return (lower(c) >= 'a' && lower(c) <= 'z') || c == '_' || c == ':';
}
static __always_inline int name_char(__u8 c) {
  return name_start(c) || (c >= '0' && c <= '9') || c == '-' || c == '.';
}

static __always_inline int step_declaration(struct scan_state *s, __u8 c) {
  static const char pat[8] = {'<', '?', 'x', 'm', 'l'};
  __u32 n = s->decl;
  if (n >= 5) {
    s->decl = c == '<';
    return is_space(c);
  }
  s->decl = c == (__u8)pat[n & 7] ? n + 1 : (c == '<');
  return 0;
}

static __always_inline int step_content_type(struct scan_state *s, __u8 c) {
  static const char pat[16] = {'\n', 'c', 'o', 'n', 't', 'e', 'n', 't', '-', 't', 'y', 'p', 'e', ':'};
  __u8 l = lower(c);

  if (s->in_ctype) {
    if (c == '\r' || c == '\n') {
      s->in_ctype = 0;
      s->subtype = 0;
    } else {
      if (s->subtype == 3 && l == 'l')
        return 1;
      if (c == '/' || c == '+')
        s->subtype = 1;
      else if (s->subtype == 1 && l == 'x')
        s->subtype = 2;
      else if (s->subtype == 2 && l == 'm')
        s->subtype = 3;
      else
        s->subtype = 0;
      return 0;
    }
  }
  __u32 n = s->header;
  if (n < 14 && l == (__u8)pat[n & 15])
    n++;
  else
    n = c == '\n';
  if (n == 14) {
    s->in_ctype = 1;
    n = 0;
  }
  s->header = n;
  return 0;
}

static __always_inline int step_document(struct scan_state *s, __u8 c) {
  switch (s->doc) {
  case DOC_START:
    if (c == '<')
      s->doc = DOC_LT;
    else if (c == 0xEF)
      s->doc = DOC_BOM8_1;
    else if (c == 0xFF || c == 0xFE) {
      s->first = c;
      s->doc = DOC_BOM16_1;
    } else if (!is_space(c))
      s->doc = DOC_OFF;
    break;
  case DOC_BOM8_1:
    s->doc = c == 0xBB ? DOC_BOM8_2 : DOC_OFF;
    break;
  case DOC_BOM8_2:
    s->doc = c == 0xBF ? DOC_START : DOC_OFF;
    break;
  case DOC_BOM16_1:
    s->doc = (c == (s->first ^ 1)) ? DOC_BOM16_2 : DOC_OFF;
    break;
  case DOC_BOM16_2:
    if (s->first == 0xFF && c == '<') /* little-endian: 3C 00 */
      return XML_UTF16;
    s->doc = (s->first == 0xFE && c == 0) ? DOC_BOM16_3 : DOC_OFF;
    break;
  case DOC_BOM16_3: /* big-endian: 00 3C */
    s->doc = DOC_OFF;
    if (c == '<')
      return XML_UTF16;
    break;
  case DOC_LT:
    if (name_start(c)) {
      s->doc = DOC_NAME;
      s->name_len = 1;
      s->html = lower(c) == 'h';
    } else
      s->doc = DOC_OFF; /* "<?", "<!", "<34>" syslog и т. п. */
    break;
  case DOC_NAME:
    if (name_char(c)) {
      static const char html[4] = {'h', 't', 'm', 'l'};
      if (s->html == s->name_len && s->html < 4 && lower(c) == (__u8)html[s->html & 3])
        s->html++;
      if (s->name_len < 255)
        s->name_len++;
    } else {
      s->doc = DOC_OFF;
      if ((is_space(c) || c == '>' || c == '/') && !(s->name_len == 4 && s->html == 4))
        return XML_ROOT_ELEMENT;
    }
    break;
  }
  return 0;
}

struct loop_ctx {
  void *data;
  void *data_end;
  struct work *w;
  __u32 offset; /* начало нагрузки в пакете */
};

/* Обработка одного байта. Возврат 1 прекращает bpf_loop. */
static long scan_byte(__u32 i, void *arg) {
  struct loop_ctx *lc = arg;
  void *data = lc->data;
  void *data_end = lc->data_end;
  __u32 pos = lc->offset + i;
  if (pos > SCAN_MASK)
    return 1;
  __u8 *p = data + (pos & SCAN_MASK);
  if ((void *)(p + 1) > data_end)
    return 1;

  __u8 c = *p;
  struct work *w = lc->w;
  struct scan_state *s = &w->s;
  __u32 reason = 0;

  if (step_declaration(s, c))
    reason = XML_DECLARATION;
  if (step_content_type(s, c) && !reason)
    reason = XML_CONTENT_TYPE;
  if (s->doc != DOC_OFF) {
    __u32 r = step_document(s, c);
    if (r && !reason)
      reason = r;
  }
  /* Пустая строка HTTP: дальше начинается тело, то есть новый документ. */
  __u32 n = s->crlf;
  __u8 want = (n & 1) ? '\n' : '\r';
  n = c == want ? n + 1 : (c == '\r');
  if (n == 4) {
    s->doc = DOC_START;
    n = 0;
  }
  s->crlf = n;

  if (reason) {
    w->reason = reason;
    w->match_offset = i;
    return 1;
  }
  return 0;
}

SEC("xdp")
int xml_filter(struct xdp_md *ctx) {
  void *data = (void *)(long)ctx->data;
  void *data_end = (void *)(long)ctx->data_end;

  struct ethhdr *eth = data;
  if ((void *)(eth + 1) > data_end)
    return XDP_PASS;
  __u32 off = sizeof(*eth);
  __u16 proto = eth->h_proto;
  if (proto == __builtin_bswap16(ETH_P_8021Q)) { /* один тег VLAN */
    __u16 *inner = data + off + 2;
    if ((void *)(inner + 1) > data_end)
      return XDP_PASS;
    proto = *inner;
    off += 4;
  }
  if (proto != __builtin_bswap16(ETH_P_IP))
    return XDP_PASS;

  struct iphdr *ip = data + off;
  if ((void *)(ip + 1) > data_end || ip->version != 4)
    return XDP_PASS;
  __u32 ihl = ip->ihl * 4;
  __u32 total = __builtin_bswap16(ip->tot_len);
  if (ihl < sizeof(*ip) || total < ihl)
    return XDP_PASS;
  __u8 l4 = ip->protocol;
  if (l4 != IPPROTO_TCP && l4 != IPPROTO_UDP)
    return XDP_PASS;

  struct xml_event ev = {.saddr = ip->saddr, .daddr = ip->daddr, .protocol = l4};
  __u32 payload = off + ihl;
  __u32 len = total - ihl; /* по длине из IP: хвост-паддинг Ethernet не смотрим */
  __u32 seq = 0;
  int tcp_stream = 0, syn = 0;

  if (!(__builtin_bswap16(ip->frag_off) & IP_OFFSET)) { /* есть заголовок L4 */
    if (l4 == IPPROTO_TCP) {
      struct tcphdr *th = data + (payload & 0xff);
      if ((void *)(th + 1) > data_end)
        return XDP_PASS;
      __u32 doff = th->doff * 4;
      if (doff < sizeof(*th) || doff > len)
        return XDP_PASS;
      ev.sport = __builtin_bswap16(th->source);
      ev.dport = __builtin_bswap16(th->dest);
      seq = __builtin_bswap32(th->seq);
      syn = th->syn;
      payload += doff;
      len -= doff;
      /* Первый фрагмент не несёт весь сегмент: состояние потока не ведём. */
      tcp_stream = !(__builtin_bswap16(ip->frag_off) & IP_MF);
    } else {
      struct udphdr *uh = data + (payload & 0xff);
      if ((void *)(uh + 1) > data_end || len < sizeof(*uh))
        return XDP_PASS;
      ev.sport = __builtin_bswap16(uh->source);
      ev.dport = __builtin_bswap16(uh->dest);
      payload += sizeof(*uh);
      len -= sizeof(*uh);
    }
  }

  struct flow_key key = {ev.saddr, ev.daddr, ev.sport, ev.dport};
  if (tcp_stream && syn) {
    /* Новое соединение: данные начнутся с seq+1 и с начала документа. */
    struct flow_state fresh = {.next_seq = seq + 1, .s = {.header = 1, .doc = DOC_START}};
    bpf_map_update_elem(&flows, &key, &fresh, BPF_ANY);
    seq++; /* на случай данных в самом SYN (TCP Fast Open) */
  }
  if (len == 0 || len > SCAN_MASK)
    return XDP_PASS;

  __u32 zero = 0;
  struct work *w = bpf_map_lookup_elem(&scratch, &zero);
  if (!w)
    return XDP_PASS;
  w->reason = 0;
  w->match_offset = 0;
  /* Начальное состояние: «начало строки» и «начало документа». */
  __builtin_memset(&w->s, 0, sizeof(w->s));
  w->s.header = 1;

  /* IP-фрагмент без заголовка L4 не может быть началом документа. */
  int start_of_doc = !(__builtin_bswap16(ip->frag_off) & IP_OFFSET);
  int save = 0;
  if (tcp_stream) {
    struct flow_state *f = bpf_map_lookup_elem(&flows, &key);
    if (!f) {
      save = 1; /* первый увиденный сегмент потока */
    } else if (f->next_seq == seq) {
      w->s = f->s; /* продолжение потока */
      start_of_doc = 0;
      save = 1;
    } else {
      /* Разрыв (новее ожидаемого) — синхронизируемся заново. Старые данные
       * (повторная передача) проверяем, но состояние не трогаем. */
      start_of_doc = 0;
      save = (__s32)(seq - f->next_seq) > 0;
    }
  }
  if (start_of_doc)
    w->s.doc = DOC_START;

  count(CNT_INSPECTED);
  struct loop_ctx lc = {.data = data, .data_end = data_end, .w = w, .offset = payload};
  bpf_loop(len, scan_byte, &lc, 0);

  __u32 reason = w->reason;
  int drop = reason && block_mode;
  /* Отброшенный сегмент придёт повторно: состояние оставляем «до него», тогда
   * и повторная передача будет опознана. */
  if (save && !drop) {
    struct flow_state next = {.next_seq = seq + len, .s = w->s};
    if (reason) { /* в режиме detect один документ сообщаем один раз */
      __builtin_memset(&next.s, 0, sizeof(next.s));
    }
    bpf_map_update_elem(&flows, &key, &next, BPF_ANY);
  }
  if (!reason)
    return XDP_PASS;

  ev.reason = reason;
  ev.blocked = drop;
  ev.payload_len = len;
  ev.match_offset = w->match_offset;
  count(CNT_DETECTED);
  count(CNT_REASON_BASE + (reason < XML_REASON_MAX ? reason : 0));
  if (drop)
    count(CNT_BLOCKED);
  if (bpf_ringbuf_output(&events, &ev, sizeof(ev), 0))
    count(CNT_EVENTS_LOST);
  return drop ? XDP_DROP : XDP_PASS;
}

char _license[] SEC("license") = "GPL";
