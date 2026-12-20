# OS Chat — Operating Systems Project

A two-user chat application written in C++ for Windows. It demonstrates two
classic inter-process communication mechanisms side by side:

1. **Shared Memory + Semaphores** — two program copies on the same PC
   exchange messages through named shared memory guarded by semaphores.
2. **Sockets + Multithreading** — a TCP server on one PC and a client on
   another PC exchange messages over the local network.

The user picks one system in the Qt GUI. No accounts, no database, no groups:
exactly two users, fixed queues, simple line messages.

## Project layout

| Path | Owner | What it does |
|---|---|---|
| `common/SharedChat.h` | Person 1 + 2 | Frozen shared-memory layout (queues A→B and B→A, capacity 10) |
| `src/shared_memory/` | Person 1 | Creates/opens the named mapping, creator sets magic last |
| `src/synchronization/` | Person 2 | Named semaphores (empty/full/mutex per queue), producer-consumer send/receive |
| `src/socket_server/` | Person 3 | TCP server on port 5000, one thread per client, forwards complete lines |
| `src/socket_client/` | Person 4 | TCP client: connect, send lines, receive lines with buffering |
| `src/chatgui/` | Person 5 | Qt Widgets interface; mode picker, message list, send box |
| `tests/` | all | Unit and end-to-end tests for each subsystem |
| `docs/` | all | Per-person task files and common rules |

## How the two systems work

**Shared memory (same PC):** Copy A and copy B map the same named memory
(`Local\OSChat_SharedMemory`). Each direction is a bounded queue of 10
messages. Three named semaphores per queue bound the buffer and protect the
critical section, so no message is lost, duplicated, or overwritten, and no
busy-waiting is involved.

**Sockets (two PCs):** On the PC that will host the chat, choose **Network**,
pick **Host (this PC runs the server)** and press Open Chat. The app starts
`socket_server.exe` (which listens on `0.0.0.0:5000`, all interfaces), joins
it over `127.0.0.1`, and shows this PC's real LAN address in the header, e.g.
`Network | Host | 192.168.1.4:5000 | waiting for the other PC to join`.
If the button says **Allow in Firewall**, click it once (Windows asks for
administrator permission) so other PCs are not blocked by Windows Firewall.

On the other PC choose **Network**, pick **Client (join the Host PC)**, type
the IP shown on the Host PC and press Open Chat. The Host header changes to
`1 other user connected` as soon as the client joins.

Only the Host starts a server; a Client never starts one. Both PCs must be on
the same Wi-Fi/LAN (same subnet, e.g. `192.168.1.x`). To test both roles on
one PC, use Host in one window and Client with `127.0.0.1` in the other.

The server spawns a thread per client. Messages are single lines ending with
`\n` (for example, `Ali: hello`). Because TCP is a byte stream, both sides
buffer bytes and only deliver complete lines; sends loop until every byte is
out.

**Troubleshooting the two-PC demo**

| Symptom | Cause | Fix |
|---|---|---|
| Client says "connection refused" | Host chat is not open / wrong port | Open the Host chat first; port must match (5000) |
| Client says "timed out" | Wrong IP, different network, or Host firewall | Use the IP shown on the Host screen; click Allow in Firewall on the Host; both PCs on the same Wi-Fi |
| Both sides say "waiting for the other PC" | Both PCs were started as Host (or the Client typed its own IP) | One PC must be Host, the other Client with the Host's IP |
| Works on one PC, not across two | Guest Wi-Fi / hotspot with client isolation | Use a home router or phone hotspot without AP isolation |

## Requirements

- Windows 10/11
- C++17 compiler (MinGW-w64 used for development)
- CMake 3.20+ and Ninja (or Visual Studio generator)
- Qt 6 with Widgets for the GUI (Qt 6.12.1 MinGW was used during development;
  the Qt kit's MinGW must match the system compiler)
- For the network demo: two PCs on the same Wi-Fi/LAN; the Host PC must allow
  incoming TCP port 5000 through Windows Firewall (the Host screen shows a
  firewall button that adds the rule for you)

## Build

```bash
cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=C:/msys64/mingw64/bin/g++.exe
cmake --build build
```

This builds the synchronization library and tests, the shared-memory module,
the socket server and client test, and (where Qt is available) the GUI.
Executables are linked statically with MinGW so they run on lab PCs without
DLL hunting.

## Run

**Shared memory:** start two copies of the chat app (or the sync test) on the
same PC, choose Shared Memory mode in both, pick role A in one and role B in
the other, then chat.

**Sockets:** see "How the two systems work" above — Host on PC 1, Client on
PC 2 with the IP shown on PC 1.

## Tests

```bash
ctest --test-dir build
```

- `sync_unit` — send/receive in both directions, empty-queue timeout, and
  blocking behavior when a queue is full (21 checks).
- `socket_timeout` — bad address/port rejected, closed port reported as
  refused, unreachable address gives up inside the requested timeout.
- `tests/run_sync_test.ps1` — two real processes (A and B) exchange 20
  messages each way through shared memory.
- `tests/run_socket_test.ps1` — real server plus two clients on port 5000.
- `tests/run_lan_test.ps1` — real server; client A joins via `127.0.0.1`,
  client B joins via this PC's LAN address (the cross-PC path) and both
  directions must deliver.
- `shared_memory_test` — startup smoke test for the named mapping.

## Team

| Role | Responsibility |
|---|---|
| Person 1 | Shared Memory |
| Person 2 | Synchronization (semaphores) |
| Person 3 | Socket Server |
| Person 4 | Socket Client |
| Person 5 | GUI (Qt) |

Per-person details, rules, and viva preparation notes are in `docs/`
(start with `docs/00-common-rules.md`).
