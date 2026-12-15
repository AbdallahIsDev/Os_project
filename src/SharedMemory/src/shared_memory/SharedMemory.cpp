#include "SharedMemory.h"

SharedMemory::SharedMemory()
    : hMapFile(NULL), sharedState(NULL)
{
}

SharedMemory::~SharedMemory()
{
    cleanup();
}

bool SharedMemory::init()
{
    // Safe if init() is called more than once.
    cleanup();

    // Create a new named mapping, or open the existing one.
    hMapFile = CreateFileMappingA(
        INVALID_HANDLE_VALUE,
        NULL,
        PAGE_READWRITE,
        0,
        static_cast<DWORD>(sizeof(SharedChatState)),
        "Local\\OSChat_SharedMemory"
    );

    // Check this immediately after CreateFileMappingA.
    DWORD lastError = GetLastError();

    if (hMapFile == NULL) {
        return false;
    }

    const bool isCreator = (lastError != ERROR_ALREADY_EXISTS);

    // Map the shared memory into this process's address space.
    sharedState = static_cast<SharedChatState*>(
        MapViewOfFile(
            hMapFile,
            FILE_MAP_ALL_ACCESS,
            0,
            0,
            sizeof(SharedChatState)
        )
    );

    if (sharedState == NULL) {
        cleanup();
        return false;
    }

    if (isCreator) {
        // Only the process that created the mapping initializes it.
        ZeroMemory(sharedState, sizeof(SharedChatState));

        sharedState->version = SHARED_VERSION;

        // Write magic last to indicate initialization is complete.
        sharedState->magic = SHARED_MAGIC;
    } else {
        // Another process created the mapping. Wait briefly for its
        // startup initialization to finish; this is not message polling.
        volatile SharedChatState* volatileState = sharedState;
        const DWORD startTime = GetTickCount();

        while (volatileState->magic != SHARED_MAGIC) {
            if (GetTickCount() - startTime >= 5000) {
                cleanup();
                return false;
            }

            Sleep(10);
        }

        if (volatileState->version != SHARED_VERSION) {
            cleanup();
            return false;
        }
    }

    return true;
}

SharedChatState* SharedMemory::state()
{
    return sharedState;
}

void SharedMemory::cleanup()
{
    if (sharedState != NULL) {
        UnmapViewOfFile(sharedState);
        sharedState = NULL;
    }

    if (hMapFile != NULL) {
        CloseHandle(hMapFile);
        hMapFile = NULL;
    }
}
