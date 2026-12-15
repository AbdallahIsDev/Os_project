#include <iostream>
#include "src/shared_memory/SharedMemory.h"

int main()
{
    SharedMemory memory;

    if (!memory.init()) {
        std::cerr << "Shared Memory initialization failed." << std::endl;
        return 1;
    }

    std::cout << "Shared Memory is ready!" << std::endl;
    std::cout << "Magic: " << memory.state()->magic << std::endl;

    memory.cleanup();
    return 0;
}
