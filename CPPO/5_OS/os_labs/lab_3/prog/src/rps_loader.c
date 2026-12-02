/*
 * Загрузчик ограничителя RPS и инструмент чтения статистики (без libbpf).
 *
 *   sudo ./rps_loader rps.bpf.o [интерфейс] [-l лимит] [-i период_сек] [-v]
 *
 * Без интерфейса программа только загружается (удобно для тестов).
 */
#include "../common/lab_common.h"
#include "../common/bpf_sys.h"
#include "../common/elf_loader.h"

#include <arpa/inet.h>
#include <signal.h>

#define MAX_LIMIT 16

static volatile sig_atomic_t stop_requested;
static void on_signal(int sig) { (void)sig; stop_requested = 1; }
static void catch_stop_signals(void) {
  struct sigaction sa = {.sa_handler = on_signal};
  sigaction(SIGINT, &sa, NULL);
  sigaction(SIGTERM, &sa, NULL);
}

struct ip_stats { /* совпадает с определением в rps.bpf.c */
  __u64 passed;
  __u64 dropped;
};

static void print_stats(int map_fd) {
  __u32 key, next;
  int have_key = 0, rows = 0;

  printf("%-16s %10s %10s\n", "IP", "passed", "dropped");
  for (;;) {
    union bpf_attr a;
    memset(&a, 0, sizeof(a));
    a.map_fd = (__u32)map_fd;
    a.key = have_key ? ptr_to_u64(&key) : 0;
    a.next_key = ptr_to_u64(&next);
    if (sys_bpf(BPF_MAP_GET_NEXT_KEY, &a))
      break;
    key = next;
    have_key = 1;

    struct ip_stats v;
    memset(&a, 0, sizeof(a));
    a.map_fd = (__u32)map_fd;
    a.key = ptr_to_u64(&key);
    a.value = ptr_to_u64(&v);
    if (sys_bpf(BPF_MAP_LOOKUP_ELEM, &a))
      continue; /* запись могли вытеснить между вызовами */
    char ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &key, ip, sizeof(ip));
    printf("%-16s %10llu %10llu\n", ip, (unsigned long long)v.passed,
           (unsigned long long)v.dropped);
    if (++rows >= 4096)
      break; /* LRU под нагрузкой может «перезапускать» обход */
  }
  if (!rows)
    puts("(пока нет пакетов)");
}

static int usage(const char *argv0) {
  fprintf(stderr, "использование: %s <rps.bpf.o> [интерфейс] [-l 1..%d] [-i сек] [-v]\n", argv0,
          MAX_LIMIT);
  return 2;
}

int main(int argc, char **argv) {
  unsigned int limit = 5, interval = 1;
  int verbose = 0, opt;

  while ((opt = getopt(argc, argv, "l:i:v")) != -1) {
    if (opt == 'l')
      limit = (unsigned int)strtoul(optarg, NULL, 10);
    else if (opt == 'i')
      interval = (unsigned int)strtoul(optarg, NULL, 10);
    else if (opt == 'v')
      verbose = 1;
    else
      return usage(argv[0]);
  }
  if (optind >= argc || argc - optind > 2 || limit < 1 || limit > MAX_LIMIT || !interval)
    return usage(argv[0]);
  const char *path = argv[optind], *ifname = argv[optind + 1];
  setvbuf(stdout, NULL, _IOLBF, 0);

  struct bpf_object_lite *obj = obj_open(path);
  if (!obj || obj_set_global(obj, "limit", &limit, sizeof(limit)))
    return 1;
  int prog_fd = obj_load(obj, "xdp_rps", verbose);
  if (prog_fd < 0)
    return 1;
  int stats_fd = obj_map_fd(obj, "stats");
  if (stats_fd < 0) {
    fprintf(stderr, "в объекте нет карты stats\n");
    return 1;
  }

  catch_stop_signals();
  int link_fd = -1;
  if (ifname && (link_fd = attach_xdp_by_name(prog_fd, ifname)) < 0)
    return 1;
  printf("лимит: %u пакетов в секунду на IP-адрес\n", limit);

  while (!stop_requested) {
    sleep(interval);
    print_stats(stats_fd);
  }

  puts("итоговая статистика:");
  print_stats(stats_fd);
  if (link_fd >= 0)
    close(link_fd);
  close(prog_fd);
  obj_close(obj);
  return 0;
}
