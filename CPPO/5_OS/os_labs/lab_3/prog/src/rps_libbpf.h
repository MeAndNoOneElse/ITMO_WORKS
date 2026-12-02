/* Определения, общие для BPF-программы и userspace. */
#ifndef LAB_RPS_LIBBPF_H
#define LAB_RPS_LIBBPF_H

#include <linux/types.h>

#define MAX_LIMIT 16 /* степень двойки */

struct ip_stats {
  __u64 passed;
  __u64 dropped;
};

#endif
