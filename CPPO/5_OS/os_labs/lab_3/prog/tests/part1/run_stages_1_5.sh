#!/bin/sh
# Тесты этапов 1–5 без Python. Логи выводятся на консоль.
# Используются системные утилиты: ip, ping, bpfinfo.
set -u
cd "$(dirname "$0")/../.."
INC=/usr/include/$(gcc -print-multiarch)
make -s all || exit 1

# === Этап 1: байткод pass.bpf.c ===
clang --print-targets | grep bpf
for opt in -O0 -O2 "-O2 -g"; do
  echo "===== pass.bpf.c, clang $opt"
  clang -target bpf $opt -I$INC -c src/pass.bpf.c -o /tmp/pass.o
  llvm-objdump --disassemble /tmp/pass.o
  echo "размер объектного файла: $(stat -c %s /tmp/pass.o) байт"
  llvm-readelf -S -s /tmp/pass.o
done
echo "===== байткод секции xdp (-O2)"
od -A x -t x1 build/pass.bpf.bin
rm -f /tmp/pass.o

# === Этап 2: загрузка и BPF_PROG_TEST_RUN ===
./build/load_xdp build/pass.bpf.bin

# === Подъём стенда (ip netns + veth) ===
ip netns add xdp-ns 2>/dev/null || true
ip link add xdp-host type veth peer name xdp-peer 2>/dev/null || true
ip link set xdp-peer netns xdp-ns 2>/dev/null || true
ip addr add 10.200.1.1/24 dev xdp-host 2>/dev/null || true
ip -n xdp-ns addr add 10.200.1.2/24 dev xdp-peer 2>/dev/null || true
ip -n xdp-ns addr add 10.200.1.3/24 dev xdp-peer 2>/dev/null || true
ip link set xdp-host up 2>/dev/null || true
ip -n xdp-ns link set xdp-peer up 2>/dev/null || true
ip -n xdp-ns link set lo up 2>/dev/null || true

attach() { ./build/load_xdp "$1" xdp-host & LPID=$!; sleep 1; }
detach() { kill -TERM $LPID 2>/dev/null; wait $LPID 2>/dev/null; }

# === Этап 3: подключение к интерфейсу ===
echo "### без фильтра"
ip netns exec xdp-ns ping -I 10.200.1.2 -c 3 10.200.1.1
ip netns exec xdp-ns ping -I 10.200.1.3 -c 3 10.200.1.1
echo "### pass подключён"; attach build/pass.bpf.bin
./build/bpfinfo show
ID=$(./build/bpfinfo show | awk -F: '/name xdp_lab/{print $1; exit}')
echo "\$ bpfinfo xlated $ID"; ./build/bpfinfo xlated "$ID"
echo "\$ bpfinfo jited $ID"; ./build/bpfinfo jited "$ID"
ip netns exec xdp-ns ping -I 10.200.1.2 -c 3 10.200.1.1
ip netns exec xdp-ns ping -I 10.200.1.3 -c 3 10.200.1.1
detach

# === Этап 4: verifier ===
# Компилируем bad и ipv4_drop в .bin (Makefile не строит их автоматически)
clang -target bpf -O2 -I$INC -c src/bad.bpf.c -o /tmp/bad.o
llvm-objcopy --dump-section xdp=/tmp/bad.bin /tmp/bad.o /dev/null
clang -target bpf -O2 -I$INC -c src/ipv4_drop.bpf.c -o /tmp/ipv4_drop.o
llvm-objcopy --dump-section xdp=/tmp/ipv4_drop.bin /tmp/ipv4_drop.o /dev/null

echo "===== bad"; ./build/load_xdp /tmp/bad.bin; echo "код возврата: $?"
echo "===== ipv4_drop"; ./build/load_xdp /tmp/ipv4_drop.bin; echo "код возврата: $?"

echo "===== bad.bpf.c, собранный с -O0 (как в логе из задания)"
clang -target bpf -O0 -I$INC -c src/bad.bpf.c -o /tmp/bad0.o
llvm-objcopy --dump-section xdp=/tmp/bad0.bin /tmp/bad0.o /dev/null
./build/load_xdp /tmp/bad0.bin; rm -f /tmp/bad0.o /tmp/bad0.bin

echo "===== незавершающийся фильтр (бесконечный цикл ja +0)"
printf '\xb4\x00\x00\x00\x02\x00\x00\x00\x5f\x00\x00\x00\xff\xff\xff\xff' > /tmp/loop.bin
./build/load_xdp /tmp/loop.bin; echo "код возврата: $?"
rm -f /tmp/loop.bin

echo "===== ipv4_drop на интерфейсе"; attach /tmp/ipv4_drop.bin
ip netns exec xdp-ns ping -I 10.200.1.2 -c 3 10.200.1.1
ip netns exec xdp-ns ping -I 10.200.1.3 -c 3 10.200.1.1
detach
rm -f /tmp/bad.o /tmp/bad.bin /tmp/ipv4_drop.o /tmp/ipv4_drop.bin

# === Этап 5: блокировка по IP ===
echo "### без фильтра"
ip netns exec xdp-ns ping -I 10.200.1.2 -c 3 10.200.1.1
ip netns exec xdp-ns ping -I 10.200.1.3 -c 3 10.200.1.1
echo "### ip_block подключён"; attach build/ip_block.bpf.bin
ID=$(./build/bpfinfo show | awk -F: '/name xdp_lab/{print $1; exit}')
echo "\$ байткод в объектном файле"; llvm-objdump -d build/ip_block.bpf.o | sed -n '/<ip_block>:/,$p'
echo "\$ bpfinfo xlated $ID"; ./build/bpfinfo xlated "$ID"
ip netns exec xdp-ns ping -I 10.200.1.2 -c 3 10.200.1.1
ip netns exec xdp-ns ping -I 10.200.1.3 -c 3 10.200.1.1
detach
echo "### после отключения"
ip netns exec xdp-ns ping -I 10.200.1.2 -c 3 10.200.1.1
ip netns exec xdp-ns ping -I 10.200.1.3 -c 3 10.200.1.1

ip netns del xdp-ns 2>/dev/null || true