# Synchronization Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build Person 2's named-semaphore producer-consumer synchronization for the shared-memory chat, proven by a two-process console test.

**Architecture:** `Synchronization` owns six named Windows semaphores (empty/full/mutex per direction) and all queue-index updates on a `SharedChatState` supplied by Person 1. `common/SharedChat.h` is the frozen plain-data layout both owners build against. A console test exe (role A or B) allocates its own mapping by Person 1's rules so this module proves itself before Qt integration.

**Tech Stack:** C++ (MSVC/MinGW-compatible, no POSIX APIs), Windows API (`CreateSemaphoreA`, `WaitForSingleObject`, `ReleaseSemaphore`, `CreateFileMappingA` in test only), CMake/Ninja.

**Spec:** `docs/superpowers/specs/2026-12-06-synchronization-design.md`

## Global Constraints

- Windows + C/C++, VS Code + MinGW, Qt later, TCP for the socket system.
- Synchronization uses Windows API named semaphores, not POSIX semaphores.
- Only plain fixed-size data may live in shared memory: no `std::string`, no `QString`, no pointers.
- Queue capacity is 10 per direction; two queues: A→B and B→A.
- Semaphore names/initial/max values exactly as the spec table (`Local\OSChat_A2B_Empty` 10/10, `Local\OSChat_A2B_Full` 0/10, `Local\OSChat_A2B_Mutex` 1/1, and B2A mirrors).
- Never wait on empty/full while holding mutex. No busy-waiting for messages.
- Branch: `feature/synchronization`. Compiler on this machine: `C:\msys64\mingw64\bin\g++.exe` (not on PATH; prepend it or pass it to CMake).

## Review Focus

- 11th send to a full queue: blocks until a receive frees a slot; nothing overwritten or lost (Task 3 test with capacity forced small via the same code path, or 11 sends against a consumer that starts late and then drains all 11 in order).
- Receive on an empty queue with timeout: returns false after the timeout, output message untouched, no garbage (Task 3).
- Both processes start at the same instant: exactly one creator zeroes the state; the other waits for `magic` and never re-zeroes (Task 4 concurrent launch).
- Stale state from a crashed earlier run in the same session: semaphore counts may be non-initial; a fresh test run after a crash is not trusted — documented in `docs/synchronization.md`, test always exits cleanly and closes handles (Task 4).
- Null state pointer or send/receive before successful `init()`: returns false, no crash (Task 3).

---

### Task 1: Frozen contract header + Person 1 rules doc

**Files:**
- Create: `common/SharedChat.h`
- Create: `docs/synchronization.md` (viva notes skeleton: race condition, critical section, empty/full/mutex roles, deadlock rule, startup handshake)

**Interfaces:**
- Produces: `QUEUE_CAPACITY=10`, `ChatMessage{int seq; char sender[32]; char text[256];}`, `MessageQueue`, `SharedChatState` exactly as in the spec layout block; magic `0x4F534348`, version `1`.

- [ ] **Step 1: Write `common/SharedChat.h`** with the spec layout verbatim, `#pragma once`, plain data only.
- [ ] **Step 2: Write `docs/synchronization.md`** viva skeleton from the spec's viva points.
- [ ] **Step 3: Compile-check header alone** — `g++ -std=c++17 -fsyntax-only -I common -x c++ common/SharedChat.h` → no errors.
- [ ] **Step 4: Commit** — `feat(sync): frozen SharedChat layout + queue rules for Person 1`

### Task 2: Semaphore wrapper (`init`/`cleanup`)

**Files:**
- Create: `src/synchronization/Synchronization.h`
- Create: `src/synchronization/Synchronization.cpp`
- Test: `tests/sync_unit.cpp` (single-process: `init()` twice is harmless, `init()` then `cleanup()` then `cleanup()` again is harmless)

**Interfaces:**
- Consumes: `SharedChat.h` (Task 1), spec semaphore table.
- Produces: `enum class Endpoint { A, B };` and class `Synchronization` with `bool init(SharedChatState* state)`, `void cleanup()`. Holds the six `HANDLE`s privately.

