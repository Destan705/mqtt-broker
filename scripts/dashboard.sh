#!/bin/bash
# Shows the latest message on every topic that matches a filter.
#
# Use: scripts/dashboard.sh [filter]        for example  scripts/dashboard.sh 'stations/+/temperature'

HOST=${HOST:-127.0.0.1}
FILTER=${1:-stations/#}

declare -A latest     # topic -> its last message
count=0

mosquitto_sub -h "$HOST" -v -t "$FILTER" | while read -r topic value; do
    latest[$topic]=$value
    count=$(( count + 1 ))

    printf '\033[H\033[J'      # clear the screen
    echo "Subscribed to: $FILTER"
    echo "Messages so far: $count   (Ctrl+C to stop)"
    echo
    for t in "${!latest[@]}"; do
        printf '  %-32s %8s\n' "$t" "${latest[$t]}"
    done | sort
done
