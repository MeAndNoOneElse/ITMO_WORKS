/*
 * Замена части bpftool для систем, где его нет:
 *   sudo ./bpfinfo show                      # bpftool prog show (только XDP)
 *   sudo ./bpfinfo xlated <id>               # bpftool prog dump xlated id <id>
 *   sudo ./bpfinfo jited  <id>               # bpftool prog dump jited id <id>
 * Дизассемблирование делают llvm-mc (BPF) и objdump (x86-64).
 */
#include "../common/bpf_sys.h"

static int prog_fd_by_id(__u32 id) {
  union bpf_attr a;
  memset(&a, 0, sizeof(a));
  a.prog_id = id;
  return (int)sys_bpf(BPF_PROG_GET_FD_BY_ID, &a);
}

static int prog_info(int fd, struct bpf_prog_info *info) {
  union bpf_attr a;
  memset(&a, 0, sizeof(a));
  a.info.bpf_fd = (__u32)fd;
  a.info.info_len = sizeof(*info);
  a.info.info = ptr_to_u64(info);
  return (int)sys_bpf(BPF_OBJ_GET_INFO_BY_FD, &a);
}

static long fdinfo_value(int fd, const char *key) {
  char path[64], line[128];
  long v = -1;
  snprintf(path, sizeof(path), "/proc/self/fdinfo/%d", fd);
  FILE *f = fopen(path, "r");
  while (f && fgets(line, sizeof(line), f))
    if (!strncmp(line, key, strlen(key)))
      v = atol(line + strlen(key) + 1);
  if (f)
    fclose(f);
  return v;
}

static int show(void) {
  __u32 id = 0;
  for (;;) {
    union bpf_attr a;
    memset(&a, 0, sizeof(a));
    a.start_id = id;
    if (sys_bpf(BPF_PROG_GET_NEXT_ID, &a) < 0)
      return errno == ENOENT ? 0 : (perror("BPF_PROG_GET_NEXT_ID"), 1);
    id = a.next_id;
    int fd = prog_fd_by_id(id);
    struct bpf_prog_info i = {0};
    if (fd >= 0 && !prog_info(fd, &i) && i.type == BPF_PROG_TYPE_XDP) {
      printf("%u: xdp  name %.16s  tag ", i.id, i.name);
      for (int k = 0; k < 8; k++)
        printf("%02x", i.tag[k]);
      printf("%s\n\tuid %u  xlated %uB  jited %uB  memlock %ldB\n",
             i.gpl_compatible ? "  gpl" : "", i.created_by_uid, i.xlated_prog_len,
             i.jited_prog_len, fdinfo_value(fd, "memlock"));
    }
    if (fd >= 0)
      close(fd);
  }
}

static int dump(__u32 id, int jited) {
  int fd = prog_fd_by_id(id);
  struct bpf_prog_info i = {0};
  if (fd < 0 || prog_info(fd, &i)) {
    perror("программа");
    return 1;
  }
  __u32 len = jited ? i.jited_prog_len : i.xlated_prog_len;
  unsigned char *buf = calloc(1, len ? len : 1);
  memset(&i, 0, sizeof(i));
  if (jited) {
    i.jited_prog_len = len;
    i.jited_prog_insns = ptr_to_u64(buf);
  } else {
    i.xlated_prog_len = len;
    i.xlated_prog_insns = ptr_to_u64(buf);
  }
  if (!len || prog_info(fd, &i)) {
    fprintf(stderr, "ядро не отдало инструкции\n");
    return 1;
  }
  fflush(stdout);
  if (jited) {
    char path[] = "/tmp/jitedXXXXXX", cmd[160];
    int tmp = mkstemp(path);
    if (tmp < 0 || write(tmp, buf, len) != (ssize_t)len)
      return perror("временный файл"), 1;
    snprintf(cmd, sizeof(cmd), "objdump -D -b binary -m i386:x86-64 %s | tail -n +8", path);
    int rc = system(cmd);
    unlink(path);
    return rc != 0;
  }
  const struct bpf_insn *insn = (const struct bpf_insn *)buf;
  for (__u32 k = 0; k < len / sizeof(*insn); k++) {
    printf("%4u: ", k);
    if (insn[k].code == (BPF_LD | BPF_IMM | BPF_DW)) {
      /* Широкие инструкции печатаем сами, как bpftool: llvm-mc не знает все
       * значения src_reg. Ядро уже заменило fd на идентификатор карты. */
      if (insn[k].src_reg == BPF_PSEUDO_MAP_FD)
        printf("(18) r%u = map[id:%d]\n", insn[k].dst_reg, insn[k].imm);
      else if (insn[k].src_reg == BPF_PSEUDO_MAP_VALUE)
        printf("(18) r%u = map[id:%d][0]+%d\n", insn[k].dst_reg, insn[k].imm, insn[k + 1].imm);
      else
        printf("(18) r%u = src_reg=%u imm=%d\n", insn[k].dst_reg, insn[k].src_reg, insn[k].imm);
      k++;
      continue;
    }
    char cmd[200];
    const unsigned char *c = (const unsigned char *)&insn[k];
    snprintf(cmd, sizeof(cmd),
             "echo '0x%02x 0x%02x 0x%02x 0x%02x 0x%02x 0x%02x 0x%02x 0x%02x' | "
             "llvm-mc --disassemble --triple=bpfel | grep -v '\\.text' | tr -d '\\t'",
             c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7]);
    printf("(%02x) ", insn[k].code);
    fflush(stdout);
    if (system(cmd))
      puts("?");
  }
  return 0;
}

int main(int argc, char **argv) {
  if (argc == 2 && !strcmp(argv[1], "show"))
    return show();
  if (argc == 3 && (!strcmp(argv[1], "xlated") || !strcmp(argv[1], "jited")))
    return dump((__u32)strtoul(argv[2], NULL, 10), argv[1][0] == 'j');
  fprintf(stderr, "использование: %s show | xlated <id> | jited <id>\n", argv[0]);
  return 2;
}
