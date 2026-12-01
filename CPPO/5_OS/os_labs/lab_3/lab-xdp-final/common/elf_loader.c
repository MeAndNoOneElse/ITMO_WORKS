#include "elf_loader.h"
#include "bpf_sys.h"
#include "lab_common.h"

#include <elf.h>
#include <linux/btf.h>

#ifndef EM_BPF
#define EM_BPF 247
#endif
/* Типы релокаций BPF (см. Documentation/bpf/llvm_reloc.rst). */
#define R_BPF_64_64 1
#define R_BPF_64_32 10

#define MAX_MAPS 16

struct lab_map {
  char name[BPF_OBJ_NAME_LEN];
  int fd;
  int shndx;       /* секция, в которой лежит определение или данные */
  size_t offset;   /* смещение определения в секции "maps" */
  int is_data;     /* .data/.rodata/.bss: массив из одного элемента */
  struct map_def def;
};

struct bpf_object_lite {
  unsigned char *file;
  size_t size;
  Elf64_Ehdr *eh;
  Elf64_Shdr *sh;
  const char *shstr;
  Elf64_Sym *syms;
  size_t nsyms;
  const char *strtab;
  int xdp, text, maps; /* индексы секций, 0 — нет */
  struct lab_map map[MAX_MAPS];
  int nmaps;
};

static const char *sec_name(const struct bpf_object_lite *o, int i) {
  return o->shstr + o->sh[i].sh_name;
}

static unsigned char *sec_data(const struct bpf_object_lite *o, int i) {
  return o->file + o->sh[i].sh_offset;
}

static int is_data_section(const char *n) {
  /* .rodata.cst*, .rodata.str* — пулы констант и строк, их тоже порождает clang. */
  return !strcmp(n, ".data") || !strncmp(n, ".rodata", 7) || !strcmp(n, ".bss");
}

static unsigned char *read_file(const char *path, size_t *size) {
  FILE *f = fopen(path, "rb");
  unsigned char *buf = NULL;
  long n;
  if (f && !fseek(f, 0, SEEK_END) && (n = ftell(f)) > 0 && !fseek(f, 0, SEEK_SET) &&
      (buf = malloc((size_t)n)) && fread(buf, 1, (size_t)n, f) != (size_t)n) {
    free(buf);
    buf = NULL;
  }
  if (!f || !buf)
    perror(path);
  else
    *size = (size_t)n;
  if (f)
    fclose(f);
  return buf;
}

/* Проверяет, что таблица секций и их содержимое не выходят за пределы файла. */
static int parse(struct bpf_object_lite *o) {
  if (o->size < sizeof(Elf64_Ehdr))
    return -1;
  o->eh = (Elf64_Ehdr *)o->file;
  if (memcmp(o->eh->e_ident, ELFMAG, SELFMAG) || o->eh->e_ident[EI_CLASS] != ELFCLASS64 ||
      o->eh->e_machine != EM_BPF || o->eh->e_type != ET_REL)
    return -1;
  if (o->eh->e_shoff > o->size ||
      o->eh->e_shnum > (o->size - o->eh->e_shoff) / sizeof(Elf64_Shdr) ||
      o->eh->e_shstrndx >= o->eh->e_shnum)
    return -1;
  o->sh = (Elf64_Shdr *)(o->file + o->eh->e_shoff);
  o->shstr = (const char *)sec_data(o, o->eh->e_shstrndx);

  for (int i = 1; i < o->eh->e_shnum; i++) {
    const char *n = sec_name(o, i);
    if (o->sh[i].sh_type == SHT_SYMTAB && o->sh[i].sh_link < o->eh->e_shnum) {
      o->syms = (Elf64_Sym *)sec_data(o, i);
      o->nsyms = o->sh[i].sh_size / sizeof(Elf64_Sym);
      o->strtab = (const char *)sec_data(o, (int)o->sh[i].sh_link);
    } else if (!strcmp(n, "xdp")) {
      o->xdp = i;
    } else if (!strcmp(n, ".text") && o->sh[i].sh_size) {
      o->text = i;
    } else if (!strcmp(n, "maps")) {
      o->maps = i;
    }
  }
  return o->syms && o->xdp ? 0 : -1;
}

static struct lab_map *add_map(struct bpf_object_lite *o, const char *name, int shndx) {
  if (o->nmaps == MAX_MAPS)
    return NULL;
  struct lab_map *m = &o->map[o->nmaps++];
  snprintf(m->name, sizeof(m->name), "%s", name);
  m->fd = -1;
  m->shndx = shndx;
  return m;
}

