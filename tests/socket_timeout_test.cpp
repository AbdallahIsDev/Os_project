// Checks that Client::connectToServer() fails fast instead of hanging:
//  - invalid IP / invalid port are rejected before any network call
//  - a closed port on localhost is refused immediately
//  - an unreachable address fails within the requested timeout (not ~21 s)
#include "Client.h"
#include <chrono>
#include <cstdio>
#include <string>

static int failures = 0;
#define CHECK(cond, name) do { \
    if (cond) { std::printf("PASS: %s\n", name); } \
    else { std::printf("FAIL: %s\n", name); failures++; } \
} while (0)

using Clock = std::chrono::steady_clock;

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::string out;

    {
        Client c;
        CHECK(!c.connectToServer("not-an-ip", 5000, 500), "bad IP rejected");
        CHECK(c.lastErrorText().find("IPv4") != std::string::npos, "bad IP reason reported");
        CHECK(!c.connectToServer("127.0.0.1", 0, 500), "port 0 rejected");
        CHECK(!c.connectToServer("127.0.0.1", 70000, 500), "port 70000 rejected");
    }

    {
        // Nothing listens on port 1 on a normal Windows machine. Windows itself
        // retries a refused loopback connect for about 2 s before reporting
        // WSAECONNREFUSED, so allow up to 4 s here but expect the refusal reason.
        Client c;
        const auto start = Clock::now();
        const bool ok = c.connectToServer("127.0.0.1", 1, 5000);
        const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count();
        std::printf("  closed port gave up after %lld ms: %s\n", ms, c.lastErrorText().c_str());
        CHECK(!ok, "closed port rejected");
        CHECK(ms < 4500, "closed port answered inside the timeout");
        CHECK(c.lastErrorText().find("refused") != std::string::npos, "closed port reported as refused");
    }

    {
        // 192.0.2.1 is TEST-NET-1 (RFC 5737): never answers. The call must give
        // up after ~800 ms, far below the Windows default of about 21 seconds.
        Client c;
        const auto start = Clock::now();
        const bool ok = c.connectToServer("192.0.2.1", 5000, 800);
        const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count();
        std::printf("  unreachable address gave up after %lld ms: %s\n", ms, c.lastErrorText().c_str());
        CHECK(!ok, "unreachable address rejected");
        CHECK(ms < 3000, "unreachable address bounded by timeout");
        CHECK(!c.lastErrorText().empty(), "unreachable reason reported");
    }

    std::printf("socket_timeout_test failures=%d\n", failures);
    return failures ? 1 : 0;
}
