#!/bin/bash
# Starts the broker and sends it 16 broken packets. It must refuse them all.
#
# Use: make broken      or      make broken ROUNDS=3

ROUNDS=${1:-1}
root="$(cd "$(dirname "$0")/.." && pwd)"

port_open() { (exec 3<>/dev/tcp/127.0.0.1/1883) 2>/dev/null; }

if port_open; then
    echo "Something already uses port 1883. Stop it first."
    exit 1
fi

# work in an empty folder, so the test never touches a real log
folder=$(mktemp -d)
cd "$folder" || exit 1

"$root/hello" > broker.log 2>&1 &
broker=$!
trap 'kill -INT "$broker" 2>/dev/null; wait "$broker" 2>/dev/null; rm -rf "$folder"' EXIT

for _ in $(seq 1 100); do
    port_open && break
    sleep 0.05
done

python3 "$root/tests/broken_packets.py" "$ROUNDS"
