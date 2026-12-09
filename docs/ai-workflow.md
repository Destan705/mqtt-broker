# How I use AI on this project

I build this broker with Claude Code as a pair programmer. This page explains the setup, so anyone reading the code knows what I wrote and how.

## The rules file

[`CLAUDE.md`](../CLAUDE.md) is loaded by Claude Code in every session. It holds the build commands, the C safety rules, the Git conventions, and which parts of the code the AI may write.

## Who writes what

- **I write the core logic:** packet parsing, per-client buffers, subscription matching, QoS 1 tracking, the write-ahead log.
  The AI only gives hints and asks questions for these parts.
- **The AI may write plumbing:** event loop setup, CI, scripts, simulators and test harnesses.
  I then predict what the code does, change one thing and run it, and explain it back before it's committed.

## The loop for each ticket

1. **Plan:** the ticket comes from Jira (project `MB`) and has a dated slot in [`roadmap.md`](roadmap.md).
2. **Design:** I answer that week's design questions, like [`week2-decisions.md`](week2-decisions.md), before writing code.
3. **Build:** I code on a `weekN/<name>` branch, with the AI following `CLAUDE.md`.
4. **Check:** `make test` runs under AddressSanitizer locally and in CI, and I test with the real Mosquitto clients.
5. **Close:** the commit message names the ticket, and the ticket moves to Done.

## Bugs found along the way

- A buffer over-read in the CONNECT parser: a fake client ID length of 65535 made it read past the packet. AddressSanitizer caught it, and I added a length check and a unit test.
- While setting up CI, the AI noticed the unit test program always exited with 0, so CI could never fail. It now exits with 1 when any test fails.
