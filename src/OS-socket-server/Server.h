#ifndef SERVER_H
#define SERVER_H

#include <stdbool.h>

/* Start the server on the given port (returns true on success) */
bool server_start(int port);

/* Stop the server and close all connections */
void server_stop(void);

#endif
