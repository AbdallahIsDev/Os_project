#ifndef OSCHAT_SHAREDMEMORY_H
#define OSCHAT_SHAREDMEMORY_H

#include <windows.h>
#include "SharedChat.h"

class SharedMemory {
private:
    HANDLE hMapFile;
    SharedChatState* sharedState;

public:
    SharedMemory();
    ~SharedMemory();

    bool init();
    SharedChatState* state();
    void cleanup();
};

#endif
