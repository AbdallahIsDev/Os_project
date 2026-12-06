# Common Rules — All Team Members Read This First

## Fixed decisions (do not change alone)

| Item | Decision |
|---|---|
| OS | Windows |
| Language | C++ |
| Editor/compiler | VS Code + MinGW-w64 (same version for everyone) |
| GUI | Qt Widgets (Person 5 only) |
| Shared-memory system | Windows API named objects, prefix `Local\` |
| Socket system | Winsock2, TCP, port **5000** |
| Scope | **2 users only.** No groups, no accounts, no database, no internet. |

## How the project works

Two separate chat systems in one app. The user picks one:

1. **Shared Memory (same PC):** two copies of the program run side by side.
   Copy A and copy B talk through shared memory + semaphores.
   Owners: Person 1 (memory) + Person 2 (synchronization, done).
2. **Sockets (two PCs):** server program on PC 1, client on PC 2,
   same Wi-Fi/LAN. Owners: Person 3 (server) + Person 4 (client).

Person 5 (GUI) connects to both systems last.

```
Shared memory:  Copy A <--> shared queues + semaphores <--> Copy B   (one PC)
Sockets:        Server (PC 1) <== TCP == Client (PC 2)               (two PCs)
GUI:            Qt window --calls both systems above, from worker threads
```

## Frozen contract — do not edit alone

- `common/SharedChat.h` — shared-memory layout. Owners: Person 1 + Person 2.
  No `std::string`, no pointers inside shared memory. Plain data only.
- `common/SocketProtocol.h` — **to be created together by Person 3 + Person 4**
  in your first work session (port 5000 + message format, see their files).

## Git rules

- Nobody commits directly to `main`. One branch per person:
  `feature/shared-memory`, `feature/synchronization`, `feature/socket-server`,
  `feature/socket-client`, `feature/gui`.
- Work on your branch, test your part alone, push the branch, tell the group.
- Pull `main` before you start. Person 2's branch already has
  `common/SharedChat.h` + synchronization code + tests — build on it.
- Small commits with clear messages (example: `feat(server): accept loop`).

## Work order (nobody waits idle)

1. Everyone reads their own file in `docs/` and starts the same day.
2. Test your part **alone first** with dummy/simple test code (each file says how).
3. Integration: 1+2 on one PC → 3+4 on two PCs → 5 connects GUI to both.
4. Final: screenshots, demo video, zip upload.

## Deadlines (from the course sheet)

- **Friday 18/12/2026, 11:59 pm:** zip on Moodle — source code + documentation
  with screenshots + demonstration video.
- **19–23/12/2026:** face-to-face discussion at the center, by schedule.
  Attendance is mandatory for a grade. Bring **two devices** for the socket demo.

## Viva rule

The doctor can ask anyone about any part. Know both systems in general,
and your own part in detail (likely questions are at the end of your file).
After you finish your part, write 3–5 lines at the bottom of your file:
what you finished + how you tested it.
