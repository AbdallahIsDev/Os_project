#pragma once
// Synchronization (Person 2): named Windows semaphores guarding the two
// shared-memory queues. See docs/superpowers/specs/2026-12-06-synchronization-design.md
// and docs/synchronization.md (viva notes).
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include "SharedChat.h"

enum class Endpoint { A, B };

class Synchronization {
public:
    Synchronization() = default;
    ~Synchronization();
    Synchronization(const Synchronization&) = delete;
    Synchronization& operator=(const Synchronization&) = delete;

    // Open/create the six named semaphores and bind to Person 1's shared
    // state. The creator must already have set magic/version (startup
    // handshake done). Returns false on null/not-ready state, a different
    // state on re-init, or any CreateSemaphore failure.
    bool init(SharedChatState* state);
    void cleanup(); // CloseHandle on every semaphore; safe to call twice.

    // Producer-consumer on the shared queues (spec order is mandatory):
    // send:    wait(empty) -> wait(mutex) -> copy+tail/count -> release(mutex) -> signal(full)
    // receive: wait(full)  -> wait(mutex) -> copy+head/count -> release(mutex) -> signal(empty)
    bool send(const ChatMessage& msg, Endpoint from);              // A->aToB, B->bToA
    bool receive(ChatMessage& out, Endpoint to);                   // blocking
    // Total wait (full + mutex) is bounded by ms; on timeout the full
    // token is restored and `out` is untouched.
    bool receiveTimeout(ChatMessage& out, Endpoint to, unsigned long ms);

private:
    struct DirectionSemaphores {
        HANDLE empty = nullptr;
        HANDLE full = nullptr;
        HANDLE mutex = nullptr;
    };
    DirectionSemaphores a2b_;
    DirectionSemaphores b2a_;
    SharedChatState* state_ = nullptr;
    bool ready_ = false;
};
