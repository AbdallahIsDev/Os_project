#include <stdio.h>
#include "Server.h"

int main(void)
{
    if (!server_start(5000))
        return 1;

    printf("Press Enter to stop.\n");
    getchar();

    server_stop();
    return 0;
}
