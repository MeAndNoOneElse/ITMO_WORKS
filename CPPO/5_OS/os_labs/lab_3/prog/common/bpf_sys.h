/* Тонкая обёртка над системным вызовом bpf(2) и общие вспомогательные функции. */
#ifndef LAB_BPF_SYS_H
#define LAB_BPF_SYS_H

#include <linux/bpf.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>

#define LOG_BUF_SIZE (16u * 1024 * 1024)

static inline __u64 ptr_to_u64(const void *p) { return (__u64)(unsigned long)p; }

static inline long sys_bpf(enum bpf_cmd cmd, union bpf_attr *attr) {
  return syscall(SYS_bpf, cmd, attr, sizeof(*attr));
}

/* Печатает лог verifier'а; очень длинный лог сокращается до начала и конца. */
static inline void print_verifier_log(const char *log) {
  size_t lines = 0;
  for (const char *p = log; *p; p++)
    lines += (*p == '\n');
  if (lines <= 80) {
    fputs(log, stderr);
    return;
  }
  const char *p = log;
  for (int n = 0; n < 30; n++)
    p = strchr(p, '\n') + 1;
  fwrite(log, 1, (size_t)(p - log), stderr);
  const char *tail = log + strlen(log);
  for (int n = 0; n <= 30 && tail > p; tail--)
    if (tail[-1] == '\n' && ++n > 30)
      break;
  fprintf(stderr, "... [пропущена середина лога, всего строк: %zu] ...\n%s", lines, tail);
}

/*
 * BPF_PROG_LOAD. Сначала грузим без лога (быстро и без лишней памяти); при отказе
 * повторяем с log_buf, чтобы показать объяснение verifier'а.
 */
static inline int load_xdp_prog_btf(const struct bpf_insn *insns, size_t count, const char *name,
                                    int btf_fd, const struct bpf_func_info *funcs, size_t nfuncs) {
  static const char license[] = "GPL";
  union bpf_attr attr;

  memset(&attr, 0, sizeof(attr));
  attr.prog_type = BPF_PROG_TYPE_XDP;
  attr.insn_cnt = (__u32)count;
  attr.insns = ptr_to_u64(insns);
  attr.license = ptr_to_u64(license);
  attr.expected_attach_type = BPF_XDP;
  if (name)
    snprintf(attr.prog_name, sizeof(attr.prog_name), "%s", name);
  if (nfuncs) { /* без func_info verifier не принимает callback'и (bpf_loop) */
    attr.prog_btf_fd = (__u32)btf_fd;
    attr.func_info = ptr_to_u64(funcs);
    attr.func_info_cnt = (__u32)nfuncs;
    attr.func_info_rec_size = sizeof(*funcs);
  }

  int fd = (int)sys_bpf(BPF_PROG_LOAD, &attr);
  /* errno первой попытки: повтор с логом может вернуть ENOSPC из-за длины лога. */
  int saved = errno;
  if (fd >= 0 && !getenv("BPF_VERBOSE"))
    return fd;

  char *log = calloc(1, LOG_BUF_SIZE);
  if (!log) {
    errno = saved;
    return fd;
  }
  attr.log_buf = ptr_to_u64(log);
  attr.log_size = LOG_BUF_SIZE;
  attr.log_level = 1;
  int log_fd = (int)sys_bpf(BPF_PROG_LOAD, &attr);
  if (*log) {
    fputs("--- лог verifier ---\n", stderr);
    print_verifier_log(log);
    fputs("--- конец лога ---\n", stderr);
  }
  free(log);
  if (log_fd >= 0) {
    if (fd >= 0)
      close(fd);
    return log_fd;
  }
  errno = saved;
  return fd;
}

/* Обычная программа из одной функции: BTF не нужен. */
static inline int load_xdp_prog(const struct bpf_insn *insns, size_t count, const char *name) {
  return load_xdp_prog_btf(insns, count, name, -1, NULL, 0);
}

#endif
