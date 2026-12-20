#include <stdio.h>
#include <windows.h>
#include "Server.h"

int main(void)
{
    /* The GUI reads our log through a pipe; unbuffered output means
       "Client connected." reaches it immediately instead of sitting in a buffer. */
    setvbuf(stdout, NULL, _IONBF, 0);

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
