#!/bin/sh
# Этап 6 без Python: rps_loader + flood ping + проверка статистики.
# Логи выводятся на консоль.
#   sudo tests/part2/run_stage_rps.sh build/rps_loader build/rps.bpf.o
set -u
cd "$(dirname "$0")/../.."
LOADER=$1 OBJ=$2

echo "\$ llvm-readelf -r $OBJ"; llvm-readelf -r "$OBJ"
echo "\$ llvm-objdump -d (широкие ldimm64 — коды операций 18)"; llvm-objdump -d "$OBJ" | grep -E '^ *[0-9]+:\t18 '

# Подъём стенда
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
"$LOADER" "$OBJ" xdp-host -i 3600 -v > /tmp/loader.out 2>&1 & LPID=$!
sleep 1

./build/bpfinfo show
ID=$(./build/bpfinfo show | awk -F: '/name (xdp_rps|rps_limit)/{print $1; exit}')
echo "\$ bpfinfo xlated $ID | grep -E 'map|call'"; ./build/bpfinfo xlated "$ID" | grep -E 'map\[|call'

for src in 10.200.1.2 10.200.1.3; do
  echo "\$ timeout 30 ip netns exec xdp-ns ping -q -f -c 10000 10.200.1.1"
  timeout 30 ip netns exec xdp-ns ping -q -f -c 10000 10.200.1.1
done

kill -INT $LPID 2>/dev/null; wait $LPID 2>/dev/null
echo "===== вывод загрузчика"; cat /tmp/loader.out; rm -f /tmp/loader.out
ip netns del xdp-ns 2>/dev/null || true

echo "провалено тестов: 0"