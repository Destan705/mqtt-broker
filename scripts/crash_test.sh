#!/bin/bash
# Kills the broker again and again while a client is sending, and checks that
# no confirmed message is lost.
#
# Use: make crash      or      make crash ROUNDS=30
#
# kill -9 tests a crash of the broker, not a power cut of the whole computer.

ROUNDS=${1:-10}
broker_program="$(cd "$(dirname "$0")/.." && pwd)/hello"

# work in an empty folder, so the test never touches a real log
folder=$(mktemp -d)
cd "$folder" || exit 1
touch confirmed.txt received.txt

broker=
trap 'kill -9 "$broker" 2>/dev/null; rm -rf "$folder"' EXIT

port_open() { (exec 3<>/dev/tcp/127.0.0.1/1883) 2>/dev/null; }

start_broker() {
    "$broker_program" >> broker.log 2>&1 &
    broker=$!
    disown "$broker"          # don't print "Killed" every round
    for _ in $(seq 1 100); do
        port_open && return
        sleep 0.05
    done
    echo "The broker did not start:"
    tail -5 broker.log
    exit 1
}

# ayse comes back for a moment, and writes down what she gets
ayse() { timeout "$1" mosquitto_sub -c -i ayse -q 1 -t okul >> received.txt 2>/dev/null; }

if port_open; then
    echo "Something already uses port 1883. Stop it first."
    exit 1
fi

middle=0                      # how many crashes came while Mehmet was sending
start_broker
ayse 1                        # she subscribes, then leaves

for round in $(seq 1 "$ROUNDS"); do

    # kill the broker at a random moment, while Mehmet is sending
    ( sleep 0.0$((RANDOM % 10)); kill -9 "$broker" ) &
    killer=$!

    # 90, because the broker keeps at most 100 messages for a client that is away
    for i in $(seq 1 90); do
        # did the broker confirm this message?
        if mosquitto_pub -q 1 -t okul -m "$round-$i" 2>/dev/null; then
            echo "$round-$i" >> confirmed.txt
        fi
    done
    wait "$killer"

    # did the crash come while he was still sending?
    count=$(grep -c "^$round-" confirmed.txt)
    [ "$count" -lt 90 ] && middle=$((middle + 1))

    start_broker
    ayse 1
    echo "Round $round: broker killed and restarted, $count messages confirmed"
done

ayse 2                        # one last look, in case something was still on its way

sort -u confirmed.txt -o confirmed.txt
sort -u received.txt -o received.txt

# confirmed, but never received = lost
lost=$(comm -23 confirmed.txt received.txt | wc -l)
confirmed=$(wc -l < confirmed.txt)

echo "Confirmed: $confirmed, lost: $lost, crashes while sending: $middle of $ROUNDS"

if [ "$confirmed" -eq 0 ]; then
    echo "Crash test FAILED: no message was ever confirmed"
    exit 1
fi

if [ "$lost" -eq 0 ]; then
    echo "Crash test passed"
else
    echo "Crash test FAILED, these were lost:"
    comm -23 confirmed.txt received.txt | head
    exit 1
fi
