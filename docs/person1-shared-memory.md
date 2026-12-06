# Person 1 — Shared Memory

Branch: `feature/shared-memory`
Files you create: `src/shared_memory/SharedMemory.h`, `src/shared_memory/SharedMemory.cpp`
Frozen file you must use as-is: `common/SharedChat.h` (already in the repo, from Person 2)

## Your job in one line

Create the named shared memory that both program copies open, so Person 2's
semaphores can guard the two message queues inside it.

## Steps (in this order)

1. Read `common/SharedChat.h` and `docs/person2-synchronization.md`. The layout
   (`SharedChatState`, two queues A→B / B→A, capacity 10) is frozen.
2. Write class `SharedMemory` with this interface:
   ```cpp
   class SharedMemory {
   public:
       bool init();                 // create or open the mapping (+ startup handshake)
       SharedChatState* state();    // give this pointer to Synchronization::init()
       void cleanup();              // UnmapViewOfFile + CloseHandle, safe twice
   };
   ```
3. Inside `init()`:
   - `CreateFileMappingA(..., "Local\\OSChat_SharedMemory", sizeof(SharedChatState))`.
     Right after the call, `GetLastError() == ERROR_ALREADY_EXISTS` tells you
     this is **not** the creator.
   - `MapViewOfFile(FILE_MAP_ALL_ACCESS, ...)`.
   - **Creator only:** `ZeroMemory` the state, set `version = SHARED_VERSION`,
     set `magic = SHARED_MAGIC` **last**.
   - **Not creator:** wait until `magic` matches before returning (poll with
     `Sleep(10)`, max ~5 seconds — startup only, never for messages).
   - Never re-zero if you are not the creator. Never touch `head/tail/count` —
     Person 2's `send()/receive()` own them.
4. Test alone (before anyone else):
   - Person 2's `tests/sync_test.cpp` already follows your rules. Build it from
     the `feature/synchronization` branch and run two copies, A and B, on this PC.
     Expected: 20 messages each way, in order.
   - Also run your own small main twice: both copies must print "ready" and exit clean.
5. Push your branch, write 3–5 lines at the bottom of this file (done + how tested).

## Done when

- [ ] Two copies open the same memory; second copy never wipes the queues.
- [ ] `sync_test` A/B run passes using your `SharedMemory` (not its built-in copy).
- [ ] Clean exit: no leftover handle keeps the mapping alive.

## Viva questions to prepare

- What is shared memory / memory mapping? `CreateFileMapping` + `MapViewOfFile`.
- Why must only the creator zero the state? Why set `magic` last?
- Shared memory vs sockets: when does each work (same PC vs network)?
- Why is polling for `magic` OK at startup but not for messages?
