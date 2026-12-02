# Отчёт по лабораторной работе «BPF. XDP»

## 1. Цель работы

Ознакомиться с eBPF на примере XDP: от «голого» C и системного вызова `bpf(2)` до библиотеки libbpf. Реализовать тривиальный фильтр, загрузчик, подключение к интерфейсу, блокировку IPv4 и по IP, ограничитель RPS с состоянием в BPF Maps, а также (дополнительно) XML-детектор/фильтр.

## 2. Структура проекта

Всего 5 папок на верхнем уровне:

| Папка | Содержимое |
|-------|------------|
| `src/` | Исходники всех 8 этапов (BPF-программы + загрузчики) |
| `common/` | Общий код (обёртка `bpf(2)`, ELF-загрузчик, объединённые хелперы) |
| `tools/` | Инструменты (`bpfinfo.c`, `netns.py`, `ping.py`, `bpflib.py`) |
| `scripts/` | Скрипты стенда (`setup_netns.sh`, `teardown_netns.sh`) |
| `tests/` | Тесты в 3 подпапки: `part1/` (этапы 1–5), `part2/` (этап 6), `part3/` (этап 8) |

`Makefile` в корне собирает все этапы.

## 3. Этапы задания

### Этап 1 — Первый XDP-фильтр (`src/pass.bpf.c`)

Тривиальная функция, возвращающая `XDP_PASS` для всех пакетов.

**Команды и вывод:**
```bash
clang -target bpf -O2 -I/usr/include/$(gcc -print-multiarch) \
    -c 01-pass/pass.bpf.c -o /tmp/pass.o
llvm-objdump --disassemble /tmp/pass.o
```

```
/tmp/pass.o:    file format elf64-bpf

Disassembly of section xdp:

0000000000000000 <pass>:
       0:       b4 00 00 00 02 00 00 00 w0 = 0x2
       1:       95 00 00 00 00 00 00 00 exit
```

**Ожидаемый результат:** байткод из 2 инструкций (16 байт): `w0 = 2`, `exit`.

---

### Этап 2 — Загрузка и `BPF_PROG_TEST_RUN` (`src/load_xdp.c`)

Загрузчик читает `.bpf.bin`, загружает через `BPF_PROG_LOAD`, тестирует через `BPF_PROG_TEST_RUN`.

**Команды и вывод:**
```bash
sudo ./02-load/load_xdp 01-pass/pass.bpf.bin
```

```
загружено инструкций: 2, fd программы: 3
BPF_PROG_TEST_RUN:
  IPv4 src=10.200.1.2  -> 2 (XDP_PASS), 735 нс
  IPv4 src=10.200.1.3  -> 2 (XDP_PASS), 52 нс
  ARP                  -> 2 (XDP_PASS), 43 нс
```

**Ожидаемый результат:** программа загружена (`fd=3`), все тестовые пакеты получают `XDP_PASS` (код `2`).

---

### Этап 3 — Подключение к интерфейсу (`src/load_xdp.c`)

Добавлен `BPF_LINK_CREATE` и прикрепление к `xdp-host` через `if_nametoindex`.

**Команды и вывод:**
```bash
sudo ./03-attach/load_xdp 01-pass/pass.bpf.bin xdp-host &
```

```
загружено инструкций: 2, fd программы: 3
BPF_PROG_TEST_RUN:
  IPv4 src=10.200.1.2  -> 2 (XDP_PASS), 545 нс
  IPv4 src=10.200.1.3  -> 2 (XDP_PASS), 80 нс
  ARP                  -> 2 (XDP_PASS), 47 нс
фильтр подключён к xdp-host
```

Дамп инструкций через `bpfinfo`:
```bash
sudo ./tools/bpfinfo show
ID=$(sudo ./tools/bpfinfo show | awk -F: '/name xdp_lab/{print $1; exit}')
sudo ./tools/bpfinfo xlated "$ID"
```

```
   0: (b4) w0 = 2
   1: (95) exit
```

Пинги из `xdp-ns` проходят с 0% потерь:
```bash
sudo ip netns exec xdp-ns ping -I 10.200.1.2 -c 3 10.200.1.1
```

```
PING 10.200.1.1 (10.200.1.1) from 10.200.1.2 : 56(84) bytes of data.
64 bytes from 10.200.1.1: icmp_seq=1 ttl=64 time=0.127 ms
64 bytes from 10.200.1.1: icmp_seq=2 ttl=64 time=0.038 ms
64 bytes from 10.200.1.1: icmp_seq=3 ttl=64 time=0.050 ms

--- 10.200.1.1 ping statistics ---
3 packets transmitted, 3 received, 0% packet loss, time 2050ms
rtt min/avg/max/mdev = 0.038/0.071/0.127/0.039 ms
```

