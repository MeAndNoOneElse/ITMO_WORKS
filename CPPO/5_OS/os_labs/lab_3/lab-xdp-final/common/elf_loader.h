/*
 * Маленький загрузчик объектных файлов BPF (без libbpf): создаёт maps, разрешает
 * релокации и вызывает BPF_PROG_LOAD.
 */
#ifndef LAB_ELF_LOADER_H
#define LAB_ELF_LOADER_H

#include <stddef.h>

struct bpf_object_lite;

/* Читает ELF. Ничего в ядре пока не создаётся. NULL при ошибке. */
struct bpf_object_lite *obj_open(const char *path);
/* Меняет начальное значение глобальной переменной из .data/.rodata до загрузки. */
int obj_set_global(struct bpf_object_lite *o, const char *name, const void *value, size_t size);
/* Создаёт maps, патчит инструкции, загружает программу. Возвращает fd или -1. */
int obj_load(struct bpf_object_lite *o, const char *prog_name, int verbose);
/* fd карты по имени переменной или -1. */
int obj_map_fd(const struct bpf_object_lite *o, const char *name);
void obj_close(struct bpf_object_lite *o);

#endif
