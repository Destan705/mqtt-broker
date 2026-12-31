# Design notes

Five decisions behind this broker, why I made them, and what they cost.

## 1. One thread with `epoll`

**Decision:** one thread serves every client. `epoll` tells it which sockets have something to read.

**Why:** with one thread per client, most threads would only sit and wait, and each one needs its own memory. If the single thread waited for one client instead, everybody else would be stuck. With `epoll` it only works on clients that are ready.

**Cost:** the broker uses one processor core, and anything slow, such as writing to the disk, holds up every client.

## 2. The disk first, then "got it"

**Decision:** before the broker answers a QoS 1 message with a `PUBACK`, it writes the message to a log and calls `fsync`. It does this for subscribers that asked to be remembered.

**Why:** after the `PUBACK`, the publisher deletes its copy. If the broker confirmed first and then crashed, the message would be gone for good.

**Cost:** waiting for the disk makes these messages slower. If the broker crashes after the disk write but before the `PUBACK`, the publisher sends the message again, so a subscriber can get it twice. QoS 1 allows that: it means "at least once".

## 3. Never wait for a slow client

**Decision:** sockets are non-blocking. If a packet doesn't fit completely in a client's send buffer, the broker disconnects that client.

**Why:** there is only one thread, so waiting for one slow client would block all the others. Sending half a packet and then the next one would leave the client with nonsense.

**Cost:** a client that falls too far behind loses its connection. If it asked to be remembered, it gets its waiting QoS 1 messages when it comes back, within the limit of 100 for a client that is away. A next step would be to keep the rest of the packet and send it when there is space.

## 4. The broker's own packet IDs

**Decision:** the broker doesn't pass on the publisher's packet ID. It counts a new one for each subscriber.

**Why:** two publishers can both pick ID 7. If one subscriber got both messages and answered "`PUBACK` 7", the broker couldn't tell which one had arrived, and might delete the wrong one from its waiting list.

**Cost:** the broker has to build a separate packet for each subscriber.

## 5. A tree of topics

**Decision:** topics are stored as a tree, with one node per level: `okul`, then `sinif1`, then `sicaklik`.

**Why:** the broker follows the topic level by level instead of comparing it with every subscription. Wildcards fit in naturally: at each level it also checks for a `+` node and a `#` node.

**Cost:** after finding the matching nodes, the broker still goes through all 4096 subscription slots to see who is waiting in them. That only compares numbers, not text, but it is the same work for every message. A next step would be for each node to keep a list of its own subscribers.
