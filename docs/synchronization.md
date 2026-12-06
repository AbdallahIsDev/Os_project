# Synchronization — Person 2 viva notes

System: two chat processes on one Windows machine, messages in shared
memory (`common/SharedChat.h`), guarded by named Windows semaphores
(`Local\OSChat_A2B_*`, `Local\OSChat_B2A_*`). Full rules:
`docs/superpowers/specs/2026-12-06-synchronization-design.md`.

## Race condition
Both processes could update `head`/`tail`/`count` at the same instant and
overwrite or lose messages. Example: A and B both read `count = 9`, both
write slot 9, one message is lost.

## Critical section
The copy of a message plus the `head`/`tail`/`count` update. Only one
process may be inside it at a time — guaranteed by the per-queue mutex
semaphore (initial 1, max 1). Keep it short: no I/O or UI inside.

## Why three semaphores per queue?
- `Empty` (starts 10): counts free slots; producer blocks when 0.
- `Full` (starts 0): counts filled slots; consumer blocks when 0.
- `Mutex` (starts 1): mutual exclusion for the critical section only.

## Send / receive order (never swap)
Send: wait(empty) → wait(mutex) → copy, tail++, count++ → release(mutex) → signal(full).
Receive: wait(full) → wait(mutex) → copy out, head++, count-- → release(mutex) → signal(empty).

## Deadlock trap
Waiting on `empty`/`full` while holding `mutex`: the other process can
never enter its critical section to free/fill a slot. Always take
`empty`/`full` before `mutex`.

## Blocking waits, not polling
`WaitForSingleObject` sleeps the thread until the semaphore changes, so
no CPU is burned spinning. Polling is used only once at startup to wait
for Person 1's creator process to set `magic` — never for messages.

## Startup handshake (with Person 1)
Creator of the mapping zeroes the state, sets head/tail/count = 0, sets
`version`, sets `magic` last. The second process waits for `magic`
before touching any queue and never re-zeroes. `Synchronization::init()`
enforces this: it rejects a state whose magic/version are not set, and
rejects re-init with a different state pointer. `receiveTimeout()` bounds
the **total** wait (full + mutex) by its deadline and restores the full
token on expiry.

## Stale objects warning
Named objects die when the **last** handle closes — so stale counts/state
survive only while some process still holds a handle (a crashed process
closes its own handles; a surviving peer keeps the epoch alive). After
any hang/crash: make sure no old partner process is still running,
restart both processes together; reboot/logoff clears everything. Clean
exit = `CloseHandle` on all six handles (our `cleanup()`).
Same-session note: `Local\` objects are usable by any process of the same
user in this logon session (default DACL). Don't run untrusted
same-account code during the demo — it could squat the names. This is
the accepted course trust model, not a security boundary.

## How to test / how others integrate

- Unit: `sync_unit` (CMake/CTest) — init/cleanup, in-order send/receive
  both directions, empty-queue timeout, and the 11th-send-blocks-on-full
  case. Expected: `RESULT: PASS`.
- Two-process proof: `tests/run_sync_test.ps1` builds `sync_test`, runs
  role A and role B at the same time (20 messages each way, twice).
  Expected: `SYNC TEST PASS`, exit codes 0/0, logs in order, no gaps.
- Person 1 integration: create/map `Local\OSChat_SharedMemory`
  (creator zeroes + `magic` last, other waits for `magic`), then pass the
  `SharedChatState*` to `Synchronization::init()`. Do not touch
  `head/tail/count` outside `send()`/`receive()`.
- Person 5 (GUI) integration: call `send()`/`receive()` from a worker
  thread, never block the Qt UI thread; post received messages to the UI
  with signals/slots. `receiveTimeout()` exists for short polls if needed.

## Likely viva questions
- What is a semaphore? A kernel counter; wait decrements/blocks,
  signal increments (up to max).
- Race condition / critical section: see above.
- Why not one semaphore? `empty/full` are counting, `mutex` is binary
  exclusion; different roles and initial values.
- Mutex vs semaphore: mutex has an owner and is released by the owner;
  a semaphore has no owner — any process can signal it, which is exactly
  what producer-consumer needs (consumer signals `empty` for producer).
