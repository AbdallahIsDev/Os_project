// Single-process unit tests for Synchronization. Stage 1: init/cleanup.
#include "Synchronization.h"
#include "SharedChat.h"
#include <cstdio>
#include <cstring>

static int failures = 0;
#define CHECK(cond, name) do { \
    if (cond) { std::printf("PASS: %s\n", name); } \
    else { std::printf("FAIL: %s\n", name); failures++; } \
} while (0)

int main() {
    SharedChatState state{};
    Synchronization sync;

    CHECK(!sync.init(nullptr), "init(null) rejected");
    CHECK(sync.init(&state), "init(state) ok");
    CHECK(sync.init(&state), "init twice ok (idempotent)");
    sync.cleanup();
    sync.cleanup(); // must be safe
    CHECK(true, "double cleanup safe");

    std::printf(failures ? "RESULT: FAIL (%d)\n" : "RESULT: PASS\n", failures);
    return failures ? 1 : 0;
}
