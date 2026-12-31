# Roadmap

Every ticket, with the date it was planned for and the date it was finished. Each row ends with a check I can demonstrate.

| Ticket | What | Planned | Finished | Check |
|---|---|---|---|---|
| MB-8 | Docker environment, Makefile with sanitizers, repo | | Nov 25 | builds in the container |
| MB-9 | TCP server on port 1883 | | Dec 1 | accepts a client and shuts down cleanly on Ctrl+C |
| MB-10 | Packet parser, `CONNECT` and `CONNACK` | | Dec 4 | `mosquitto_sub` connects; malformed packets are rejected without a crash |
| MB-11 | Non-blocking `epoll` loop with a buffer per client | Dec 10 | Dec 12 | 3 `mosquitto_sub` clients stay connected at once |
| MB-12 | `SUBSCRIBE` and QoS 0 `PUBLISH` on exact topics | Dec 11 | Dec 17 | a `mosquitto_pub` message appears in a subscriber |
| MB-13 | Keepalive, `PINGREQ`, `DISCONNECT`, cleanup | Dec 12 | Dec 14 | a silent client is dropped, no leaks under ASan |
| MB-14 | Topic tree, `+` and `#` wildcards, `UNSUBSCRIBE` | Dec 15 | Dec 22 | `okul/+/sicaklik` and `okul/#` match correctly |
| MB-15 | Simulated weather and air quality stations | Dec 16 | Dec 22 | one command starts the stations and a dashboard |
| MB-16 | QoS 1 with `PUBACK` and resends | Dec 18 | Dec 24 | unacknowledged messages are resent |
| MB-17 | Persistent sessions | Dec 20 | Dec 25 | a reconnecting client gets the messages it missed |
| MB-18 | Write-ahead log | Dec 23 | Dec 25 | acknowledged messages survive a restart |
| MB-19 | Crash test script | Dec 24 | Dec 25 | the `kill -9` test passes 10 times in a row |
| MB-20 | Fuzzing | Dec 26 | Dec 26 | an hour of fuzzing the parser finds no crashes |
| MB-21 | Benchmarks against Mosquitto | Dec 27 | Dec 30 | throughput, p99 latency and connection numbers |
| MB-22 | README, design notes, demo | Dec 29 | in review | a fresh clone runs the demo with one command |

## Stretch goals (only if ahead)

- MB-23 Retained messages
- MB-24 QoS 2 exactly-once delivery
- MB-25 Bridging two brokers
