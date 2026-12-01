#include "lab_common.h"
#include "bpf_sys.h"

#include <net/if.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct bpf_insn *read_insns(const char *path, size_t *count) {
  FILE *f = fopen(path, "rb");
  if (!f) {
    perror(path);
    return NULL;
  }
  if (fseek(f, 0, SEEK_END) != 0) {
    perror(path);
    fclose(f);
    return NULL;
  }
  long size = ftell(f);
  if (size < 0) {
    perror(path);
    fclose(f);
    return NULL;
  }
  if (fseek(f, 0, SEEK_SET) != 0) {
    perror(path);
    fclose(f);
    return NULL;
  }
  if (size % sizeof(struct bpf_insn) != 0) {
    fprintf(stderr, "%s: размер не кратен sizeof(struct bpf_insn)\n", path);
    fclose(f);
    return NULL;
  }
  struct bpf_insn *insns = malloc((size_t)size);
  if (!insns) {
    perror("malloc");
    fclose(f);
    return NULL;
  }
  if (fread(insns, 1, (size_t)size, f) != (size_t)size) {
    perror(path);
    free(insns);
    fclose(f);
    return NULL;
  }
  fclose(f);
  *count = (size_t)size / sizeof(struct bpf_insn);
  return insns;
}

int test_prog(int prog_fd) {
  union bpf_attr attr;
  memset(&attr, 0, sizeof(attr));
  attr.test.prog_fd = (__u32)prog_fd;
  attr.test.repeat = 1;
  attr.test.flags = 0;
  attr.test.cpu = 0;

  /* Три отдельных тестовых пакета: два IPv4 и один ARP */
  struct {
    unsigned int src_ip;   /* 0, если ARP */
    unsigned short eth_type;
    const char *label;
  } tests[] = {
    { .src_ip = __builtin_bswap32(0x0AC80102u), .eth_type = __builtin_bswap16(0x0800), .label = "IPv4 src=10.200.1.2" },
    { .src_ip = __builtin_bswap32(0x0AC80103u), .eth_type = __builtin_bswap16(0x0800), .label = "IPv4 src=10.200.1.3" },
    { .src_ip = 0,                             .eth_type = __builtin_bswap16(0x0806), .label = "ARP"           },
  };

  printf("BPF_PROG_TEST_RUN:\n");
  for (int i = 0; i < 3; i++) {
    unsigned char packet[128] = {0};
    struct {
      unsigned char dst[6];
      unsigned char src[6];
      unsigned short type;
    } __attribute__((packed)) eth = {
      .dst = {0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff},
      .src = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66},
      .type = tests[i].eth_type,
    };

    size_t pkt_len = sizeof(eth);
    if (tests[i].src_ip) {
      struct {
        unsigned char v_ihl;
        unsigned char tos;
        unsigned short len;
        unsigned short id;
        unsigned short frag;
        unsigned char ttl;
        unsigned char proto;
        unsigned short checksum;
        unsigned int src;
        unsigned int dst;
      } __attribute__((packed)) ipv4 = {
        .v_ihl = 0x45,
        .tos = 0,
        .len = __builtin_bswap16(20 + 8 + 64),
        .id = 0,
        .frag = 0,
        .ttl = 64,
        .proto = 17,
        .checksum = 0,
        .src = tests[i].src_ip,
        .dst = __builtin_bswap32(0x0AC80101u), /* 10.200.1.1 */
      };
      memcpy(packet, &eth, sizeof(eth));
      memcpy(packet + sizeof(eth), &ipv4, sizeof(ipv4));
      pkt_len = sizeof(eth) + sizeof(ipv4);
    } else {
      memcpy(packet, &eth, sizeof(eth));
    }

    attr.test.data_in = ptr_to_u64(packet);
    attr.test.data_size_in = pkt_len;

    int rc = (int)sys_bpf(BPF_PROG_TEST_RUN, &attr);
    if (rc < 0) {
      perror("BPF_PROG_TEST_RUN");
      return -1;
    }
    __u32 retval = attr.test.retval;
    printf("  %s -> %u (%s)\n",
           tests[i].label, retval, retval == XDP_PASS ? "XDP_PASS" : "XDP_DROP");
  }
  return 0;
}

int attach_xdp_by_name(int prog_fd, const char *ifname) {
  unsigned int ifindex = if_nametoindex(ifname);
  if (!ifindex)
    return -1;
  union bpf_attr attr;
  memset(&attr, 0, sizeof(attr));
  attr.link_create.prog_fd = (__u32)prog_fd;
  attr.link_create.target_ifindex = ifindex;
  attr.link_create.attach_type = BPF_XDP;
  return (int)sys_bpf(BPF_LINK_CREATE, &attr);
}
