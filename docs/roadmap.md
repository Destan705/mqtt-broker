# Roadmap

Every remaining ticket, with dates. Features are done by December 18, and durability and polish by December 29.
Each row ends with a check I can demonstrate.

## Done

| Ticket | What | Check |
|---|---|---|
| MB-8 | Docker environment, Makefile with sanitizers, repo | builds in the container |
| MB-9 | TCP server on port 1883 | accepts a client and shuts down cleanly on Ctrl+C |
| MB-10 | Packet parser, `CONNECT` and `CONNACK` | `mosquitto_sub` connects; malformed packets are rejected without a crash |

## Phase 1: features (Dec 8–18)

| Dates | Ticket | What | Check |
|---|---|---|---|
| Dec 8–10 | MB-11 | Non-blocking `epoll` loop with a buffer per client | 3 `mosquitto_sub` clients stay connected at once |
| Dec 11 | MB-12 | `SUBSCRIBE` and QoS 0 `PUBLISH` on exact topics | a `mosquitto_pub` message appears in a subscriber |
| Dec 12 | MB-13 | Keepalive, `PINGREQ`, `DISCONNECT`, cleanup | a silent client is dropped, no leaks under ASan |
| Dec 13–15 | MB-14 | Topic trie, `+` and `#` wildcards, `UNSUBSCRIBE` | `okul/+/sicaklik` and `okul/#` match correctly |
| Dec 16 | MB-15 | Simulated weather and air quality stations | one command starts the stations and a dashboard |
| Dec 17–18 | MB-16 | QoS 1 with `PUBACK` and resends | unacknowledged messages are resent |

**Checkpoint:** if MB-13 isn't done by December 13, MB-16 moves into Phase 2. No ticket is dropped.

## Phase 2: durability and polish (Dec 19–29)

| Dates | Ticket | What | Check |
|---|---|---|---|
| Dec 19–20 | MB-17 | Persistent sessions | a reconnecting client gets the messages it missed |
| Dec 21–23 | MB-18 | Write-ahead log | acknowledged messages survive a restart |
| Dec 24 | MB-19 | Crash test script | the `kill -9` test passes 10 times in a row |
| Dec 25 | — | Day off and buffer | |
| Dec 26 | MB-20 | Fuzzing | an hour of fuzzing the parser finds no crashes |
| Dec 27 | MB-21 | Benchmarks against Mosquitto | throughput, p99 latency and connection numbers |
| Dec 28–29 | MB-22 | README, design notes, demo | a fresh clone runs the demo with one command |

## Stretch goals (only if ahead)

- MB-23 Retained messages
- MB-24 QoS 2 exactly-once delivery
- MB-25 Bridging two brokers
