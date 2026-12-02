/* Исправленный фильтр: блокирует все IPv4-кадры, остальное (ARP, IPv6) пропускает. */
#include <linux/bpf.h>

struct eth {
  unsigned char dst[6];
  unsigned char src[6];
  unsigned short type;
} __attribute__((packed));

__attribute__((section("xdp"), used))
enum xdp_action ipv4_drop(struct xdp_md *ctx) {
  void *data = (void *)(long)ctx->data;
  void *data_end = (void *)(long)ctx->data_end;
  struct eth *eth = data;

  /* Доказываем verifier'у, что весь заголовок лежит внутри пакета. */
  if ((void *)(eth + 1) > data_end) {
    return XDP_PASS;
  }

  if (eth->type == __builtin_bswap16(0x0800)) {
    return XDP_DROP;
  }

  return XDP_PASS;
}
