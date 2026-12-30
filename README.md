# mqtt-broker

An MQTT 3.1.1 message broker written from scratch in C, with no MQTT library.

A broker is like a post office for small devices. A weather station *publishes* a message on a topic, such as `stations/ottawa/temperature`. The broker passes it on to every client that *subscribed* to that topic.

## Try it

You need Docker. This builds everything and starts the broker, fake weather stations and a live dashboard:

```bash
docker build -t mqtt-dev . && docker run -it --rm -v "$PWD":/broker mqtt-dev make demo
```

Press Ctrl+C to stop. To see only the temperatures, add `FILTER='stations/+/temperature'` at the end.

## What it can do

- **Many clients at once**, in one thread, with non-blocking sockets and `epoll`
- **Topics with wildcards:** `+` for one level, `#` for everything below
- **QoS 0 and QoS 1:** a QoS 1 message is sent again until the subscriber confirms it
- **Persistent sessions:** a client that comes back gets the QoS 1 messages it missed
- **Crash safety:** a message is written to a log on disk before the broker confirms it to the sender

## How it works

```mermaid
flowchart LR
    C[Clients] <-->|TCP 1883| M[main.c<br>event loop, packets]
    M --> B[buffer.c<br>cuts bytes into packets]
    M --> P[parser.c<br>checks lengths]
    M --> S[subs.c<br>who wants what]
    S --> T[tree.c<br>topics and wildcards]
    M --> Q[qos.c<br>unconfirmed messages]
    M --> W[wal.c<br>log on disk]
```

## How it is tested

Run these inside the container: `docker run -it --rm -v "$PWD":/broker mqtt-dev bash`

| Command | What it does |
|---|---|
| `make test` | 32 unit tests, with AddressSanitizer and UBSan. CI runs them on every push |
| `make crash` | kills the broker with `kill -9` while messages are being sent, restarts it, and checks that no confirmed message is lost |
| `make broken` | sends 16 kinds of broken packets with a Python script, the broker must refuse them all |
| `make fuzz` | sends random and broken packets, and stops at the first crash or broken rule |
| `make bench` | measures speed, and compares it with Mosquitto |

The bugs this found, and how they were fixed, are in [docs/bugs.md](docs/bugs.md).

## How fast it is

Compared with Mosquitto 2.0.18, both in the same Docker container on a Mac, with 100-byte messages. Each number is the median of 5 runs of `make bench`.

| | This broker | Mosquitto |
|---|---|---|
| QoS 0 messages per second | 231,300 | 326,895 |
| QoS 1 messages per second | 75,983 | 102,912 |
| QoS 0 delay, p50 / p99 | 0.163 / 0.327 ms | 0.185 / 0.419 ms |
| QoS 1 delay, p50 / p99 | 0.199 / 0.346 ms | 0.181 / 0.481 ms |
| Clients at once | 1024 (its limit) | 5000 (where the test stops) |

p50 is the typical delay, and 99% of messages are faster than p99. Delay is measured at 1000 messages per second. No messages were lost. The numbers change from run to run: our QoS 1 speed was between 55,000 and 89,000.

Two changes helped most. Packets are only printed with `./hello -v`, and that cut the broker's processor time by about 19%. Turning on `TCP_NODELAY` cut the delay: in short runs of 500 messages, the QoS 0 p99 went from about 37 ms to about 0.2 ms.

## What it can't do

- No QoS 2, no retained messages, no last will
- No passwords and no encryption, so only use it on a network you trust
- At most 1024 clients, and packets up to 4096 bytes
- A client that can't keep up is disconnected
- For a client that is away, it keeps at most 100 messages

## More

- [docs/design.md](docs/design.md): five design decisions, why I made them, and what they cost
- [docs/roadmap.md](docs/roadmap.md): the plan, ticket by ticket
- [docs/ai-workflow.md](docs/ai-workflow.md): how I used AI, and who wrote what
