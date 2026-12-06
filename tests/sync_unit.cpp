// Single-process unit tests for Synchronization. Stage 1: init/cleanup.
#include "Synchronization.h"
#include "SharedChat.h"
#include <cstdio>
#include <cstring>
#include <thread>
#include <atomic>
#include <chrono>
#include <memory>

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
    std::fflush(stdout); \
} while (0)

int main() {
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    SharedChatState state{}; // zeroed: simulates Person 1 creator
    state.magic = SHARED_MAGIC;
    state.version = SHARED_VERSION;
    Synchronization sync;

    ChatMessage tmp{};
    CHECK(!sync.send(makeMsg(0, "A", "early"), Endpoint::A), "send before init rejected");
    CHECK(!sync.receive(tmp, Endpoint::B), "receive before init rejected");
    CHECK(!sync.receiveTimeout(tmp, Endpoint::B, 10), "receiveTimeout before init rejected");

    CHECK(!sync.init(nullptr), "init(null) rejected");
    {   // state whose creator has not set magic/version yet
        SharedChatState notReady{};
        Synchronization sBad;
        CHECK(!sBad.init(&notReady), "init rejects state without magic/version");
    }
    CHECK(sync.init(&state), "init(state) ok");
    CHECK(sync.init(&state), "init twice same state ok (idempotent)");
    {
        SharedChatState other{};
        other.magic = SHARED_MAGIC; other.version = SHARED_VERSION;
        CHECK(!sync.init(&other), "second init with different state rejected");
    }
    sync.cleanup();
    sync.cleanup(); // must be safe
    CHECK(true, "double cleanup safe");
    CHECK(!sync.send(makeMsg(0, "A", "late"), Endpoint::A), "send after cleanup rejected");

    // --- Stage 2: producer-consumer (fresh state + fresh semaphores) ---
    auto st2Owner = std::make_unique<SharedChatState>();
    SharedChatState& st2 = *st2Owner;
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

    // (e) non-terminated caller arrays are terminated on copy
    {
        ChatMessage raw{};
        raw.seq = 5;
        std::memset(raw.sender, 'X', sizeof(raw.sender));
        std::memset(raw.text, 'Y', sizeof(raw.text));
        CHECK(s2.send(raw, Endpoint::A), "send unterminated arrays");
        CHECK(s2.receive(r, Endpoint::B), "receive unterminated arrays");
        CHECK(r.sender[31] == '\0' && std::strlen(r.sender) == 31
           && r.text[255] == '\0' && std::strlen(r.text) == 255,
              "sender/text forced terminated in queue");
    }

    // (f) corrupt tail/head indices rejected, tokens restored
    const int savedTail = st2.aToB.tail;
    st2.aToB.tail = 99;
    CHECK(!s2.send(makeMsg(0, "A", "x"), Endpoint::A), "send with corrupt tail rejected");
    st2.aToB.tail = savedTail;
    CHECK(s2.send(makeMsg(20, "A", "after-tail-fix"), Endpoint::A), "send works after tail fixed");
    CHECK(s2.receive(r, Endpoint::B) && r.seq == 20, "receive tail-fix message (token restored)");
    CHECK(s2.send(makeMsg(21, "A", "head-test"), Endpoint::A), "send for corrupt-head test");
    const int savedHead = st2.aToB.head;
    st2.aToB.head = -5;
    CHECK(!s2.receiveTimeout(r, Endpoint::B, 2000), "receive with corrupt head rejected");
    st2.aToB.head = savedHead;
    CHECK(s2.receiveTimeout(r, Endpoint::B, 2000) && r.seq == 21,
          "receive works after head fixed (full token restored)");

    // (g) B->A full-block mirror
    {
        bool fillB = true;
        for (int i = 0; i < QUEUE_CAPACITY; i++)
            fillB = s2.send(makeMsg(i, "B", "fillB"), Endpoint::B) && fillB;
        CHECK(fillB, "filled bToA to capacity");
        std::atomic<bool> sentB11{false};
        std::thread prodB([&] { sentB11 = s2.send(makeMsg(10, "B", "elevenB"), Endpoint::B); });
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
        CHECK(!sentB11.load(), "11th B send blocked while bToA full");
        CHECK(s2.receive(r, Endpoint::A) && r.seq == 0, "A receive frees bToA slot");
        prodB.join();
        bool drainB = sentB11.load();
        for (int expect = 1; expect <= 10; expect++)
            drainB = s2.receive(r, Endpoint::A) && r.seq == expect && drainB;
        CHECK(drainB, "bToA drained 1..10 in order");
    }

    // (h) receiveTimeout deadline also bounds the mutex wait:
    // grab the A2B mutex externally (simulates peer stuck in critical section)
    {
        CHECK(s2.send(makeMsg(42, "A", "deadline"), Endpoint::A), "send for deadline test");
        HANDLE ext = OpenSemaphoreA(SEMAPHORE_MODIFY_STATE | SYNCHRONIZE, FALSE,
                                     "Local\\OSChat_A2B_Mutex");
        CHECK(ext != nullptr, "opened A2B mutex externally");
        CHECK(ext && WaitForSingleObject(ext, 0) == WAIT_OBJECT_0, "external hold on mutex");
        std::atomic<bool> timedDone{false};
        std::atomic<bool> timedResult{true};
        std::thread asker([&] {
            ChatMessage local{};
            timedResult = s2.receiveTimeout(local, Endpoint::B, 300);
            timedDone = true;
        });
        asker.detach();
        std::this_thread::sleep_for(std::chrono::milliseconds(1500));
        CHECK(timedDone.load() && !timedResult.load(),
              "receiveTimeout returns false within deadline while mutex held");
        if (ext) { ReleaseSemaphore(ext, 1, nullptr); CloseHandle(ext); }
        std::this_thread::sleep_for(std::chrono::milliseconds(300)); // let detached thread settle in RED
        CHECK(s2.receiveTimeout(r, Endpoint::B, 2000) && r.seq == 42,
              "message still receivable after external release (full token restored)");
    }

    s2.cleanup();

    std::printf(failures ? "RESULT: FAIL (%d)\n" : "RESULT: PASS\n", failures);
    return failures ? 1 : 0;
}
