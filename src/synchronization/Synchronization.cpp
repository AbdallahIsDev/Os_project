#include "Synchronization.h"

namespace {
bool createOne(HANDLE& out, const char* name, LONG initial, LONG maximum) {
    out = CreateSemaphoreA(nullptr, initial, maximum, name);
    return out != nullptr;
}
void closeOne(HANDLE& h) {
    if (h) { CloseHandle(h); h = nullptr; }
}
bool waitOne(HANDLE h, DWORD ms) {
    return h && WaitForSingleObject(h, ms) == WAIT_OBJECT_0;
}
bool signalOne(HANDLE h) {
    return h && ReleaseSemaphore(h, 1, nullptr) != FALSE;
}
} // namespace

Synchronization::~Synchronization() { cleanup(); }

bool Synchronization::init(SharedChatState* state) {
    if (ready_) return state_ == state; // re-init only for the same state
    if (!state) return false;
    // Creator must have finished Person 1's startup handshake first.
    if (state->magic != SHARED_MAGIC || state->version != SHARED_VERSION) return false;

    // exact names/initial/max from the spec table; if a semaphore already
    // exists (other process created it) the OS ignores initial/max.
    bool a = createOne(a2b_.empty, "Local\\OSChat_A2B_Empty", QUEUE_CAPACITY, QUEUE_CAPACITY)
          && createOne(a2b_.full,  "Local\\OSChat_A2B_Full",  0,             QUEUE_CAPACITY)
          && createOne(a2b_.mutex, "Local\\OSChat_A2B_Mutex", 1,             1)
          && createOne(b2a_.empty, "Local\\OSChat_B2A_Empty", QUEUE_CAPACITY, QUEUE_CAPACITY)
          && createOne(b2a_.full,  "Local\\OSChat_B2A_Full",  0,             QUEUE_CAPACITY)
          && createOne(b2a_.mutex, "Local\\OSChat_B2A_Mutex", 1,             1);
    if (!a) { cleanup(); return false; }

    state_ = state;
    ready_ = true;
    return true;
}

bool Synchronization::send(const ChatMessage& msg, Endpoint from) {
    if (!ready_ || !state_) return false;
    DirectionSemaphores& sem = (from == Endpoint::A) ? a2b_ : b2a_;
    MessageQueue& q = (from == Endpoint::A) ? state_->aToB : state_->bToA;

    if (!waitOne(sem.empty, INFINITE)) return false;      // block while full
    if (!waitOne(sem.mutex, INFINITE)) { signalOne(sem.empty); return false; }
    // --- critical section: copy + index update only ---
    if (q.count < 0 || q.count >= QUEUE_CAPACITY
        || q.tail < 0 || q.tail >= QUEUE_CAPACITY) {      // stale-state guard
        signalOne(sem.mutex); signalOne(sem.empty); return false;
    }
    q.slots[q.tail] = msg;
    q.slots[q.tail].sender[sizeof(q.slots[q.tail].sender) - 1] = '\0';
    q.slots[q.tail].text[sizeof(q.slots[q.tail].text) - 1] = '\0';
    q.tail = (q.tail + 1) % QUEUE_CAPACITY;
    q.count++;
    // --- end critical section ---
    signalOne(sem.mutex);
    return signalOne(sem.full);
}

bool Synchronization::receiveTimeout(ChatMessage& out, Endpoint to, unsigned long ms) {
    if (!ready_ || !state_) return false;
    DirectionSemaphores& sem = (to == Endpoint::B) ? a2b_ : b2a_;
    MessageQueue& q = (to == Endpoint::B) ? state_->aToB : state_->bToA;

    const ULONGLONG start = GetTickCount64();
    if (!waitOne(sem.full, ms)) return false;             // timeout: out untouched
    DWORD mutexWait = INFINITE;                           // bound total wait by deadline
    if (ms != INFINITE) {
        ULONGLONG elapsed = GetTickCount64() - start;
        if (elapsed > ms) { signalOne(sem.full); return false; }
        mutexWait = elapsed >= ms ? 0 : (DWORD)(ms - elapsed);
    }
    if (!waitOne(sem.mutex, mutexWait)) { signalOne(sem.full); return false; }
    // --- critical section: copy out + index update only ---
    if (q.count <= 0 || q.count > QUEUE_CAPACITY
        || q.head < 0 || q.head >= QUEUE_CAPACITY) {      // stale-state guard
        signalOne(sem.mutex); signalOne(sem.full); return false;
    }
    out = q.slots[q.head];
    q.head = (q.head + 1) % QUEUE_CAPACITY;
    q.count--;
    // --- end critical section ---
    signalOne(sem.mutex);
    return signalOne(sem.empty);
}

bool Synchronization::receive(ChatMessage& out, Endpoint to) {
    return receiveTimeout(out, to, INFINITE);
}

void Synchronization::cleanup() {
    closeOne(a2b_.empty); closeOne(a2b_.full); closeOne(a2b_.mutex);
    closeOne(b2a_.empty); closeOne(b2a_.full); closeOne(b2a_.mutex);
    state_ = nullptr;
    ready_ = false;
}
