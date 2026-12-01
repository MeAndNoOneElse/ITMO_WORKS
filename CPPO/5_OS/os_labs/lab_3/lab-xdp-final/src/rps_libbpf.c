/*
 * Userspace-часть ограничителя RPS на libbpf: загрузка, подключение, статистика.
 *
 *   sudo ./rps <интерфейс> [-l лимит] [-i период_сек] [-o rps.bpf.o]
 */
#include <arpa/inet.h>
#include <errno.h>
#include <net/if.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <bpf/bpf.h>
#include <bpf/libbpf.h>

#include "rps_libbpf.h"

static volatile sig_atomic_t stop;
static void on_signal(int sig) { (void)sig; stop = 1; }

static void print_stats(int fd) {
  __u32 key, next;
  __u32 *prev = NULL;
  int rows = 0;

  printf("%-16s %10s %10s\n", "IP", "passed", "dropped");
  while (rows < 4096 && !bpf_map_get_next_key(fd, prev, &next)) {
    struct ip_stats v;
    key = next;
    prev = &key;
    if (bpf_map_lookup_elem(fd, &key, &v))
      continue;
    char ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &key, ip, sizeof(ip));
    printf("%-16s %10llu %10llu\n", ip, (unsigned long long)v.passed,
           (unsigned long long)v.dropped);
    rows++;
  }
  if (!rows)
    puts("(пока нет пакетов)");
}

int main(int argc, char **argv) {
  const char *path = "rps.bpf.o";
  __u32 limit = 5;
  unsigned int interval = 1;
  int opt, err = 1;

  while ((opt = getopt(argc, argv, "l:i:o:")) != -1) {
    if (opt == 'l')
      limit = (__u32)strtoul(optarg, NULL, 10);
    else if (opt == 'i')
      interval = (unsigned int)strtoul(optarg, NULL, 10);
    else if (opt == 'o')
      path = optarg;
    else
      goto usage;
  }
  if (argc - optind != 1 || limit < 1 || limit > MAX_LIMIT || !interval)
    goto usage;

  unsigned int ifindex = if_nametoindex(argv[optind]);
  if (!ifindex) {
    perror(argv[optind]);
    return 1;
  }
  setvbuf(stdout, NULL, _IOLBF, 0);

  struct bpf_object *obj = bpf_object__open_file(path, NULL);
  if (!obj) {
    fprintf(stderr, "не удалось открыть %s: %s\n", path, strerror(errno));
    return 1;
  }
  struct bpf_link *link = NULL;

  /* .rodata можно менять только между open и load. */
  struct bpf_map *rodata = bpf_object__find_map_by_name(obj, ".rodata");
  if (!rodata || bpf_map__set_initial_value(rodata, &limit, sizeof(limit))) {
    fprintf(stderr, "не удалось задать лимит\n");
    goto out;
  }
  /* Релокации, создание карт и BPF_PROG_LOAD libbpf делает сама. */
  if (bpf_object__load(obj)) {
    fprintf(stderr, "не удалось загрузить программу\n");
    goto out;
  }
  struct bpf_program *prog = bpf_object__find_program_by_name(obj, "rps_limit");
  int stats_fd = bpf_object__find_map_fd_by_name(obj, "stats");
  if (!prog || stats_fd < 0) {
    fprintf(stderr, "в объекте нет программы rps_limit или карты stats\n");
    goto out;
  }

  signal(SIGINT, on_signal);
  signal(SIGTERM, on_signal);

  link = bpf_program__attach_xdp(prog, (int)ifindex);
  if (!link) {
    fprintf(stderr, "не удалось подключить фильтр: %s\n", strerror(errno));
    goto out;
  }
  printf("фильтр подключён к %s, лимит: %u пакетов в секунду на IP-адрес\n", argv[optind], limit);

  while (!stop) {
    sleep(interval);
    print_stats(stats_fd);
  }
  puts("итоговая статистика:");
  print_stats(stats_fd);
  err = 0;
out:
  bpf_link__destroy(link);
  bpf_object__close(obj);
  return err;

usage:
  fprintf(stderr, "использование: %s <интерфейс> [-l 1..%d] [-i сек] [-o объект]\n", argv[0],
          MAX_LIMIT);
  return 2;
}
