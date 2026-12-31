# Week 2 design decisions

Questions to answer before and while building the event loop, publish and subscribe, and client cleanup
(MB-11, MB-12, MB-13). Each answer is a sentence or two.

I worked through these step by step while building, from December 9 to 14. The AI wrote the answers up here on December 31, from that work and from the code.

**Goal:** many Mosquitto clients connect at once, and a QoS 0 message published to an exact topic reaches every subscriber to it.

**Save for later:** wildcards, `UNSUBSCRIBE`, QoS 1, persistent sessions, saving to disk.

## 1. Non-blocking sockets and epoll

**Explain it.** In Week 1, `accept` and `read` wait until something happens. What goes wrong if two clients connect and the first one sends nothing?

> **Answer:** The broker gets stuck in `read`, waiting for the first client. It can't accept or answer the second one until the first one sends something.

**Decide.** How will you make a socket non-blocking? Which call and flag, and which sockets need it: the listening socket, client sockets, or both?

> **Answer:** With `fcntl`: read the socket's flags, then set them again with `O_NONBLOCK` added. Both kinds of socket need it, because the broker calls `accept` and `read` in a loop until nothing is left, and the last call must not wait.

**Map it.** List the `epoll` calls in order, from creating the epoll instance to handling a ready client. What does the loop do when the listening socket is ready, and when a client socket is ready?

> **Answer:** `epoll_create1`, then `epoll_ctl` to add the listening socket, then `epoll_wait` in a loop. If the listening socket is ready, accept every waiting client and add each one with `epoll_ctl`. If a client is ready, read its bytes into its buffer and handle every complete packet.

**Learning check.** A non-blocking `read` returns `-1` and `errno` is `EAGAIN`. Is that an error? What should the code do next?

> **Answer:** It isn't a real error. It means there is nothing more to read for now, so the code stops reading, handles the packets it has, and goes back to `epoll_wait`.

## 2. Per-client buffers and writes

**Decide.** What struct will hold one client? List its fields and C types: the socket, the read buffer, how many bytes it holds, and anything from `CONNECT` to keep.

> **Answer:** `struct client`: `int in_use`, `int fd`, `unsigned char buf[BUF_SIZE]`, `int len` for how many bytes are in the buffer, and `int keepalive` from `CONNECT`. `time_t last_seen` says when the client last sent something. Later I added more, such as the client ID.

**Decide.** The parser used the first 12 bytes of a 20-byte buffer for one packet. How will you keep the other 8 bytes for the next parse? Why `memmove` and not `memcpy`?

> **Answer:** Move the other 8 bytes to the front with `memmove(c->buf, c->buf + total, leftover)` and set `c->len = leftover`. The old and new places can overlap, and only `memmove` is safe for that.

**Learning check.** `write` was asked to send 100 bytes and returned 40. What happened, and what must the code do with the other 60?

> **Answer:** The client's send buffer in the kernel was full, so only 40 bytes fit. The code must either keep the other 60 and send them later, or disconnect the client, because half a packet makes everything after it unreadable. In Week 2 the broker didn't check this. Later I made it disconnect the client.

**Decide.** `epoll` gives back an event with a `data` field. Will you store the socket number or a pointer to the client struct there, and why?

> **Answer:** A pointer to the client struct (`data.ptr`), so the loop has the client right away and doesn't have to search for it by socket number. `NULL` means the listening socket.

## 3. Publish and subscribe

**Describe.** Using sections 3.3 and 3.8 of the MQTT 3.1.1 specification, what fields are in a `PUBLISH` packet and in a `SUBSCRIBE` packet? Which one has a packet ID at QoS 0?

> **Answer:** `PUBLISH`: the header with its flags, the topic length and topic, a packet ID only for QoS 1 and 2, and then the message. `SUBSCRIBE`: the header, a packet ID, and then a topic length, topic and QoS for each topic. At QoS 0, `PUBLISH` has no packet ID, but `SUBSCRIBE` always has one.

**Decide.** How will you store subscriptions for exact topics this week? What maps a topic to its subscribers, and how does it grow?

> **Answer:** In a fixed array called `subs`. Each slot holds a client and a topic, and for each message the broker compares the topic with every taken slot. It doesn't grow: when it is full, a new subscription is refused. Later I added a topic tree.

**Set the boundary.** A message arrives for a topic with three subscribers. One is the publisher itself, and one has a full write buffer. What does the broker do for each?

> **Answer:** All three get the message in the normal way, including the publisher, because it subscribed too. In Week 2 the broker didn't notice a full send buffer, so that client could miss the message. Now it is disconnected, so it can't hold up the others.

**Learning check.** Write the bytes of a `SUBACK` for packet ID 10 and one topic granted QoS 0, and explain each byte.

> **Answer:** `90 03 00 0A 00`. `90` is the type (SUBACK), `03` means 3 bytes follow, `00 0A` is packet ID 10, copied from the `SUBSCRIBE`, and `00` means QoS 0 was granted.

## 4. Keepalive and cleanup

**Decide.** A client set keepalive to 60 seconds. When will you drop it if it goes silent? Which clock will you use, and why not wall-clock time?

> **Answer:** After more than 1.5 times its keepalive, so 90 seconds. In Week 2 the code used `time(NULL)`, which is wall-clock time. That was a mistake: if the computer's clock is changed, clients are dropped too early or too late. Now it uses `clock_gettime(CLOCK_MONOTONIC)`, which only counts forward.

**Map it.** List every way a client can leave: `DISCONNECT`, `read` returning 0, an error, a malformed packet, a keepalive timeout. What does the cleanup function free or remove, and in what order?

> **Answer:** All of them end in `close_client`. In Week 2 it removed the client's subscriptions, took the socket off the `epoll` list, closed it, and marked the slot as free. Nothing is freed with `free`, because all clients live in one fixed array. Later I changed this for clients that asked to be remembered: they keep their slot and subscriptions.

**Learning check.** If a client is freed but its subscriptions still point to it, what happens on the next `PUBLISH` to that topic? How will the sanitizer show it?

> **Answer:** The slot can be given to a new client, which would then receive the old client's messages. The sanitizer would not show it, because the slot is still valid memory in a fixed array. That is why `close_client` calls `remove_subscriptions`. If each client were allocated with `malloc` and freed, AddressSanitizer would report a heap-use-after-free.

## 5. Teach-back

**Explain it.** What happens from `mosquitto_pub -t okul/sinif1/sicaklik -m 23.5` to the message appearing in a subscriber's terminal? Name the function that handles each step.

> **Answer:** `mosquitto_pub` connects and sends a `PUBLISH`. `epoll_wait` wakes up, `read_client` reads the bytes, `process_buffer` checks that the whole packet is there (with `parse_length`), and `handle_packet` reads the topic and message. In Week 2, `handle_packet` then compared the topic with every subscription and passed the packet on. Now `match_nodes` finds the subscribers in the topic tree, `send_message` builds a packet for each one, and `send_packet` sends it. `mosquitto_sub` prints `23.5`.

**Still unclear:**

> **Answer:** Nothing is unclear right now.
