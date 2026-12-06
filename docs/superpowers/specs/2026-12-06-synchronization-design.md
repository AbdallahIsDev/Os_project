# Synchronization Design — OS Chat (Person 2)

Date: 2026-12-06
Owner: Person 2 (Synchronization)
Status: Approved approach 2. Queue rules defined here for Person 1 to follow.

## Intent

Two separate chat processes on the same Windows machine exchange messages
through shared memory without losing, duplicating, or corrupting messages,
even if both run at the same time. This module is the synchronization part
the doctor will question: race condition, critical section, semaphores,
producer-consumer.

## Goals

- Named Windows semaphores guard the shared queues.
- Producer blocks when a queue is full; consumer blocks when it is empty.
  No busy-waiting.
- A short critical section protects queue indices during copy.
- Standalone console test proves it before Qt GUI integration:
  two copies of one exe, one acts as A, one as B, on the same PC.

## Non-goals

- Shared memory creation/mapping itself (Person 1).
- Sockets, server, client (Persons 3 and 4).
- Qt GUI (Person 5). GUI later calls this module from a worker thread,
  never from the UI thread with a blocking wait.
- Cross-machine or cross-session use. `Local\` namespace = same logon session.

## Constraints (already decided by team)

- Windows + C/C++, VS Code + MinGW, Qt later, TCP for the socket system.
- Synchronization uses Windows API named semaphores, not POSIX semaphores.
- Only plain fixed-size data may live in shared memory: no `std::string`,
  no `QString`, no pointers.

## Approaches considered

1. Semaphore wrapper only. Small, but Person 1 could still misuse it.
2. Producer-consumer protocol (chosen). Semaphore wrapper inside,
   `empty/full/mutex` per direction, fixed queue rules Person 1 must follow.
3. Mutex only. Simpler, but loses the producer-consumer lesson and the
   bounded-buffer semaphores the viva expects.

## Queue rules for Person 1 (contract — follow exactly)

### Shared layout (`common/SharedChat.h`, plain data only)

```cpp
constexpr int QUEUE_CAPACITY = 10;

struct ChatMessage {
    int  seq;              // sender sequence number, from 0, for tests/viva
    char sender[32];       // "A" or "B", null-terminated
    char text[256];        // null-terminated
};

struct MessageQueue {
    ChatMessage slots[QUEUE_CAPACITY];
    int head;              // next slot to read  (consumer side)
    int tail;              // next slot to write (producer side)
    int count;             // messages stored; only touched under mutex
};

struct SharedChatState {
    unsigned int magic;    // 0x4F534348 ('OSCH'), set last by creator
    unsigned int version;  // 1 for this layout
    MessageQueue aToB;     // written by A, read by B
    MessageQueue bToA;     // written by B, read by A
};
```

### Named semaphores (6 total, created by this module)

| Name | Initial | Max | Meaning |
|------|---------|-----|---------|
| `Local\OSChat_A2B_Empty` | 10 | 10 | free slots in aToB |
| `Local\OSChat_A2B_Full`  | 0  | 10 | filled slots in aToB |
| `Local\OSChat_A2B_Mutex` | 1  | 1  | critical section for aToB |
| `Local\OSChat_B2A_Empty` | 10 | 10 | free slots in bToA |
| `Local\OSChat_B2A_Full`  | 0  | 10 | filled slots in bToA |
| `Local\OSChat_B2A_Mutex` | 1  | 1  | critical section for bToA |

Rules for Person 1's shared-memory code:

1. Create mapping `Local\OSChat_SharedMemory`, size `sizeof(SharedChatState)`.
2. Only the creator (no `ERROR_ALREADY_EXISTS`) zeroes the state, sets
   `head = tail = count = 0` for both queues, sets `version`, and sets
   `magic` **last**. A second process must never re-zero the queues.
3. The non-creator waits until `magic` matches (poll briefly at startup
   only — this is startup handshake, not message waiting) before use.
4. Person 1 owns mapping/creation. This module owns semaphore creation
   and all queue index changes. Person 1 must not touch `head/tail/count`
   outside the send/receive functions below.

### Send (producer) — order is mandatory

```
wait(empty)                 // block while queue full
wait(mutex)                 // enter critical section
slots[tail] = message       // copy plain data only
tail = (tail + 1) % QUEUE_CAPACITY
count++
release(mutex)              // leave critical section
signal(full)
```

### Receive (consumer) — order is mandatory

```
wait(full)                  // block while queue empty
wait(mutex)                 // enter critical section
message = slots[head]       // copy out first
head = (head + 1) % QUEUE_CAPACITY
count--
release(mutex)              // leave critical section
signal(empty)
```

### Hard rules

- Never wait on `empty`/`full` while holding `mutex` — deadlock.
- Hold `mutex` only for the copy + index update. No I/O, UI, or network inside.
- A only sends to aToB and receives from bToA; B is the mirror image.
- No busy-wait/polling for messages. Blocking waits only.
- Wait results are checked: `WAIT_OBJECT_0` ok, `WAIT_TIMEOUT` only when a
  timeout overload is used, `WAIT_FAILED` is an error (`GetLastError`).
- Cleanup is `CloseHandle` per process. Named objects die when the last
  handle closes; nobody forcibly deletes another process's objects.

## Module API (for Person 1 and GUI)

```cpp
enum class Endpoint { A, B };

class Synchronization {
public:
    bool init();                                   // open/create 6 semaphores
    bool send(const ChatMessage& msg, Endpoint from);
    bool receive(ChatMessage& out, Endpoint to);   // blocking
    bool receiveTimeout(ChatMessage& out, Endpoint to, unsigned long ms);
    void cleanup();
private:
    // semaphore handles + pointer to SharedChatState supplied by Person 1
};
```

Exact class shape may be adjusted in the plan, but names/order above are
the contract Person 1 builds against.

## Files

```
common/SharedChat.h            // contract layout above (shared by all)
src/synchronization/Synchronization.h
src/synchronization/Synchronization.cpp
tests/sync_test.cpp            // console: argv role A or B, echoes via opposite queue
docs/synchronization.md        // viva notes: race, critical section, deadlock rule
```

The test allocates its own mapping using Person 1's rules so this module
can be proven alone; final integration swaps in Person 1's real mapping code.

## Viva points this design must let Person 2 answer

- Race condition: both processes updating head/tail/count at once.
- Critical section: copy + index update under mutex only.
- Why three semaphores: empty/full bound the buffer, mutex gives exclusion.
- Deadlock trap: waiting on empty/full while holding mutex.
- Why blocking waits, not polling, for messages.
