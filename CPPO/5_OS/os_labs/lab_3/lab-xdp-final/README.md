# Лабораторная работа «BPF. XDP»

eBPF на примере XDP: от «голого» C и системного вызова `bpf(2)` до библиотеки libbpf.

## Структура (5 папок)

```
lab-xdp-final/
├── Makefile                 # сборка всех этапов
├── src/                     # исходники этапов 1–8
├── common/                  # общий код (обёртка bpf(2), ELF-загрузчик, хелперы)
├── tools/                   # инструменты (bpfinfo, netns, ping, bpflib)
├── scripts/                 # скрипты стенда (network namespace + veth)
└── tests/                   # тесты: part1/, part2/, part3/
```

## Этапы

| Этап | Описание | Файлы |
|------|----------|-------|
| 1 | Тривиальный XDP-фильтр (`XDP_PASS`) | `src/pass.bpf.c` |
| 2 | Загрузка и `BPF_PROG_TEST_RUN` | `src/load_xdp.c` |
| 3 | Подключение к интерфейсу (`BPF_LINK_CREATE`) | `src/load_xdp.c` |
| 4 | Verifier, блокировка IPv4, циклы | `src/bad.bpf.c`, `src/ipv4_drop.bpf.c` |
| 5 | Блокировка по IP `10.200.1.2` | `src/ip_block.bpf.c` |
| 6 | Ограничитель RPS без libbpf | `src/rps.bpf.c`, `src/rps_loader.c` |
| 7 | RPS на libbpf | `src/rps_libbpf.c`, `src/rps_libbpf.bpf.c` | требует `libbpf-dev` |
| 8 | XML-детектор/фильтр | `src/xml.bpf.c`, `src/xml_loader.c` |

## Сборка

```bash
make                 # этапы 1–6 и 8
make rps_libbpf      # этап 7 (нужен пакет libbpf-dev)
make clean           # удалить артефакты сборки
```

## Сетевой стенд

```bash
sudo scripts/setup_netns.sh   # поднять (один раз)
sudo scripts/teardown_netns.sh # удалить
```

Стенд: `xdp-host` (10.200.1.1) ↔ `xdp-peer` в namespace `xdp-ns` (10.200.1.2, 10.200.1.3).

## Запуск тестов

```bash
sudo tests/part1/run_stages_1_5.sh                          # этапы 1–5
sudo tests/part2/run_stage_rps.sh src/rps_loader src/rps.bpf.o logs/06-rps.log   # этап 6
sudo tests/part3/run_stage_xml.sh                            # этап 8
```

## Подробнее

Полное описание этапов и результатов — в `report.md`. Теория — в `THEORY.md` (если был скопирован).

## Требования

- `clang` с целью `bpf` (`clang --print-targets | grep bpf`)
- `llvm`, `gcc`, `make`
- `libbpf-dev` — только для этапа 7
- Ядро Linux 5.12+ (для `bpf_loop`, атомарных операций, XDP через `bpf_link`)