static int collect_maps(struct bpf_object_lite *o) {
  /* Каждый именованный символ в секции "maps" — отдельная карта. */
  for (size_t i = 0; o->maps && i < o->nsyms; i++) {
    const Elf64_Sym *s = &o->syms[i];
    if (s->st_shndx != o->maps || ELF64_ST_TYPE(s->st_info) == STT_SECTION || !s->st_name)
      continue;
    if (s->st_value + sizeof(struct map_def) > o->sh[o->maps].sh_size)
      return -1;
    struct lab_map *m = add_map(o, o->strtab + s->st_name, o->maps);
    if (!m)
      return -1;
    m->offset = s->st_value;
    memcpy(&m->def, sec_data(o, o->maps) + s->st_value, sizeof(m->def));
  }
  /* Непустая секция данных — это массив из одного элемента размером с секцию. */
  for (int i = 1; i < o->eh->e_shnum; i++) {
    if (!is_data_section(sec_name(o, i)) || !o->sh[i].sh_size)
      continue;
    struct lab_map *m = add_map(o, sec_name(o, i), i);
    if (!m)
      return -1;
    m->is_data = 1;
    m->def = (struct map_def){BPF_MAP_TYPE_ARRAY, 4, (__u32)o->sh[i].sh_size, 1, 0};
  }
  return 0;
}

struct bpf_object_lite *obj_open(const char *path) {
  struct bpf_object_lite *o = calloc(1, sizeof(*o));
  if (!o || !(o->file = read_file(path, &o->size))) {
    free(o);
    return NULL;
  }
  if (parse(o) || collect_maps(o)) {
    fprintf(stderr, "%s: это не подходящий объектный файл BPF (нужны секции xdp и .symtab)\n", path);
    obj_close(o);
    return NULL;
  }
  return o;
}

int obj_set_global(struct bpf_object_lite *o, const char *name, const void *value, size_t size) {
  for (size_t i = 0; i < o->nsyms; i++) {
    const Elf64_Sym *s = &o->syms[i];
    if (!s->st_name || s->st_shndx >= o->eh->e_shnum || strcmp(o->strtab + s->st_name, name))
      continue;
    const Elf64_Shdr *sh = &o->sh[s->st_shndx];
    if (!is_data_section(sec_name(o, s->st_shndx)) || sh->sh_type == SHT_NOBITS ||
        s->st_size != size || s->st_value + size > sh->sh_size)
      break;
    memcpy(sec_data(o, s->st_shndx) + s->st_value, value, size);
    return 0;
  }
  fprintf(stderr, "нет подходящей глобальной переменной %s\n", name);
  return -1;
}

static int create_map(struct bpf_object_lite *o, struct lab_map *m) {
  union bpf_attr a;
  memset(&a, 0, sizeof(a));
  a.map_type = m->def.type;
  a.key_size = m->def.key_size;
  a.value_size = m->def.value_size;
  a.max_entries = m->def.max_entries;
  a.map_flags = m->def.map_flags;
  /* В имени объекта ядро допускает буквы, цифры, '_' и '.'. */
  snprintf(a.map_name, sizeof(a.map_name), "%s", m->name);
  m->fd = (int)sys_bpf(BPF_MAP_CREATE, &a);
  if (m->fd < 0) {
    fprintf(stderr, "BPF_MAP_CREATE %s: %s\n", m->name, strerror(errno));
    return -1;
  }
  if (m->is_data && o->sh[m->shndx].sh_type != SHT_NOBITS) {
    __u32 zero = 0;
    memset(&a, 0, sizeof(a));
    a.map_fd = (__u32)m->fd;
    a.key = ptr_to_u64(&zero);
    a.value = ptr_to_u64(sec_data(o, m->shndx));
    if (sys_bpf(BPF_MAP_UPDATE_ELEM, &a)) {
      fprintf(stderr, "инициализация %s: %s\n", m->name, strerror(errno));
      return -1;
    }
  }
  return 0;
}

static struct lab_map *find_map(struct bpf_object_lite *o, int shndx, size_t offset) {
  for (int i = 0; i < o->nmaps; i++)
    if (o->map[i].shndx == shndx && (o->map[i].is_data || o->map[i].offset == offset))
      return &o->map[i];
  return NULL;
}

/*
 * insns = [секция xdp][секция .text]. base[] — с какой инструкции начинается
 * каждая из двух частей.
 */
