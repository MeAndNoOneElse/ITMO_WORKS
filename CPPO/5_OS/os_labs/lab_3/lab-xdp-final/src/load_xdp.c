/*
 * Этапы 2–3. Загрузка XDP-программы, тестовый запуск и подключение к интерфейсу
 * через BPF_LINK_CREATE.
 *
 *   sudo ./load_xdp pass.bpf.bin              # только загрузка и тест
 *   sudo ./load_xdp pass.bpf.bin xdp-host &   # плюс подключение к интерфейсу
 *
 * Подключение живёт, пока открыт fd ссылки (bpf_link), то есть пока работает
 * процесс. По Ctrl+C / SIGTERM или даже kill -9 ядро само отключит фильтр.
 */
#include "../common/lab_common.h"
#include "../common/bpf_sys.h"

#include <net/if.h>
#include <signal.h>

static volatile sig_atomic_t stop;
static void on_signal(int sig) { (void)sig; stop = 1; }

static int attach_xdp(int prog_fd, unsigned int ifindex) {
  union bpf_attr attr;
  memset(&attr, 0, sizeof(attr));
  attr.link_create.prog_fd = (__u32)prog_fd;
  attr.link_create.target_ifindex = ifindex;
  attr.link_create.attach_type = BPF_XDP;
  return (int)sys_bpf(BPF_LINK_CREATE, &attr);
}

int main(int argc, char **argv) {
  if (argc != 2 && argc != 3) {
    fprintf(stderr, "использование: %s <программа.bpf.bin> [интерфейс]\n", argv[0]);
    return 2;
  }
  setvbuf(stdout, NULL, _IOLBF, 0);

  unsigned int ifindex = 0;
  if (argc == 3 && !(ifindex = if_nametoindex(argv[2]))) {
    perror(argv[2]);
    return 1;
  }

  size_t count;
  struct bpf_insn *insns = read_insns(argv[1], &count);
  if (!insns)
    return 1;

  int prog_fd = load_xdp_prog(insns, count, "xdp_lab");
  free(insns);
  if (prog_fd < 0) {
    perror("BPF_PROG_LOAD");
    return 1;
  }
  printf("загружено инструкций: %zu, fd программы: %d\n", count, prog_fd);
  if (test_prog(prog_fd))
    return 1;
  if (!ifindex)
    return 0;

  struct sigaction sa = {.sa_handler = on_signal};
  sigaction(SIGINT, &sa, NULL);
  sigaction(SIGTERM, &sa, NULL);

  /* Сигналы заблокированы до sigsuspend: иначе есть гонка между проверкой
   * флага и засыпанием. */
  sigset_t block, old;
  sigemptyset(&block);
  sigaddset(&block, SIGINT);
  sigaddset(&block, SIGTERM);
  sigprocmask(SIG_BLOCK, &block, &old);

  int link_fd = attach_xdp(prog_fd, ifindex);
  if (link_fd < 0) {
    perror("BPF_LINK_CREATE");
    return 1;
  }
  printf("фильтр подключён к %s (ifindex %u), Ctrl+C для отключения\n", argv[2], ifindex);

  while (!stop)
    sigsuspend(&old);

  close(link_fd);
  close(prog_fd);
  puts("фильтр отключён");
  return 0;
}
