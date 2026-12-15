SharedMemory_Project
====================

Contents
--------
src/shared_memory/SharedMemory.h
src/shared_memory/SharedMemory.cpp
shared_memory_test.cpp

IMPORTANT: Required existing project file
------------------------------------------
This package does NOT include common/SharedChat.h because that file is
frozen and must be copied unchanged from your team's repository.

Before compiling, place the original file here:
common/SharedChat.h

That file must define:
- SharedChatState
- SHARED_VERSION
- SHARED_MAGIC
- the version and magic fields used by SharedMemory.cpp

Build (MinGW-w64, from this folder)
-----------------------------------
g++ -std=c++11 shared_memory_test.cpp src/shared_memory/SharedMemory.cpp -o shared_memory_test.exe

Run shared_memory_test.exe in two separate terminals on the same PC.

The two runs should both report that shared memory is ready. This is only
a startup smoke test. Run Person 2's sync_test on the synchronization
branch for the required 20-message test in each direction.

Do not edit common/SharedChat.h. Do not replace Person 2's synchronization
logic; it owns queue head/tail/count and semaphore-protected send/receive.
