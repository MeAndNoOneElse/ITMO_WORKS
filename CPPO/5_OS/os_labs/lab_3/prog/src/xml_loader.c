/*
 * Загрузчик XML-фильтра и читатель событий детектора.
 *
 *   sudo ./xml_loader xml.bpf.o [интерфейс] [-m block|detect] [-v]
 */
#include "../common/lab_common.h"
#include "../common/bpf_sys.h"
#include "../common/elf_loader.h"
#include "xml.h"

#include <arpa/inet.h>
#include <poll.h>
#include <signal.h>
#include <sys/mman.h>

static volatile sig_atomic_t stop_requested;
static void on_signal(int sig) { (void)sig; stop_requested = 1; }
static void catch_stop_signals(void) {
  struct sigaction sa = {.sa_handler = on_signal};
  sigaction(SIGINT, &sa, NULL);
  sigaction(SIGTERM, &sa, NULL);
}

static const char *reason_name(unsigned int r) {
  static const char *names[] = {"?", "declaration", "content-type", "root-element", "utf-16"};
  return r < XML_REASON_MAX ? names[r] : "?";
}

/* Минимальный читатель BPF ringbuf (то, что делает ring_buffer__poll в libbpf). */
struct ring {
  unsigned long *consumer;
  unsigned long *producer;
  unsigned char *data;
};

static int ring_open(struct ring *r, int fd) {
  long page = sysconf(_SC_PAGESIZE);
  void *c = mmap(NULL, (size_t)page, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  /* Страница производителя и дважды отображённые данные. */
  void *p = mmap(NULL, (size_t)page + 2 * RINGBUF_SIZE, PROT_READ, MAP_SHARED, fd, page);
  if (c == MAP_FAILED || p == MAP_FAILED) {
    perror("mmap ringbuf");
    return -1;
  }
  r->consumer = c;
  r->producer = p;
  r->data = (unsigned char *)p + page;
  return 0;
}

static void ring_drain(struct ring *r) {
  unsigned long cons = *r->consumer;
  while (cons < __atomic_load_n(r->producer, __ATOMIC_ACQUIRE)) {
    unsigned char *rec = r->data + (cons & (RINGBUF_SIZE - 1));
    __u32 hdr = __atomic_load_n((__u32 *)rec, __ATOMIC_ACQUIRE);
    if (hdr & BPF_RINGBUF_BUSY_BIT)
      break;
    __u32 len = hdr & ~(BPF_RINGBUF_BUSY_BIT | BPF_RINGBUF_DISCARD_BIT);
    if (!(hdr & BPF_RINGBUF_DISCARD_BIT) && len >= sizeof(struct xml_event)) {
      struct xml_event e;
      char src[INET_ADDRSTRLEN], dst[INET_ADDRSTRLEN];
      memcpy(&e, rec + BPF_RINGBUF_HDR_SZ, sizeof(e));
      inet_ntop(AF_INET, &e.saddr, src, sizeof(src));
      inet_ntop(AF_INET, &e.daddr, dst, sizeof(dst));
      printf("XML %s %s %s:%u -> %s:%u признак=%s байт=%u из %u\n",
             e.blocked ? "BLOCK " : "DETECT", e.protocol == 6 ? "TCP" : "UDP", src, e.sport, dst,
             e.dport, reason_name(e.reason), e.match_offset, e.payload_len);
    }
    cons += (len + BPF_RINGBUF_HDR_SZ + 7) & ~7u;
    __atomic_store_n(r->consumer, cons, __ATOMIC_RELEASE);
  }
}

static __u64 counter(int fd, __u32 idx) {
  union bpf_attr a;
  __u64 v = 0;
  memset(&a, 0, sizeof(a));
  a.map_fd = (__u32)fd;
  a.key = ptr_to_u64(&idx);
  a.value = ptr_to_u64(&v);
  sys_bpf(BPF_MAP_LOOKUP_ELEM, &a);
  return v;
}

static int usage(const char *argv0) {
  fprintf(stderr, "использование: %s <xml.bpf.o> [интерфейс] [-m block|detect] [-v]\n", argv0);
  return 2;
}

int main(int argc, char **argv) {
  __u32 block = 1;
  int verbose = 0, opt;

  while ((opt = getopt(argc, argv, "m:v")) != -1) {
    if (opt == 'm' && !strcmp(optarg, "block"))
      block = 1;
    else if (opt == 'm' && !strcmp(optarg, "detect"))
      block = 0;
    else if (opt == 'v')
      verbose = 1;
    else
      return usage(argv[0]);
  }
  if (optind >= argc || argc - optind > 2)
    return usage(argv[0]);
  const char *ifname = argv[optind + 1];
  setvbuf(stdout, NULL, _IOLBF, 0);

  struct bpf_object_lite *obj = obj_open(argv[optind]);
  if (!obj || obj_set_global(obj, "block_mode", &block, sizeof(block)))
    return 1;
  int prog_fd = obj_load(obj, "xdp_xml", verbose);
  if (prog_fd < 0)
    return 1;

  struct ring ring;
  int events_fd = obj_map_fd(obj, "events"), counters_fd = obj_map_fd(obj, "counters");
  if (events_fd < 0 || counters_fd < 0 || ring_open(&ring, events_fd))
    return 1;

  catch_stop_signals();
  int link_fd = -1;
  if (ifname && (link_fd = attach_xdp_by_name(prog_fd, ifname)) < 0)
    return 1;
  printf("режим: %s\n", block ? "block" : "detect");

  while (!stop_requested) {
    struct pollfd p = {.fd = events_fd, .events = POLLIN};
    poll(&p, 1, 200);
    ring_drain(&ring);
  }
  ring_drain(&ring);

  printf("проверено пакетов с данными: %llu, обнаружено XML: %llu, отброшено: %llu, "
         "потеряно событий: %llu\n",
         (unsigned long long)counter(counters_fd, CNT_INSPECTED),
         (unsigned long long)counter(counters_fd, CNT_DETECTED),
         (unsigned long long)counter(counters_fd, CNT_BLOCKED),
         (unsigned long long)counter(counters_fd, CNT_EVENTS_LOST));
  for (__u32 r = 1; r < XML_REASON_MAX; r++)
    printf("  %-13s %llu\n", reason_name(r),
           (unsigned long long)counter(counters_fd, CNT_REASON_BASE + r));

  if (link_fd >= 0)
    close(link_fd);
  close(prog_fd);
  obj_close(obj);
  return 0;
}
