#!/bin/sh
# Удаление namespace уничтожает и пару veth.
# Не падает, если namespace уже не существует.
ip netns del xdp-ns 2>/dev/null || true