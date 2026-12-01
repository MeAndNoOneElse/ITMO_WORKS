#!/bin/sh
# Этап 7 без Python: проверка libbpf-загрузчика RPS.
# Логи выводятся на консоль.
#   sudo tests/part4/run_stage_libbpf.sh
set -u
cd "$(dirname "$0")/../.."

echo "===== этап 7: libbpf-загрузчик RPS"

# --- Сборка BPF-объекта и userspace-загрузчика ---
echo "\$ make -s build/rps_libbpf.bpf.o build/rps_libbpf"
make -s build/rps_libbpf.bpf.o build/rps_libbpf || exit 1
echo "объект собран: $(stat -c %s build/rps_libbpf.bpf.o) байт"
echo "загрузчик собран: $(stat -c %s build/rps_libbpf) байт"

echo ""
echo "\$ llvm-readelf -r build/rps_libbpf.bpf.o | head -5"
llvm-readelf -r build/rps_libbpf.bpf.o | head -5

echo ""
echo "\$ llvm-objdump -d build/rps_libbpf.bpf.o | grep -c ':' "
llvm-objdump -d build/rps_libbpf.bpf.o | grep -c ':'

# --- Подъём стенда ---
ip netns add xdp-ns 2>/dev/null || true
ip link add xdp-host type veth peer name xdp-peer 2>/dev/null || true
ip link set xdp-peer netns xdp-ns 2>/dev/null || true
ip addr add 10.200.1.1/24 dev xdp-host 2>/dev/null || true
ip -n xdp-ns addr add 10.200.1.2/24 dev xdp-peer 2>/dev/null || true
ip -n xdp-ns addr add 10.200.1.3/24 dev xdp-peer 2>/dev/null || true
ip link set xdp-host up 2>/dev/null || true
ip -n xdp-ns link set xdp-peer up 2>/dev/null || true
ip -n xdp-ns link set lo up 2>/dev/null || true

sleep 0.5

# --- Запуск загрузчика в фоне ---
echo ""
echo "\$ ./build/rps_libbpf xdp-host -i 3600 -o build/rps_libbpf.bpf.o &"
./build/rps_libbpf xdp-host -i 3600 -o build/rps_libbpf.bpf.o > /tmp/rps_libbpf.out 2>&1 & LPID=$!
sleep 1

# --- Отправка трафика ---
for src in 10.200.1.2 10.200.1.3; do
  echo "\$ ip netns exec xdp-ns ping -q -c 50 -I $src 10.200.1.1"
  ip netns exec xdp-ns ping -q -c 50 -I $src 10.200.1.1 2>/dev/null || true
  sleep 0.5
done

# --- Остановка и статистика ---
kill -INT $LPID 2>/dev/null; wait $LPID 2>/dev/null
echo ""
echo "===== вывод загрузчика libbpf:"
cat /tmp/rps_libbpf.out
rm -f /tmp/rps_libbpf.out

ip netns del xdp-ns 2>/dev/null || true
echo ""
echo "libbpf-загрузчик этапа 7 собран, загружен и протестирован."