static int relocate(struct bpf_object_lite *o, struct bpf_insn *insns, size_t count,
                    int verbose) {
  for (int r = 1; r < o->eh->e_shnum; r++) {
    const Elf64_Shdr *rs = &o->sh[r];
    int target = (int)rs->sh_info;
    if (rs->sh_type != SHT_REL || (target != o->xdp && !(o->text && target == o->text)))
      continue;
    size_t text_base = o->sh[o->xdp].sh_size / sizeof(struct bpf_insn);
    size_t base = target == o->xdp ? 0 : text_base;
    const Elf64_Rel *rel = (const Elf64_Rel *)sec_data(o, r);

    for (size_t k = 0; k < rs->sh_size / sizeof(*rel); k++) {
      size_t idx = base + rel[k].r_offset / sizeof(struct bpf_insn);
      size_t si = ELF64_R_SYM(rel[k].r_info);
      unsigned type = ELF64_R_TYPE(rel[k].r_info);
      if (idx >= count || si >= o->nsyms)
        return -1;
      const Elf64_Sym *s = &o->syms[si];
      struct bpf_insn *in = &insns[idx];
      const char *name = s->st_name ? o->strtab + s->st_name
                         : s->st_shndx < o->eh->e_shnum ? sec_name(o, s->st_shndx) : "?";
      int code_sym = s->st_shndx == o->xdp || (o->text && s->st_shndx == o->text);
      size_t sym_base = s->st_shndx == o->xdp ? 0 : text_base;

      if (type == R_BPF_64_32 && code_sym && in->code == (BPF_JMP | BPF_CALL)) {
        /* Вызов функции из другой секции: относительное смещение в инструкциях. */
        long dst = (long)(sym_base + s->st_value / sizeof(*in)) + in->imm + 1;
        in->src_reg = BPF_PSEUDO_CALL;
        in->imm = (int)(dst - (long)idx - 1);
        continue;
      }
      if (type != R_BPF_64_64 || in->code != (BPF_LD | BPF_IMM | BPF_DW) || idx + 1 >= count) {
        fprintf(stderr, "неподдерживаемая релокация: тип %u, символ %s\n", type, name);
        return -1;
      }
      size_t addend = s->st_value + (__u32)in->imm;
      if (code_sym) {
        /* Адрес функции (callback для bpf_loop). */
        long dst = (long)(sym_base + addend / sizeof(*in));
        in->src_reg = BPF_PSEUDO_FUNC;
        in->imm = (int)(dst - (long)idx - 1);
        in[1].imm = 0;
        if (verbose)
          printf("  insn %4zu: %-8s -> BPF_PSEUDO_FUNC, смещение %+d\n", idx, name, in->imm);
        continue;
      }
      struct lab_map *m = find_map(o, s->st_shndx, addend);
      if (!m) {
        fprintf(stderr, "релокация на неизвестный символ %s\n", name);
        return -1;
      }
      in->imm = m->fd;
      if (m->is_data) {
        in->src_reg = BPF_PSEUDO_MAP_VALUE;
        in[1].imm = (int)addend; /* смещение внутри значения */
        if (verbose)
          printf("  insn %4zu: %-8s -> BPF_PSEUDO_MAP_VALUE fd=%d, смещение %zu\n", idx, name,
                 m->fd, addend);
      } else {
        in->src_reg = BPF_PSEUDO_MAP_FD;
        in[1].imm = 0;
        if (verbose)
          printf("  insn %4zu: %-8s -> BPF_PSEUDO_MAP_FD    fd=%d\n", idx, name, m->fd);
      }
    }
  }
  return 0;
}

#define MAX_FUNCS 16

/*
 * Если в программе есть подпрограммы, ядру нужны их границы и типы (func_info).
 * Строим минимальный BTF: тип int, прототип «int f(void)» и по BTF_KIND_FUNC
 * на каждую функцию. Возвращает fd BTF или -1.
 */
