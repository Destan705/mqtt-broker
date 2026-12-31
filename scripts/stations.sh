#!/bin/bash
# Fake weather stations. Each one sends its readings to the broker every few seconds.
#   topic:   stations/<city>/<reading>      for example  stations/ottawa/temperature
#   message: a number                       for example  21.4
#
# Use: scripts/stations.sh [city ...]       settings: HOST=127.0.0.1  INTERVAL=2

HOST=${HOST:-127.0.0.1}
INTERVAL=${INTERVAL:-2}

# prints a number between -$1 and +$1
wobble() { echo $(( RANDOM % (2 * $1 + 1) - $1 )); }

send() { mosquitto_pub -h "$HOST" -t "stations/$1/$2" -m "$3"; }

# One station: starts at a random reading, then drifts a little each time.
station() {
    local city=$1
    local temp=$(( 150 + RANDOM % 100 ))     # in tenths of a degree, so 215 = 21.5
    local humidity=$(( 40 + RANDOM % 30 ))   # percent
    local pm25=$(( 5 + RANDOM % 20 ))        # air quality: fine dust in the air

    while true; do
        send "$city" temperature "$(( temp / 10 )).$(( temp % 10 ))" || exit 1
        send "$city" humidity "$humidity" || exit 1
        send "$city" pm25 "$pm25" || exit 1
        sleep "$INTERVAL"

        temp=$(( temp + $(wobble 5) ))
        humidity=$(( humidity + $(wobble 2) ))
        pm25=$(( pm25 + $(wobble 2) ))

        # keep the readings believable
        (( temp < 50 )) && temp=50
        (( humidity < 0 )) && humidity=0
        (( humidity > 100 )) && humidity=100
        (( pm25 < 0 )) && pm25=0
    done
}

[ $# -eq 0 ] && set -- ottawa istanbul toronto

trap 'kill $(jobs -p) 2>/dev/null' EXIT
trap 'exit 0' INT TERM

for city in "$@"; do
    station "$city" &
done
wait
