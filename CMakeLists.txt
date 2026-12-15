cmake_minimum_required(VERSION 3.20)
project(OS_Chat_Synchronization C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Threads REQUIRED)

# Person 2 module: named-semaphore producer-consumer over SharedChatState.
add_library(synchronization STATIC src/synchronization/Synchronization.cpp)
target_include_directories(synchronization PUBLIC common src/synchronization)
target_link_libraries(synchronization PUBLIC Threads::Threads)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    # standalone exes on lab PCs: no libstdc++/libwinpthread DLL hunt at demo time
    target_link_options(synchronization PUBLIC -static)
endif()

add_executable(sync_unit tests/sync_unit.cpp)
target_link_libraries(sync_unit PRIVATE synchronization)

add_executable(sync_test tests/sync_test.cpp)
target_link_libraries(sync_test PRIVATE synchronization)

# Person 1 module: named shared memory (layout in common/SharedChat.h).
add_library(shared_memory STATIC src/SharedMemory/src/shared_memory/SharedMemory.cpp)
target_include_directories(shared_memory PUBLIC common src/SharedMemory/src/shared_memory)

add_executable(shared_memory_test src/SharedMemory/shared_memory_test.cpp)
target_link_libraries(shared_memory_test PRIVATE shared_memory)

enable_testing()
add_test(NAME sync_unit COMMAND sync_unit)
# Two-process proof (real IPC) is tests/run_sync_test.ps1, kept as a script
# because it must launch A and B concurrently and check both logs.
# Person 1 module: named shared memory (layout in common/SharedChat.h).
add_library(shared_memory STATIC src/SharedMemory/src/shared_memory/SharedMemory.cpp)
target_include_directories(shared_memory PUBLIC common src/SharedMemory/src/shared_memory)

add_executable(shared_memory_test src/SharedMemory/shared_memory_test.cpp)
target_link_libraries(shared_memory_test PRIVATE shared_memory)

# Person 3 module: TCP chat server (thread per client), port 5000.
add_executable(socket_server src/OS-socket-server/main.c src/OS-socket-server/Server.c)
target_link_libraries(socket_server PRIVATE ws2_32)

# Person 4 module: TCP chat client (line protocol, see common rules).
add_library(socket_client STATIC src/socket_client/Client.cpp)
target_include_directories(socket_client PUBLIC src/socket_client)
target_link_libraries(socket_client PUBLIC ws2_32)

add_executable(socket_client_test tests/socket_client_test.cpp)
target_link_libraries(socket_client_test PRIVATE socket_client)

# Two-client socket proof (real server + client) is tests/run_socket_test.ps1.
