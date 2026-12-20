// End-to-end test for the socket client against the real server (port 5000).
// Roles: A sends first and expects B's reply; B expects A's line and replies.
// Server forwards complete lines to the other client.
// Usage: socket_client_test <A|B> [serverIp] [serverPort]
// (defaults 127.0.0.1:5000; run_lan_test.ps1 passes the LAN IP for B).
#include "Client.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

static int failures = 0;
#define CHECK(cond, name) do { \
    if (cond) { std::printf("PASS: %s\n", name); } \
    else { std::printf("FAIL: %s\n", name); failures++; } \
    std::fflush(stdout); \
} while (0)

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0); // logs must appear when redirected
    if (argc < 2 || (std::strcmp(argv[1], "A") != 0 && std::strcmp(argv[1], "B") != 0)) {
        std::fprintf(stderr, "usage: socket_client_test <A|B> [ip] [port]\n");
        return 2;
    }
    const bool isA = argv[1][0] == 'A';
    const std::string ip = (argc > 2 && argv[2][0] != '\0') ? argv[2] : "127.0.0.1";
    const int port = (argc > 3) ? std::atoi(argv[3]) : 5000;
    Client c;
    std::string out;

    CHECK(!c.sendText("Ali: early"), "send before connect rejected");
    CHECK(!c.receiveLine(out), "receive before connect rejected");
    const bool connected = c.connectToServer(ip, port);
    if (!connected)
        std::printf("  connect to %s:%d failed: %s\n", ip.c_str(), port, c.lastErrorText().c_str());
    CHECK(connected, "connect ok");
    CHECK(!c.connectToServer(ip, port), "second connect rejected");
    if (!connected) {
        std::printf("[%s] DONE failures=%d\n", argv[1], failures);
        return 1;
    }

    if (isA) {
        CHECK(c.sendText("Ali: hello from A"), "A send ok");
        CHECK(c.receiveLine(out) && out == "Basma: reply from B", "A received B reply");
    } else {
        CHECK(c.receiveLine(out) && out == "Ali: hello from A", "B received A line");
        CHECK(c.sendText("Basma: reply from B"), "B reply ok");
    }

    c.disconnect();
    c.disconnect();
    CHECK(!c.sendText("Ali: late"), "send after disconnect rejected");
    std::printf("[%s] DONE failures=%d\n", argv[1], failures);
    return failures ? 1 : 0;
}
