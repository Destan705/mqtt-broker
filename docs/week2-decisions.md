# Week 2 design decisions

Questions to answer before and while building the event loop, publish and subscribe, and client cleanup
(MB-11, MB-12, MB-13). Each answer is a sentence or two.

**Goal:** many Mosquitto clients connect at once, and a QoS 0 message published to an exact topic reaches every subscriber to it.

**Save for later:** wildcards, `UNSUBSCRIBE`, QoS 1, persistent sessions, saving to disk.

## 1. Non-blocking sockets and epoll

**Explain it.** In Week 1, `accept` and `read` wait until something happens. What goes wrong if two clients connect and the first one sends nothing?

> **Answer:**

**Decide.** How will you make a socket non-blocking? Which call and flag, and which sockets need it: the listening socket, client sockets, or both?

> **Answer:**

**Map it.** List the `epoll` calls in order, from creating the epoll instance to handling a ready client. What does the loop do when the listening socket is ready, and when a client socket is ready?

> **Answer:**

**Learning check.** A non-blocking `read` returns `-1` and `errno` is `EAGAIN`. Is that an error? What should the code do next?

> **Answer:**

## 2. Per-client buffers and writes

**Decide.** What struct will hold one client? List its fields and C types: the socket, the read buffer, how many bytes it holds, and anything from `CONNECT` to keep.

> **Answer:**

**Decide.** The parser used the first 12 bytes of a 20-byte buffer for one packet. How will you keep the other 8 bytes for the next parse? Why `memmove` and not `memcpy`?

> **Answer:**

**Learning check.** `write` was asked to send 100 bytes and returned 40. What happened, and what must the code do with the other 60?

> **Answer:**

**Decide.** `epoll` gives back an event with a `data` field. Will you store the socket number or a pointer to the client struct there, and why?

> **Answer:**

## 3. Publish and subscribe

**Describe.** Using sections 3.3 and 3.8 of the MQTT 3.1.1 specification, what fields are in a `PUBLISH` packet and in a `SUBSCRIBE` packet? Which one has a packet ID at QoS 0?

> **Answer:**

**Decide.** How will you store subscriptions for exact topics this week? What maps a topic to its subscribers, and how does it grow?

> **Answer:**

**Set the boundary.** A message arrives for a topic with three subscribers. One is the publisher itself, and one has a full write buffer. What does the broker do for each?

> **Answer:**

**Learning check.** Write the bytes of a `SUBACK` for packet ID 10 and one topic granted QoS 0, and explain each byte.

> **Answer:**

## 4. Keepalive and cleanup

**Decide.** A client set keepalive to 60 seconds. When will you drop it if it goes silent? Which clock will you use, and why not wall-clock time?

> **Answer:**

**Map it.** List every way a client can leave: `DISCONNECT`, `read` returning 0, an error, a malformed packet, a keepalive timeout. What does the cleanup function free or remove, and in what order?

> **Answer:**

**Learning check.** If a client is freed but its subscriptions still point to it, what happens on the next `PUBLISH` to that topic? How will the sanitizer show it?

> **Answer:**

## 5. Teach-back

**Explain it.** What happens from `mosquitto_pub -t okul/sinif1/sicaklik -m 23.5` to the message appearing in a subscriber's terminal? Name the function that handles each step.

> **Answer:**

**Still unclear:**

> **Answer:**
