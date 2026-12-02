#ifndef LAB_COMMON_H
#define LAB_COMMON_H

#include <stddef.h>
#include <linux/bpf.h>
#include <linux/types.h>

#define SEC(name) __attribute__((section(name), used))

struct map_def {
  __u32 type;
  __u32 key_size;
  __u32 value_size;
  __u32 max_entries;
  __u32 map_flags;
};

/* BPF-хелперы */
static void *(*const bpf_map_lookup_elem)(void *map, const void *key) =
    (void *)BPF_FUNC_map_lookup_elem;
static long (*const bpf_map_update_elem)(void *map, const void *key, const void *value,
                                         __u64 flags) = (void *)BPF_FUNC_map_update_elem;
static __u64 (*const bpf_ktime_get_ns)(void) = (void *)BPF_FUNC_ktime_get_ns;
static long (*const bpf_loop)(__u32 nr_loops, void *callback_fn, void *callback_ctx,
                              __u64 flags) = (void *)BPF_FUNC_loop;
static long (*const bpf_ringbuf_output)(void *ringbuf, void *data, __u64 size, __u64 flags) =
    (void *)BPF_FUNC_ringbuf_output;

/* Чтение байткода секции xdp из .bpf.bin файла. */
struct bpf_insn *read_insns(const char *path, size_t *count);

/* Тестовый запуск BPF-программы через BPF_PROG_TEST_RUN. */
int test_prog(int prog_fd);

/* Прикрепление XDP-программы к сетевому интерфейсу по имени (реализация в lab_common.c). */
int attach_xdp_by_name(int prog_fd, const char *ifname);

#endif
