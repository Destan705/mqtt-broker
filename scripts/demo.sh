#!/bin/bash
# Starts the broker, the fake stations and the dashboard. Ctrl+C stops all three.
#
# Use: make demo      or      make demo FILTER='stations/+/temperature'

cd "$(dirname "$0")/.." || exit 1
LOG=/tmp/broker.log

./hello > "$LOG" 2>&1 &
broker=$!
stations=

cleanup() {
    [ -n "$stations" ] && kill "$stations" 2>/dev/null
    kill -INT "$broker" 2>/dev/null
    wait 2>/dev/null
    echo
    echo "Demo stopped."
}
trap cleanup EXIT
trap 'exit 0' INT TERM

sleep 1
if ! kill -0 "$broker" 2>/dev/null; then
    echo "The broker did not start:"
    cat "$LOG"
    exit 1
fi

scripts/stations.sh &
stations=$!

scripts/dashboard.sh "${FILTER:-stations/#}"
