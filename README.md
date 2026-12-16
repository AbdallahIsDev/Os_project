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

**Sockets (two PCs):** The server listens on TCP port 5000 and spawns a
thread per client. Messages are single lines ending with `\n`
(for example, `Ali: hello`). Because TCP is a byte stream, both sides buffer
bytes and only deliver complete lines; sends loop until every byte is out.

## Requirements

- Windows 10/11
- C++17 compiler (MinGW-w64 used for development)
- CMake 3.20+ and Ninja (or Visual Studio generator)
- Qt 6 with Widgets for the GUI (Qt 6.12.1 MinGW was used during development;
  the Qt kit's MinGW must match the system compiler)
- For the network demo: two PCs on the same Wi-Fi/LAN, server allowed through
  Windows Firewall on private networks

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

**Sockets:** start the server on PC 1, start the app on PC 2, choose Network
mode, enter PC 1's IP address and port `5000`, then chat.

## Tests

```bash
ctest --test-dir build
```

- `sync_unit` — send/receive in both directions, empty-queue timeout, and
  blocking behavior when a queue is full (21 checks).
- `tests/run_sync_test.ps1` — two real processes (A and B) exchange 20
  messages each way through shared memory.
- `tests/run_socket_test.ps1` — real server plus two clients on port 5000.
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
