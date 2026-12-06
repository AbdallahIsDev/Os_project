// Two-process proof for Synchronization (Person 2).
// Usage: sync_test <A|B> <logfile> [count] [gatefile]
// If gatefile is given, wait (max 10s) for it to appear before creating
// the mapping, so A and B really do start at the same instant.
// Allocates its own mapping by Person 1's rules (creator zeroes state and
// sets magic last; the other process waits for magic), then loops:
// send one message, receive one, verify seq/sender/text and order.
#include "Synchronization.h"
#include "SharedChat.h"
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>

int main(int argc, char** argv) {
    if (argc < 3 || (std::strcmp(argv[1], "A") != 0 && std::strcmp(argv[1], "B") != 0)) {
        std::fprintf(stderr, "usage: sync_test <A|B> <logfile> [count] [gatefile]\n");
        return 2;
    }
    const bool isA = argv[1][0] == 'A';
    const char me = argv[1][0];
    const char other = isA ? 'B' : 'A';
    const char* logPath = argv[2];
    const int count = argc > 3 ? std::atoi(argv[3]) : 20;
    if (count < 1) {
        std::fprintf(stderr, "[%c] count must be >= 1\n", me);
        return 2;
    }
    Endpoint myEndpoint = isA ? Endpoint::A : Endpoint::B;

    if (argc > 4) { // start gate: both processes released together by the script
        bool open = false;
        for (int i = 0; i < 1000 && !open; i++) {
            DWORD attr = GetFileAttributesA(argv[4]);
            open = attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
            if (!open) Sleep(10);
        }
        if (!open) {
            std::fprintf(stderr, "[%c] timed out waiting for start gate %s\n", me, argv[4]);
            return 3;
        }
    }

    HANDLE mapping = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr,
        PAGE_READWRITE, 0, (DWORD)sizeof(SharedChatState),
        "Local\\OSChat_SharedMemory");
    if (!mapping) {
        std::fprintf(stderr, "[%c] CreateFileMapping failed err=%lu\n", me, GetLastError());
        return 2;
    }
    const bool creator = GetLastError() != ERROR_ALREADY_EXISTS;
    auto* state = (SharedChatState*)MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SharedChatState));
    if (!state) {
        std::fprintf(stderr, "[%c] MapViewOfFile failed err=%lu\n", me, GetLastError());
        CloseHandle(mapping);
        return 2;
    }
    if (creator) {
        ZeroMemory(state, sizeof(SharedChatState));
        state->version = SHARED_VERSION;   // head/tail/count already 0
        state->magic = SHARED_MAGIC;       // set magic LAST
    } else {
        bool ready = false;
        for (int i = 0; i < 500 && !ready; i++) { // startup handshake only, max 5s
            ready = state->magic == SHARED_MAGIC && state->version == SHARED_VERSION;
            if (!ready) Sleep(10);
        }
        if (!ready) {
            std::fprintf(stderr, "[%c] timed out waiting for creator magic\n", me);
            UnmapViewOfFile(state); CloseHandle(mapping);
            return 3;
        }
    }

    Synchronization sync;
    if (!sync.init(state)) {
        std::fprintf(stderr, "[%c] synchronization init failed\n", me);
        UnmapViewOfFile(state); CloseHandle(mapping);
        return 2;
    }

    FILE* log = std::fopen(logPath, "w");
    if (!log) { std::fprintf(stderr, "[%c] cannot open log %s\n", me, logPath); return 2; }

    int failures = 0;
    for (int i = 0; i < count; i++) {
        ChatMessage out{};
        out.seq = i;
        std::snprintf(out.sender, sizeof(out.sender), "%c", me);
        std::snprintf(out.text, sizeof(out.text), "hello from %c %d", me, i);
        if (!sync.send(out, myEndpoint)) {
            std::fprintf(stderr, "[%c] send %d failed\n", me, i); failures++; break;
        }
        ChatMessage in{};
        if (!sync.receive(in, myEndpoint)) {
            std::fprintf(stderr, "[%c] receive %d failed\n", me, i); failures++; break;
        }
        char expectText[64];
        std::snprintf(expectText, sizeof(expectText), "hello from %c %d", other, i);
        const char expectSender[2] = {other, '\0'};
        bool ok = in.seq == i && std::strcmp(in.sender, expectSender) == 0
               && std::strcmp(in.text, expectText) == 0;
        std::fprintf(log, "recv seq=%d sender=%s text=%s %s\n",
                     in.seq, in.sender, in.text, ok ? "OK" : "MISMATCH");
        std::fflush(log);
        if (!ok) { failures++; break; }
    }
    std::fclose(log);
    sync.cleanup();
    UnmapViewOfFile(state);
    CloseHandle(mapping);
    std::printf("[%c] DONE failures=%d\n", me, failures);
    return failures ? 1 : 0;
}
