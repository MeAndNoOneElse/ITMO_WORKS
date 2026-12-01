/* Этап «Блокировка по IP»: отбрасывает IPv4-пакеты с источником 10.200.1.2. */
#include <linux/bpf.h>

#define ETH_P_IP_BE __builtin_bswap16(0x0800)
/* Адрес в пакете лежит в сетевом (big-endian) порядке байт. */
#define BLOCKED_SRC __builtin_bswap32(0x0AC80102u) /* 10.200.1.2 */

struct eth {
  __u8 dst[6];
  __u8 src[6];
  __u16 type;
} __attribute__((packed));

struct ipv4 {
  __u8 version_ihl;
  __u8 tos;
  __u16 length;
  __u16 id;
  __u16 fragment;
  __u8 ttl;
  __u8 protocol;
  __u16 checksum;
  __u32 src;
  __u32 dst;
} __attribute__((packed));

__attribute__((section("xdp"), used))
enum xdp_action ip_block(struct xdp_md *ctx) {
  void *data = (void *)(long)ctx->data;
  void *data_end = (void *)(long)ctx->data_end;

  struct eth *eth = data;
  if ((void *)(eth + 1) > data_end)
    return XDP_PASS;
  if (eth->type != ETH_P_IP_BE)
    return XDP_PASS;

  struct ipv4 *ip = (void *)(eth + 1);
  if ((void *)(ip + 1) > data_end)
    return XDP_PASS;
  if ((ip->version_ihl >> 4) != 4)
    return XDP_PASS;

  return ip->src == BLOCKED_SRC ? XDP_DROP : XDP_PASS;
}
