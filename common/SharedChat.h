#pragma once
// Qt defines a macro named "slots"; a member named slots breaks when this
// header is included after Qt headers. Undefine it before the layout.
#ifdef slots
#undef slots
#endif
// Frozen shared-memory layout for the OS Chat project.
// Owner of the mapping: Person 1. Owner of the semaphores/queue rules: Person 2.
// Plain fixed-size data only: no std::string, no QString, no pointers.

constexpr int QUEUE_CAPACITY = 10;
constexpr unsigned int SHARED_MAGIC = 0x4F534348u; // 'OSCH'
constexpr unsigned int SHARED_VERSION = 1;

struct ChatMessage {
    int  seq;          // sender sequence number, starting at 0 (tests/viva)
    char sender[32];   // "A" or "B", null-terminated
    char text[256];    // null-terminated
};

struct MessageQueue {
    ChatMessage slots[QUEUE_CAPACITY];
    int head;          // next slot to read  (consumer side)
    int tail;          // next slot to write (producer side)
    int count;         // stored messages; touched only under mutex
};

struct SharedChatState {
    unsigned int magic;    // SHARED_MAGIC, set last by the creator process
    unsigned int version;  // SHARED_VERSION
    MessageQueue aToB;     // written by A, read by B
    MessageQueue bToA;     // written by B, read by A
};