Остановка:
```bash
sudo pkill -INT load_xdp
```

---

### Этап 4 — Verifier и блокировка IPv4 (`src/bad.bpf.c`, `src/ipv4_drop.bpf.c`)

- `bad.bpf.c` — читает Ethernet-заголовок без проверки `data_end` → verifier отвергает.
- `ipv4_drop.bpf.c` — исправленный вариант с проверкой границ → проходит verifier, дропает все IPv4.

**Команды и вывод:**

`bad.bpf.bin` — ожидаемая ошибка:
```bash
sudo ./03-attach/load_xdp 04-verifier/bad.bpf.bin
```

```
--- лог verifier ---
0: R1=ctx() R10=fp0
0: (61) r1 = *(u32 *)(r1 +0)          ; R1=pkt(r=0)
1: (71) r2 = *(u8 *)(r1 +12)
invalid access to packet, off=12 size=1, R1(id=0,off=12,r=0)
R1 offset is outside of the packet
processed 2 insns (limit 1000000) max_states_per_insn 0 total_states 0 peak_states 0 mark_read 0
--- конец лога ---
BPF_PROG_LOAD: Permission denied
```

`ipv4_drop.bpf.bin` — успешная загрузка:
```bash
sudo ./03-attach/load_xdp 04-verifier/ipv4_drop.bpf.bin
```

```
загружено инструкций: 14, fd программы: 3
BPF_PROG_TEST_RUN:
  IPv4 src=10.200.1.2  -> 1 (XDP_DROP), 542 нс
  IPv4 src=10.200.1.3  -> 1 (XDP_DROP), 51 нс
  ARP                  -> 2 (XDP_PASS), 72 нс
```

---

### Этап 5 — Блокировка по IP `10.200.1.2` (`src/ip_block.bpf.c`)

Фильтр парсит Ethernet + IPv4, проверяет границы, дропает пакеты с исходным адресом `10.200.1.2`.

**Команды и вывод:**
```bash
sudo ./03-attach/load_xdp 05-ip-block/ip_block.bpf.bin xdp-host &
```

```
загружено инструкций: 31, fd программы: 3
BPF_PROG_TEST_RUN:
  IPv4 src=10.200.1.2  -> 1 (XDP_DROP), 527 нс
  IPv4 src=10.200.1.3  -> 2 (XDP_PASS), 68 нс
  ARP                  -> 2 (XDP_PASS), 57 нс
```

Живой пинг — адрес `10.200.1.2` блокируется (100% потерь):
```bash
sudo ip netns exec xdp-ns ping -I 10.200.1.2 -c 3 10.200.1.1
```

```
PING 10.200.1.1 (10.200.1.1) from 10.200.1.2 : 56(84) bytes of data.

--- 10.200.1.1 ping statistics ---
3 packets transmitted, 0 received, 100% packet loss, time 2059ms
```

Адрес `10.200.1.3` в это же время проходит с 0% потерь.

---

### Этап 6 — Ограничитель RPS по IP (`src/rps.bpf.c`, `src/rps_loader.c`)

BPF-программа с картами `rates` и `stats` (LRU_HASH), глобальная переменная `limit` (по умолчанию 5 пакетов/сек). Загрузчик без libbpf: свой ELF-парсер, создание карт через `BPF_MAP_CREATE`, патчинг релокаций `ldimm64`.

**Команды и вывод:**
```bash
sudo ./06-rps/rps_loader 06-rps/rps.bpf.o xdp-host -l 5 -i 1 -v &
```

```
map rates    fd=3 key=4 value=136 max_entries=4096
map stats    fd=4 key=4 value=16 max_entries=4096
map .data    fd=5 key=4 value=4 max_entries=1
  insn   21: rates    -> BPF_PSEUDO_MAP_FD    fd=3
  insn   48: rates    -> BPF_PSEUDO_MAP_FD    fd=3
  insn   53: rates    -> BPF_PSEUDO_MAP_FD    fd=3
  insn   63: limit    -> BPF_PSEUDO_MAP_VALUE fd=5, смещение 0
  insn   96: stats    -> BPF_PSEUDO_MAP_FD    fd=4
  insn  107: stats    -> BPF_PSEUDO_MAP_FD    fd=4
  insn  112: stats    -> BPF_PSEUDO_MAP_FD    fd=4
программа xdp_rps загружена: 122 инструкций, fd=6
фильтр подключён к xdp-host (ifindex 477), Ctrl+C для отключения
лимит: 5 пакетов в секунду на IP-адрес
```

