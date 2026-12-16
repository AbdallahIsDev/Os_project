#include <stdio.h>
#include <windows.h>
#include "Server.h"

int main(void)
{
    if (!server_start(5000))
        return 1;

    printf("Press Enter to stop (or close this window).\n");
    /* Without a console stdin is at EOF and getchar() returns at once;
       wait on the accept thread instead so the server stays up. */
    if (getchar() == EOF) {
        for (;;) {
            Sleep(500);
        }
    }

    server_stop();
    return 0;
}
