# Synchronization — Person 2 notes

Two chat programs on one PC. A sends on queue A→B, B sends on queue B→A.
Each queue holds 10 messages (`common/SharedChat.h`). Named Windows
semaphores per queue: `empty` (starts 10), `full` (starts 0), `mutex` (starts 1).

## Viva answers
- **Race condition:** both programs update `head/tail/count` at the same
  time → lost or overwritten message.
- **Critical section:** copy message + update indices. One program at a
  time, guarded by `mutex`. Keep it short — no printing/UI inside.
- **Why 3 semaphores?** `empty/full` count free/filled slots (producer
  blocks when full, consumer blocks when empty). `mutex` gives exclusion.
- **Deadlock trap:** never wait on `empty/full` while holding `mutex`.
- **Order:** send = wait(empty) → wait(mutex) → copy, tail++ →
  release(mutex) → signal(full). Receive is the mirror image.

## Rules for Person 1 (shared memory)
1. Mapping name `Local\OSChat_SharedMemory`, size `sizeof(SharedChatState)`.
2. Only the creator zeroes the state, sets `head=tail=count=0`, sets
   `version`, sets `magic` **last**. The other program waits for `magic`
   at startup, then calls `Synchronization::init(state)`.
3. Nobody touches `head/tail/count` outside `send()/receive()`.
4. Plain data only in shared memory: no `std::string`, no pointers.

## Run the tests
- `sync_unit` (or ctest): order both ways, empty timeout, 11th send blocks.
- `tests/run_sync_test.ps1`: runs copies A and B together, 20 messages
  each way, checks both logs. Expected: `SYNC TEST PASS`.

GUI note: receive from a worker thread, not the Qt UI thread.
