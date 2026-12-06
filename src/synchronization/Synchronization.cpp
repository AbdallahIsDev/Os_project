#include "Synchronization.h"

namespace {
bool createOne(HANDLE& out, const char* name, LONG initial, LONG maximum) {
    out = CreateSemaphoreA(nullptr, initial, maximum, name);
    return out != nullptr;
}
void closeOne(HANDLE& h) {
    if (h) { CloseHandle(h); h = nullptr; }
}
} // namespace

Synchronization::~Synchronization() { cleanup(); }

bool Synchronization::init(SharedChatState* state) {
    if (!state) return false;
    if (ready_) return true;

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

void Synchronization::cleanup() {
    closeOne(a2b_.empty); closeOne(a2b_.full); closeOne(a2b_.mutex);
    closeOne(b2a_.empty); closeOne(b2a_.full); closeOne(b2a_.mutex);
    state_ = nullptr;
    ready_ = false;
}