static int load_func_btf(struct bpf_object_lite *o, struct bpf_func_info *info, size_t *n) {
  struct {
    struct btf_header hdr;
    unsigned char body[2048];
  } blob;
  struct btf_type types[MAX_FUNCS];
  char strs[1024] = "\0int";
  size_t str_len = 5, count = 0;
  size_t text_base = o->sh[o->xdp].sh_size / sizeof(struct bpf_insn);

  for (size_t i = 0; i < o->nsyms; i++) {
    const Elf64_Sym *s = &o->syms[i];
    if (ELF64_ST_TYPE(s->st_info) != STT_FUNC ||
        (s->st_shndx != o->xdp && s->st_shndx != o->text))
      continue;
    const char *name = o->strtab + s->st_name;
    if (count == MAX_FUNCS || str_len + strlen(name) + 1 > sizeof(strs))
      return -1;
    __u32 off = (__u32)((s->st_shndx == o->xdp ? 0 : text_base) +
                        s->st_value / sizeof(struct bpf_insn));
    size_t at = count; /* func_info должен идти по возрастанию смещений */
    for (; at && info[at - 1].insn_off > off; at--)
      info[at] = info[at - 1];
    info[at] = (struct bpf_func_info){off, (__u32)(3 + count)};
    types[count++] = (struct btf_type){.name_off = (__u32)str_len,
                                       .info = BTF_KIND_FUNC << 24, /* linkage: static */
                                       .type = 2};
    strcpy(strs + str_len, name);
    str_len += strlen(name) + 1;
  }

  struct {
    struct btf_type int_type;
    __u32 int_data;
    struct btf_type proto;
  } base = {{.name_off = 1, .info = BTF_KIND_INT << 24, .size = 4},
            (BTF_INT_SIGNED << 24) | 32,
            {.info = BTF_KIND_FUNC_PROTO << 24, .type = 1}};
  size_t func_len = count * sizeof(types[0]);
  size_t type_len = sizeof(base) + func_len;
  blob.hdr = (struct btf_header){.magic = BTF_MAGIC,
                                 .version = BTF_VERSION,
                                 .hdr_len = sizeof(blob.hdr),
                                 .type_len = (__u32)type_len,
                                 .str_off = (__u32)type_len,
                                 .str_len = (__u32)str_len};
  memcpy(blob.body, &base, sizeof(base));
  memcpy(blob.body + sizeof(base), types, func_len);
  memcpy(blob.body + type_len, strs, str_len);
  *n = count;

  union bpf_attr a;
  memset(&a, 0, sizeof(a));
  a.btf = ptr_to_u64(&blob);
  a.btf_size = (__u32)(sizeof(blob.hdr) + type_len + str_len);
  int fd = (int)sys_bpf(BPF_BTF_LOAD, &a);
  if (fd < 0)
    perror("BPF_BTF_LOAD");
  return fd;
}

int obj_load(struct bpf_object_lite *o, const char *prog_name, int verbose) {
  for (int i = 0; i < o->nmaps; i++) {
    if (create_map(o, &o->map[i]))
      return -1;
    if (verbose)
      printf("map %-8s fd=%d key=%u value=%u max_entries=%u\n", o->map[i].name, o->map[i].fd,
             o->map[i].def.key_size, o->map[i].def.value_size, o->map[i].def.max_entries);
  }

  size_t xdp_size = o->sh[o->xdp].sh_size;
  size_t text_size = o->text ? o->sh[o->text].sh_size : 0;
  if (xdp_size % sizeof(struct bpf_insn) || text_size % sizeof(struct bpf_insn))
    return -1;
  unsigned char *code = malloc(xdp_size + text_size);
  if (!code)
    return -1;
  memcpy(code, sec_data(o, o->xdp), xdp_size);
  if (text_size)
    memcpy(code + xdp_size, sec_data(o, o->text), text_size);

  size_t count = (xdp_size + text_size) / sizeof(struct bpf_insn);
  int fd = -1;
  if (!relocate(o, (struct bpf_insn *)code, count, verbose)) {
    struct bpf_func_info funcs[MAX_FUNCS];
    size_t nfuncs = 0;
    int btf_fd = -1;
    if (o->text && (btf_fd = load_func_btf(o, funcs, &nfuncs)) < 0) {
      free(code);
      return -1;
    }
    fd = load_xdp_prog_btf((struct bpf_insn *)code, count, prog_name, btf_fd, funcs, nfuncs);
    if (btf_fd >= 0)
      close(btf_fd); /* программа держит собственную ссылку на BTF */
    if (fd < 0)
      perror("BPF_PROG_LOAD");
    else if (verbose)
      printf("программа %s загружена: %zu инструкций, fd=%d\n", prog_name, count, fd);
  }
  free(code);
  return fd;
}

int obj_map_fd(const struct bpf_object_lite *o, const char *name) {
  for (int i = 0; i < o->nmaps; i++)
    if (!strcmp(o->map[i].name, name))
      return o->map[i].fd;
  return -1;
}

void obj_close(struct bpf_object_lite *o) {
  if (!o)
    return;
  for (int i = 0; i < o->nmaps; i++)
    if (o->map[i].fd >= 0)
      close(o->map[i].fd);
  free(o->file);
  free(o);
}