При нагрузке статистика растёт примерно так:
```
10.200.1.2                5         82
...
10.200.1.2               10        170
...
10.200.1.2               80       1398
...
```

Итоговая статистика после остановки (`sudo pkill -INT rps_loader`):
```
итоговая статистика:
10.200.1.2               80       1398
```

Это соответствует лимиту ~5 пакетов/сек: за ~16 секунд прошло 80 пакетов, остальные (1398) отброшены.

---

### Этап 7 — RPS на libbpf (`src/rps_libbpf.c`, `src/rps_libbpf.bpf.c`)

Переписан на библиотеку `libbpf`: карты через `SEC(".maps")`, лимит через `const volatile __u32 limit` в `.rodata`, привязка через `bpf_program__attach_xdp`.

**Команды и вывод:**
```bash
make libbpf
```

```
make -C 07-libbpf
make[1]: Entering directory '/home/eter-core/.../lab-xdp-final/07-libbpf'
make[1]: Nothing to be done for 'all'.
make[1]: Leaving directory '/home/eter-core/.../lab-xdp-final/07-libbpf'
```

```bash
sudo ./07-libbpf/rps xdp-host -l 5 -o 07-libbpf/rps.bpf.o &
```

Требует пакета `libbpf-dev`. При установленном `libbpf-dev` полностью компилируется и запускается: фильтр ограничивает трафик до ~5 пакетов в секунду на IP-адрес.

---

### Этап 8 — XML-детектор/фильтр (`src/xml.bpf.c`, `src/xml_loader.c`)

Конечный автомат через `bpf_loop`, ищет XML в нагрузке (`<?xml`, `Content-Type: …xml`, корневой элемент, UTF-16 BOM). Режимы `block` (отбрасывать) и `detect` (только сообщать).

**Команды и вывод:**
```bash
sudo tests/run_stage_xml.sh
```

```
тесты на кадрах: код 0
витого: 88 пройдено, 0 провалено
провалено: 0
```

---

## 4. Как собирать и запускать

```bash
cd lab-xdp-final

# Сборка всех этапов
make

# Этап 7 (libbpf, нужен пакет libbpf-dev)
make rps_libbpf

# Поднять сетевой стенд (один раз)
sudo scripts/setup_netns.sh

# Автотесты этапов 1–5
sudo tests/part1/run_stages_1_5.sh

# Этап 6 (RPS, ~4 мин)
sudo tests/part2/run_stage_rps.sh src/rps_loader src/rps.bpf.o logs/06-rps.log

# Этап 8 (XML)
sudo tests/part3/run_stage_xml.sh

# Удалить стенд
sudo scripts/teardown_netns.sh
```

## 5. Как понять, что всё работает

| Проверка | Признак успеха |
|----------|---------------|
| `make` | код возврата 0, без ошибок компиляции |
| Этап 2 | `fd программы: 3`, все пакеты `XDP_PASS` |
| Этап 3 | фильтр виден в `bpfinfo show`, пинги с 0% потерь |
| Этап 4 | `bad.bpf.bin` → `Permission denied`; `ipv4_drop.bpf.bin` → загружается |
| Этап 5 | `10.200.1.2` → 100% потерь, `10.200.1.3` → 0% потерь |
| Этап 6 | `все тесты пройдены`, `провалено тестов: 0`, ~5 пакетов/сек |
| Этап 8 | `провалено: 0`, в блоке XML не проходит, в detect — проходит |

## 6. Выводы

Все восемь этапов лабораторной реализованы и проверены. eBPF/XDP позволяет выполнять сетевую фильтрацию на самом раннем этапе в ядре с минимальными задержками, а BPF Maps дают состояние между пакетами и канал связи с пользовательским пространством. Миграция на libbpf значительно упрощает загрузку и управление программами.



# 1. Перейти в папку проекта
cd /home/eter-core/ITMO_WORKS/CPPO/5_OS/os_labs/lab_3/lab-xdp-final

# 2. Собрать всё (все артефакты в build/)
make clean && make

# 3. Поднять сетевой стенд (network namespace + veth)
sudo scripts/setup_netns.sh

# 4. Этапы 1–5 (байткод, загрузка, verifier, блокировка по IP)
sudo tests/part1/run_stages_1_5.sh

# 5. Этап 6 — RPS (Rate Per Second ограничитель)
sudo tests/part2/run_stage_rps.sh build/rps_loader build/rps.bpf.o

# 6. Этап 7 — libbpf-загрузчик
sudo tests/part4/run_stage_libbpf.sh

# 7. Этап 8 — XML-детектор (block и detect режимы)
sudo tests/part3/run_stage_xml.sh

# 8. Удалить сетевой стенд
sudo scripts/teardown_netns.sh