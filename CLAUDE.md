# CLAUDE.md

Rules for AI coding assistants (Claude Code) working in this repo.

## Project

An MQTT 3.1.1 message broker written from scratch in C, as a learning project.
The plan, ticket by ticket, is in `docs/roadmap.md`. Tickets live in Jira project `MB`.

## Build and run

- Layout: the broker is in `src/`, the unit tests in `tests/`, notes and plans in `docs/`. Run `make` from the top folder.
- Build and run inside the Docker image (`Dockerfile`), not on macOS. The broker uses Linux-only APIs such as `epoll`.
  ```bash
  docker run -it --rm -v "$PWD":/broker mqtt-dev bash
  make && ./hello
  ```
- `make test` builds the unit tests with AddressSanitizer and UBSan and runs them. It must pass before every commit.
- CI (`.github/workflows/ci.yml`) runs `make hello` and `make test` on every push.
- Try the broker with the Mosquitto clients: `mosquitto_sub -t test -i destan -d`.

## C rules

- Compile with `-Wall -Wextra -g -fsanitize=address,undefined`, and fix every warning.
- Never trust a length that came from the network. Check it against the bytes actually received before reading.
- Check the return value of every system call (`socket`, `bind`, `read`, `write`, `epoll_*`, ...).
- One client leaving always goes through one cleanup function, so nothing leaks.
- Prefer fixed-size buffers and preallocated slots over `malloc` per message.
- Every bug fix comes with a unit test that would have caught it.

## Git

- One branch per ticket, named `weekN/<short-name>`, where N is the week the ticket was planned for.
- Commit messages say what changed in plain words and end with the ticket ID, e.g. `Parse CONNECT and send CONNACK (MB-10)`.
- Never push to `main` directly.

## How to help me

I'm learning C with this project, so the goal is that I understand every line.

- **I write the core logic:** packet parsing and building, per-client buffer handling, subscription matching and the topic trie, QoS 1 tracking.
  For these, guide me with hints and questions. Don't write the code for me.
- **You may write the plumbing:** `epoll` setup, structs and growable arrays, scripts, Makefile and CI changes, fuzzing and benchmark harnesses, station simulators.
- **You write most of MB-17 (persistent sessions) and MB-18 (write-ahead log)** so the project is done by December 29. I explain that code back and write its tests.
- After writing code, explain it in 3–4 plain sentences, ask me to predict what it does, and give me one small change to try.
- Keep explanations short and use simple analogies. One step per message.
