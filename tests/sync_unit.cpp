// Single-process tests for Synchronization: send/receive both ways,
// empty-queue timeout, and blocking when the queue is full.
#include "Synchronization.h"
#include "SharedChat.h"
#include <cstdio>
#include <cstring>
#include <thread>
#include <atomic>
#include <chrono>

static int failures = 0;
#define CHECK(cond, name) do { \
    if (cond) { std::printf("PASS: %s\n", name); } \
    else { std::printf("FAIL: %s\n", name); failures++; } \
    std::fflush(stdout); \
} while (0)

static ChatMessage makeMsg(int seq, const char* sender, const char* text) {
    ChatMessage m{};
    m.seq = seq;
    std::snprintf(m.sender, sizeof(m.sender), "%s", sender);
    std::snprintf(m.text, sizeof(m.text), "%s", text);
    return m;
}

int main() {
    SharedChatState state{};
    state.magic = SHARED_MAGIC;
    state.version = SHARED_VERSION;
    Synchronization sync;
    ChatMessage r{};

    // Not ready yet
    CHECK(!sync.send(makeMsg(0, "A", "early"), Endpoint::A), "send before init rejected");
    CHECK(!sync.receiveTimeout(r, Endpoint::B, 10), "receive before init rejected");
    CHECK(!sync.init(nullptr), "init(null) rejected");
    {
        SharedChatState notReady{};
        Synchronization sBad;
        CHECK(!sBad.init(&notReady), "init rejects state without magic/version");
    }
    CHECK(sync.init(&state), "init ok");
    CHECK(sync.init(&state), "init twice same state ok");
    {
        SharedChatState other{};
        other.magic = SHARED_MAGIC; other.version = SHARED_VERSION;
        CHECK(!sync.init(&other), "second init with different state rejected");
    }
    sync.cleanup();
    sync.cleanup();
    CHECK(!sync.send(makeMsg(0, "A", "late"), Endpoint::A), "send after cleanup rejected");

    // Fresh state for send/receive tests
    SharedChatState st2{};
    st2.magic = SHARED_MAGIC; st2.version = SHARED_VERSION;
    Synchronization s2;
    CHECK(s2.init(&st2), "stage2 init");

    // A -> B, in order
    CHECK(s2.send(makeMsg(0, "A", "hello-0"), Endpoint::A)
       && s2.send(makeMsg(1, "A", "hello-1"), Endpoint::A)
       && s2.send(makeMsg(2, "A", "hello-2"), Endpoint::A), "send 3 A->B");
    CHECK(s2.receive(r, Endpoint::B) && r.seq == 0 && std::strcmp(r.text, "hello-0") == 0
       && s2.receive(r, Endpoint::B) && r.seq == 1 && std::strcmp(r.sender, "A") == 0
       && s2.receive(r, Endpoint::B) && r.seq == 2, "receive 3 as B in order");
    CHECK(st2.aToB.count == 0, "aToB count back to 0");

    // B -> A mirror
    CHECK(s2.send(makeMsg(7, "B", "hi A"), Endpoint::B)
       && s2.receive(r, Endpoint::A) && r.seq == 7 && std::strcmp(r.text, "hi A") == 0,
          "B->A works");

    // Empty queue + timeout: false, output untouched
    r = makeMsg(99, "X", "sentinel");
    auto t0 = std::chrono::steady_clock::now();
    bool got = s2.receiveTimeout(r, Endpoint::B, 150);
    long waited = (long)std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0).count();
    CHECK(!got && r.seq == 99 && std::strcmp(r.text, "sentinel") == 0 && waited >= 100,
          "timeout on empty: false, output untouched, actually waited");

    // Full queue: 11th send blocks until a receive frees a slot
    bool fillOk = true;
    for (int i = 0; i < QUEUE_CAPACITY; i++)
        fillOk = s2.send(makeMsg(i, "A", "fill"), Endpoint::A) && fillOk;
    CHECK(fillOk, "filled queue to capacity 10");
    std::atomic<bool> sent11{false};
    std::thread producer([&] { sent11 = s2.send(makeMsg(10, "A", "eleven"), Endpoint::A); });
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    CHECK(!sent11.load(), "11th send blocked while queue full");
    CHECK(s2.receive(r, Endpoint::B) && r.seq == 0, "receive frees a slot");
    producer.join();
    bool drainOk = sent11.load();
    for (int expect = 1; expect <= 10; expect++)
        drainOk = s2.receive(r, Endpoint::B) && r.seq == expect && drainOk;
    CHECK(drainOk && st2.aToB.count == 0, "drained 1..10 in order, count 0");

    s2.cleanup();
    std::printf(failures ? "RESULT: FAIL (%d)\n" : "RESULT: PASS\n", failures);
    return failures ? 1 : 0;
}
