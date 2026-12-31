# Bugs

Real bugs found and fixed in this broker. "Before commit" means testing caught it before it was committed.
An AI assistant helped with testing and found some of these; see `ai-workflow.md`.

## Fixed

| # | Bug | How it was found | Fix | Commit | Test |
|---|---|---|---|---|---|
| 1 | A fake client ID length of 65535 in CONNECT made the parser read past the packet | malformed packet + AddressSanitizer | check the length against the bytes received | `1956ec9` | 6 |
| 2 | A read error on one client stopped the whole broker | code review | close only that client | `6a55efe` | - |
| 3 | The test program always exited with 0, so CI could never fail | setting up CI | count failures and exit with 1 | `00bfbd6` | - |
| 4 | A fake topic length in SUBSCRIBE read into other clients' buffers, and AddressSanitizer did not report it | malformed packet | check the length before reading the topic | before commit | - |
| 5 | A SUBSCRIBE that was too short used old bytes left by the previous client | malformed packet | check the packet is long enough first | before commit | - |
| 6 | A message sent just before the client hung up was lost | `mosquitto_pub` | handle the buffer before closing the client | `f8f1578` | - |
| 7 | A SUBSCRIBE with several topics saved only the first, and the SUBACK had one answer instead of one per topic | `mosquitto_sub` with two `-t` | loop over every topic, answer each one | `c0cb007` | - |
| 8 | A SUBSCRIBE with no topics was accepted | malformed packet | count the topics, drop the client if there are none | before commit | - |
| 9 | Silent clients were only dropped when another client was talking | test with no other clients | run the check once per loop, not once per message | before commit | - |
| 10 | A message on `x/test` was delivered to subscribers of `test`, because "no such node" (0) is also the root | test with topics nobody wants | stop as soon as a level is missing | before commit | - |
| 11 | A failed subscription left empty nodes in the topic tree forever | counting nodes after failures | remove empty nodes when a subscription fails | `fa7434b` | - |
| 12 | Filters that break the rules (`okul/sin+f`, or no characters) were accepted | reading the MQTT rules | `valid_filter` | `fa7434b`, `6461859` | 16 |
| 13 | A PUBLISH to a topic with `+` or `#` was accepted, which the rules forbid | reading the MQTT rules | refuse wildcards in a PUBLISH topic | `ba1a85b` | - |
| 14 | A client that subscribed twice to the same topic got every message twice | subscribing twice | keep one subscription per client and topic | `018556b` | 20 |
| 15 | The QoS of a PUBLISH was not read, so a QoS 1 packet ID was treated as part of the message | QoS 1 packet | read the QoS and skip the packet ID | `f1a3050` | - |
| 16 | When a client left, its unconfirmed messages stayed on the waiting list, and could have been sent to the next client in its slot | counting the list after a client left | remove all of a client's messages when it leaves | `5d906d5` | 22 |
| 17 | Sending to a client that had just vanished killed the whole broker (`SIGPIPE`) | a client that hangs up during a burst of messages | ignore `SIGPIPE` | `f2add24` | - |
| 18 | A client that sent several big messages quickly was dropped: the buffer was full of good packets, and we took them for one packet that is too big | 600 messages of 3000 bytes in one burst | when the buffer is full, handle the packets in it first | `5189d68` | - |
| 19 | Clients that speak another MQTT version were accepted | reading the MQTT rules | check the level in CONNECT, answer "wrong version" | `2cf08c7` | - |
| 20 | A client could send messages without ever sending a CONNECT | the fuzzer, after 22 packets | the first packet must be a CONNECT | `53dd629` | fuzzer |
| 21 | One client that never sent a PUBACK filled the whole waiting list, and a confirmed message for someone else was lost | a client that never confirms | at most 500 waiting messages per online client | `6854399` | 32 |
| 22 | The result of `write` was ignored: a slow client got half packets, and only 1,353 of 4,000 messages arrived whole | a client that stops reading | disconnect a client when a packet does not fit; its saved QoS 1 messages are sent again when it returns | `c223304` | - |
| 23 | Changing the computer's clock broke the timing: one hour forward dropped healthy clients, one hour back kept silent ones | answering a design question, then a test with a fake clock | use `CLOCK_MONOTONIC`, a clock that only counts forward | Dec 31 | - |

## Known, not fixed yet

| Bug | Planned for |
|---|---|
| Three clients that never send a PUBACK can still fill the waiting list together (500 each, 1024 places) | - |

After these fixes, the fuzzer ran for one hour (seed 1798230695): 70,102,420 packets, 19,266,614 refused, no bugs found.

## What I learned

### Bug 4: the over-read that AddressSanitizer missed

A client can say its topic is 65535 characters long when it is really 4. My code believed it and read past the packet.
AddressSanitizer did not report it, because all the client buffers sit side by side in one array. The extra bytes belonged to other clients, but they were still inside memory the program owns.
I learned that tools do not replace checks: every length from the network has to be compared with the bytes that really arrived.

### Bug 6: the lost message

`mosquitto_pub` connects, sends its message and hangs up almost at once. The broker saw the hang-up and closed the client before looking at the bytes it had already read, so the message was lost.
The fix was one line: handle what is in the buffer, then close.
I learned that "the client left" does not mean "there is nothing left to do", and that testing with a real client finds problems my own test packets did not.

### Bug 10: the message that went to the wrong people

In the topic tree, 0 means "no such node", but 0 is also the root. When a message came for `x/test` and there was no node `x`, the search went on from the root, found `test`, and delivered the message to the wrong subscribers.
The fix was to stop as soon as one level is missing.
I learned to be careful when one value has two meanings, and to test what should not happen as well as what should.
