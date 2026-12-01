/*
 * Тот же ограничитель RPS, переписанный на libbpf: типы и хелперы из libbpf,
 * карты описаны через BTF в секции .maps, лимит лежит в .rodata.
 */
#include <linux/bpf.h>
#include <linux/if_ether.h>
#include <linux/ip.h>
#include <bpf/bpf_helpers.h>
#include <bpf/bpf_endian.h>

#include "rps_libbpf.h"

#define WINDOW_NS 1000000000ULL

struct rate_state {
  __u64 ts[MAX_LIMIT]; /* времена последних `limit` пропущенных пакетов */
  __u64 head;
};

struct {
  __uint(type, BPF_MAP_TYPE_LRU_HASH);
  __uint(max_entries, 4096);
  __type(key, __u32);
  __type(value, struct rate_state);
} rates SEC(".maps");

struct {
  __uint(type, BPF_MAP_TYPE_LRU_HASH);
  __uint(max_entries, 4096);
  __type(key, __u32);
  __type(value, struct ip_stats);
} stats SEC(".maps");

/* const volatile: userspace задаёт значение до загрузки, дальше оно неизменно. */
const volatile __u32 limit = 5;

static __always_inline int allow(struct rate_state *s, __u64 now) {
  __u32 lim = limit;
  if (lim == 0)
    return 0;
  if (lim > MAX_LIMIT)
    lim = MAX_LIMIT;

  __u64 head = *(volatile __u64 *)&s->head;
  __u64 i = head % lim;
  asm volatile("" : "+r"(i)); /* чтобы clang не выбросил маску для verifier'а */
  i &= MAX_LIMIT - 1;
  __u64 oldest = *(volatile __u64 *)&s->ts[i];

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
  if ((void *)(eth + 1) > data_end || eth->h_proto != bpf_htons(ETH_P_IP))
    return XDP_PASS;

  struct iphdr *ip = (void *)(eth + 1);
  if ((void *)(ip + 1) > data_end || ip->version != 4)
    return XDP_PASS;

  __u32 src = ip->saddr;

  struct rate_state *s = bpf_map_lookup_elem(&rates, &src);
  if (!s) {
    struct rate_state zero = {};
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
