// Single-process unit tests for Synchronization. Stage 1: init/cleanup.
#include "Synchronization.h"
#include "SharedChat.h"
#include <cstdio>
#include <cstring>
#include <thread>
#include <atomic>
#include <chrono>

static ChatMessage makeMsg(int seq, const char* sender, const char* text) {
    ChatMessage m{};
    m.seq = seq;
    std::snprintf(m.sender, sizeof(m.sender), "%s", sender);
    std::snprintf(m.text, sizeof(m.text), "%s", text);
    return m;
}

static int failures = 0;
#define CHECK(cond, name) do { \
    if (cond) { std::printf("PASS: %s\n", name); } \
    else { std::printf("FAIL: %s\n", name); failures++; } \
} while (0)

int main() {
    SharedChatState state{}; // zeroed: simulates Person 1 creator
    state.magic = SHARED_MAGIC;
    state.version = SHARED_VERSION;
    Synchronization sync;

    ChatMessage tmp{};
    CHECK(!sync.send(makeMsg(0, "A", "early"), Endpoint::A), "send before init rejected");
    CHECK(!sync.receive(tmp, Endpoint::B), "receive before init rejected");

    CHECK(!sync.init(nullptr), "init(null) rejected");
    CHECK(sync.init(&state), "init(state) ok");
    CHECK(sync.init(&state), "init twice ok (idempotent)");
    sync.cleanup();
    sync.cleanup(); // must be safe
    CHECK(true, "double cleanup safe");
    CHECK(!sync.send(makeMsg(0, "A", "late"), Endpoint::A), "send after cleanup rejected");

    // --- Stage 2: producer-consumer (fresh state + fresh semaphores) ---
    SharedChatState st2{};
    st2.magic = SHARED_MAGIC; st2.version = SHARED_VERSION;
    Synchronization s2;
    CHECK(s2.init(&st2), "stage2 init");

    // (a) A->B order + count, and B->A mirror
    bool aOk = s2.send(makeMsg(0, "A", "hello-0"), Endpoint::A)
            && s2.send(makeMsg(1, "A", "hello-1"), Endpoint::A)
            && s2.send(makeMsg(2, "A", "hello-2"), Endpoint::A);
    CHECK(aOk, "send 3 A->B");
    ChatMessage r{};
    bool orderOk = s2.receive(r, Endpoint::B) && r.seq == 0 && std::strcmp(r.text, "hello-0") == 0
                && s2.receive(r, Endpoint::B) && r.seq == 1 && std::strcmp(r.sender, "A") == 0
                && s2.receive(r, Endpoint::B) && r.seq == 2 && std::strcmp(r.text, "hello-2") == 0;
    CHECK(orderOk, "receive 3 as B in order");
    CHECK(st2.aToB.count == 0, "aToB count back to 0");
    CHECK(s2.send(makeMsg(7, "B", "hi A"), Endpoint::B)
       && s2.receive(r, Endpoint::A) && r.seq == 7 && std::strcmp(r.text, "hi A") == 0,
          "B->A mirror works");

    // (b) timeout on empty queue leaves output untouched
    ChatMessage sentinel = makeMsg(99, "X", "sentinel");
    r = sentinel;
    auto t0 = std::chrono::steady_clock::now();
    bool got = s2.receiveTimeout(r, Endpoint::B, 150);
    long waited = (long)std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0).count();
    CHECK(!got, "receiveTimeout on empty returns false");
    CHECK(r.seq == 99 && std::strcmp(r.text, "sentinel") == 0, "output untouched on timeout");
    CHECK(waited >= 100, "receiveTimeout actually waited");

    // (d) full queue: 11th send blocks until a receive frees a slot
    bool fillOk = true;
    for (int i = 0; i < QUEUE_CAPACITY; i++)
        fillOk = s2.send(makeMsg(i, "A", "fill"), Endpoint::A) && fillOk;
    CHECK(fillOk, "filled queue to capacity 10");
    std::atomic<bool> sent11{false};
    std::thread producer([&] {
        sent11 = s2.send(makeMsg(10, "A", "eleven"), Endpoint::A);
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    CHECK(!sent11.load(), "11th send blocked while queue full");
    CHECK(s2.receive(r, Endpoint::B) && r.seq == 0, "receive frees a slot (seq 0)");
    producer.join();
    CHECK(sent11.load(), "11th send completed after receive");
    bool drainOk = true;
    for (int expect = 1; expect <= 10; expect++) {
        drainOk = s2.receive(r, Endpoint::B) && r.seq == expect && drainOk;
    }
    CHECK(drainOk, "drained seq 1..10 in order, nothing lost/duplicated");
    CHECK(st2.aToB.count == 0, "count 0 after drain");

    s2.cleanup();

    std::printf(failures ? "RESULT: FAIL (%d)\n" : "RESULT: PASS\n", failures);
    return failures ? 1 : 0;
}