- [ ] **Step 1: Write failing test** `tests/sync_unit.cpp`: construct, `init(nullptr)` returns false (no state), `init(&state)` returns true twice in a row, double `cleanup()` safe. Print `PASS`/`FAIL`.
- [ ] **Step 2: Run it, expect FAIL** (class does not exist yet).
- [ ] **Step 3: Implement** `init` opening/creating the six named semaphores with exact initial/max from the spec; store state pointer only on success; `cleanup` closes any non-null handle once and nulls it.
- [ ] **Step 4: Run test, expect PASS.**
- [ ] **Step 5: Commit** — `feat(sync): named semaphore init/cleanup`

### Task 3: Producer-consumer `send` / `receive` / `receiveTimeout`

**Files:**
- Modify: `src/synchronization/Synchronization.h`, `Synchronization.cpp`
- Test: extend `tests/sync_unit.cpp` (same process fills its own queue via A→B and reads it back as B would — valid because queue logic is direction-parameterised; plus empty-timeout and pre-init/null cases from Review Focus)

**Interfaces:**
- Consumes: Task 2 class.
- Produces: `bool send(const ChatMessage& msg, Endpoint from)`, `bool receive(ChatMessage& out, Endpoint to)`, `bool receiveTimeout(ChatMessage& out, Endpoint to, unsigned long ms)`. `send(A)` → aToB queue; `receive(B)` reads aToB; mirrors for B.

- [ ] **Step 1: Write failing tests**: (a) send 3 messages A→B, receive 3 as B, assert seq/sender/text order and queue `count` back to 0; (b) `receiveTimeout(...,150)` on empty queue returns false and leaves a sentinel `ChatMessage` unchanged; (c) send/receive before `init()` and with null state return false; (d) fill A→B with 10, verify an 11th `send` with a helper thread blocks until one `receive` frees a slot, then completes, and all 11 arrive in order.
- [ ] **Step 2: Run, expect FAIL.**
- [ ] **Step 3: Implement** exactly the spec order: send = wait(empty) → wait(mutex) → copy + tail/count update → release(mutex) → signal(full); receive mirrors with full/empty swapped. Check every wait result (`WAIT_OBJECT_0`/`WAIT_TIMEOUT`/`WAIT_FAILED`); on failure after `empty` was taken by a timed-out variant there is none (timeout only on receive's `full` wait, before any state change). Blocking `receive` uses `INFINITE`.
- [ ] **Step 4: Run, expect PASS** (all four cases).
- [ ] **Step 5: Commit** — `feat(sync): producer-consumer send/receive with empty/full/mutex`

### Task 4: Two-process console test (real IPC proof)

**Files:**
- Create: `tests/sync_test.cpp`
- Create: `tests/run_sync_test.ps1`

**Interfaces:**
- Consumes: Tasks 1–3. Test exe usage: `sync_test <A|B> <logfile> [count]`; allocates mapping `Local\OSChat_SharedMemory` by Person 1's rules (creator zeroes + magic last, other waits for magic), then loops: send one (seq i, text `hello from <role> i`), receive one, append result line to its log. Exits 0 only if every received message matches expected sender/seq/order.
- `run_sync_test.ps1`: builds, launches A and B concurrently, waits, asserts both exit 0 and logs show 20/20 in-order messages each direction, prints `SYNC TEST PASS`.

- [ ] **Step 1: Write `tests/sync_test.cpp`** per interface above.
- [ ] **Step 2: Write `tests/run_sync_test.ps1`** per interface above.
- [ ] **Step 3: Run script, expect `SYNC TEST PASS`,** both logs 20 lines in order, no duplicates. Run it twice back-to-back (clean handle close leaves no stale named objects).
- [ ] **Step 4: Commit** — `test(sync): two-process A/B proof over named semaphores`

### Task 5: Build glue + viva doc finish

**Files:**
- Create: `CMakeLists.txt` (static lib `synchronization` from `src/synchronization/Synchronization.cpp`, include dirs `common` + `src/synchronization`; exes `sync_unit`, `sync_test`; link `ws2_32` NOT needed here — no sockets in this module; no Qt yet)
- Modify: `docs/synchronization.md` (final viva answers tied to real function names)

- [ ] **Step 1: CMake configure+build** with MinGW (`-DCMAKE_CXX_COMPILER=C:/msys64/mingw64/bin/g++.exe -G Ninja`) → clean build.
- [ ] **Step 2: Run both tests via CMake-built exes** → PASS.
- [ ] **Step 3: Finish `docs/synchronization.md`** so Person 2 can answer every viva bullet in the spec.
- [ ] **Step 4: Commit** — `build(sync): CMake glue + viva notes`
