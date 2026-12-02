/*
 * Ограничитель RPS по IP-адресу источника: не более `limit` (по умолчанию 5)
 * IPv4-пакетов с одного адреса за любое скользящее окно в 1 секунду.
 *
 * Состояние адреса — кольцо из времён последних `limit` пропущенных пакетов.
 * Новый пакет проходит, только если самой старой записи уже не меньше секунды.
 * Блокировок нет: слот захватывается атомарным compare-and-swap, проигравший
 * гонку пакет отбрасывается, поэтому лимит не превышается и на нескольких CPU.
 */
#include <linux/bpf.h>
#include <linux/if_ether.h>
#include <linux/ip.h>

#include "../common/lab_common.h"
#include "../common/lab_common.h"

#define MAX_LIMIT 16 /* степень двойки */
#define WINDOW_NS 1000000000ULL

struct rate_state {
  __u64 ts[MAX_LIMIT];
  __u64 head; /* сколько пакетов пропущено; head % limit — самый старый слот */
};

struct ip_stats {
  __u64 passed;
  __u64 dropped;
};

/* LRU: при переполнении вытесняются давно не встречавшиеся адреса. */
SEC("maps") struct map_def rates = {
    .type = BPF_MAP_TYPE_LRU_HASH,
    .key_size = sizeof(__u32),
    .value_size = sizeof(struct rate_state),
    .max_entries = 4096,
};

SEC("maps") struct map_def stats = {
    .type = BPF_MAP_TYPE_LRU_HASH,
    .key_size = sizeof(__u32),
    .value_size = sizeof(struct ip_stats),
    .max_entries = 4096,
};

/* Глобальная переменная в .data: загрузчик может поменять её до загрузки. */
volatile __u32 limit = 5;

static __always_inline int allow(struct rate_state *s, __u64 now) {
  __u32 lim = limit;
  if (lim == 0)
    return 0;
  if (lim > MAX_LIMIT)
    lim = MAX_LIMIT;

  __u64 head = *(volatile __u64 *)&s->head;
  __u64 i = head % lim;
  /* Verifier не выводит i < MAX_LIMIT из деления, а clang, зная это, выбросил бы
   * маску. Барьер прячет диапазон от компилятора, и маска остаётся в байткоде. */
  asm volatile("" : "+r"(i));
  i &= MAX_LIMIT - 1;
  __u64 oldest = *(volatile __u64 *)&s->ts[i];

  /* Сравнение через сумму, а не разность: часы другого CPU могли уйти вперёд. */
  if (now < oldest + WINDOW_NS)
    return 0;
  if (__sync_val_compare_and_swap(&s->ts[i], oldest, now) != oldest)
    return 0;
  __sync_fetch_and_add(&s->head, 1);
  return 1;
}

static __always_inline void account(__u32 src, int passed) {
  struct ip_stats *st = bpf_map_lookup_elem(&stats, &src);
  if (!st) {
    struct ip_stats zero = {};
    bpf_map_update_elem(&stats, &src, &zero, BPF_NOEXIST);
    st = bpf_map_lookup_elem(&stats, &src);
    if (!st)
      return;
  }
  if (passed)
    __sync_fetch_and_add(&st->passed, 1);
  else
    __sync_fetch_and_add(&st->dropped, 1);
}

SEC("xdp")
int rps_limit(struct xdp_md *ctx) {
  void *data = (void *)(long)ctx->data;
  void *data_end = (void *)(long)ctx->data_end;

  struct ethhdr *eth = data;
  if ((void *)(eth + 1) > data_end || eth->h_proto != __builtin_bswap16(ETH_P_IP))
    return XDP_PASS;

  struct iphdr *ip = (void *)(eth + 1);
  if ((void *)(ip + 1) > data_end || ip->version != 4)
    return XDP_PASS;

  __u32 src = ip->saddr; /* сетевой порядок байт */

  struct rate_state *s = bpf_map_lookup_elem(&rates, &src);
  if (!s) {
    struct rate_state zero = {};
    /* BPF_NOEXIST: если другой CPU успел первым, его состояние не затираем. */
    bpf_map_update_elem(&rates, &src, &zero, BPF_NOEXIST);
    s = bpf_map_lookup_elem(&rates, &src);
    if (!s)
      return XDP_PASS;
  }

  int passed = allow(s, bpf_ktime_get_ns());
  account(src, passed);
  return passed ? XDP_PASS : XDP_DROP;
}

char _license[] SEC("license") = "GPL";
