#ifndef SHAREDMEMORY_H
#define SHAREDMEMORY_H

#include <windows.h>
#include "../../common/SharedChat.h"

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
