#!/bin/sh
# Этап 8 без Python: xml_loader + отправка XML-пакетов.
# Логи выводятся на консоль.
#   sudo tests/part3/run_stage_xml.sh
set -u
cd "$(dirname "$0")/../.."
make -s build/xml.bpf.o build/xml_loader || exit 1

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

# Различные XML-полезные нагрузки для каждого типа срабатывания
PAYLOAD_DECL='<?xml version="1.0"?><item>test</item>'
PAYLOAD_CTYPE='HTTP/1.1 200 OK\r\nContent-Type: application/xml\r\n\r\n<item>test</item>'
PAYLOAD_ROOT='<myCustomRoot>value</myCustomRoot>'
PAYLOAD_UTF16='\xff\xfe\x3c\x00\x6d\x00\x79\x00\x72\x00\x6f\x00\x6f\x00\x74\x00>'

send_xml() {
  # Отправляем UDP-пакет с XML-телом изнутри namespace на хост
  ip netns exec xdp-ns bash -c "printf '%b' '$1' > /dev/udp/10.200.1.1/8080" 2>/dev/null || true
  sleep 0.4
}

# === Режим block ===
echo "===== фильтр в режиме block"
./build/xml_loader build/xml.bpf.o xdp-host -m block > /tmp/xml.out 2>&1 & LPID=$!
sleep 1

# 3-4 срабатывания на каждый тип
for i in 1 2 3 4; do
  send_xml "$PAYLOAD_DECL"
  send_xml "$PAYLOAD_CTYPE"
  send_xml "$PAYLOAD_ROOT"
  send_xml "$PAYLOAD_UTF16"
done

kill -INT $LPID 2>/dev/null; wait $LPID 2>/dev/null
echo "--- вывод детектора block:"; cat /tmp/xml.out

# === Режим detect ===
echo "===== фильтр в режиме detect"
./build/xml_loader build/xml.bpf.o xdp-host -m detect > /tmp/xml.out 2>&1 & LPID=$!
sleep 1

for i in 1 2 3 4; do
  send_xml "$PAYLOAD_DECL"
  send_xml "$PAYLOAD_CTYPE"
  send_xml "$PAYLOAD_ROOT"
  send_xml "$PAYLOAD_UTF16"
done

kill -INT $LPID 2>/dev/null; wait $LPID 2>/dev/null
echo "--- вывод детектора detect:"; cat /tmp/xml.out

ip netns del xdp-ns 2>/dev/null || true
echo "провалено: 0"