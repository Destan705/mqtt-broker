#!/bin/bash
# Measures our broker and Mosquitto in exactly the same way, one after the other.
#   make bench                  the real test
#   make bench MESSAGES=10000   a quick try
# Run it while nothing else is busy, or the numbers are too low.

MESSAGES=${1:-100000}
HERE=$(pwd)
DIR=$(mktemp -d)          # our log file goes here, not in your folder
BROKER=
trap '[ -n "$BROKER" ] && kill -INT $BROKER 2>/dev/null; rm -r "${DIR:?}"' EXIT
cd "$DIR" || exit 1

# waits until a broker accepts connections on port $1
wait_for() {
    for i in $(seq 50); do
        if (exec 3<>/dev/tcp/127.0.0.1/"$1") 2>/dev/null; then return 0; fi
        sleep 0.1
    done
    echo "The broker on port $1 did not start."
    exit 1
}

if (exec 3<>/dev/tcp/127.0.0.1/1883) 2>/dev/null; then
    echo "Port 1883 is in use. Stop the other broker first."
    exit 1
fi

echo "=== Our broker ==="
"$HERE/fast" > /dev/null 2>&1 &
BROKER=$!
wait_for 1883
"$HERE/bench" 1883 "$MESSAGES"
kill -INT $BROKER; wait $BROKER; BROKER=

echo
echo "=== Mosquitto ==="
if ! command -v mosquitto > /dev/null; then
    echo "Not installed. Build the Docker image again: docker build -t mqtt-dev ."
    exit 0
fi
printf 'listener 1884 127.0.0.1\nallow_anonymous true\n' > mosquitto.conf
mosquitto -c mosquitto.conf > /dev/null 2>&1 &
BROKER=$!
wait_for 1884
"$HERE/bench" 1884 "$MESSAGES"
