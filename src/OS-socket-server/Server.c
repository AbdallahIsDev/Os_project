#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include "Server.h"

#define MAX_CLIENTS  8
#define BUF_SIZE     1024
#define MAX_LINE     4096

static SOCKET           g_listen = INVALID_SOCKET;
static SOCKET           g_clients[MAX_CLIENTS];
static CRITICAL_SECTION g_lock;
static HANDLE           g_acceptThread = NULL;
static volatile int     g_running = 0;

/* send() may send fewer bytes than requested, so loop until all bytes are sent */
static int send_all(SOCKET s, const char *data, int len)
{
    int sent = 0;
    while (sent < len) {
        int n = send(s, data + sent, len - sent, 0);
        if (n == SOCKET_ERROR) {
            printf("send failed: %d\n", WSAGetLastError());
            return -1;
        }
        sent += n;
    }
    return 0;
}

/* Forward the complete line to every client except the sender */
static void forward_line(SOCKET from, const char *line, int len)
{
    SOCKET targets[MAX_CLIENTS];
    int count = 0;
    EnterCriticalSection(&g_lock);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (g_clients[i] != INVALID_SOCKET && g_clients[i] != from)
            targets[count++] = g_clients[i];
    }
    LeaveCriticalSection(&g_lock);
    for (int i = 0; i < count; i++) {
        send_all(targets[i], line, len);
    }
}

static void remove_client(SOCKET s)
{
    EnterCriticalSection(&g_lock);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (g_clients[i] == s) {
            g_clients[i] = INVALID_SOCKET;
            closesocket(s);
            break;
        }
    }
    LeaveCriticalSection(&g_lock);
}

/* One thread per client: receive bytes and collect them until '\n' is found */
static DWORD WINAPI client_thread(LPVOID param)
{
    SOCKET s = (SOCKET)(UINT_PTR)param;
    char buf[BUF_SIZE];
    char line[MAX_LINE];
    int  lineLen = 0;

    for (;;) {
        int n = recv(s, buf, sizeof(buf), 0);
        if (n == 0) {
            printf("Client disconnected.\n");
            break;
        }
        if (n == SOCKET_ERROR) {
            if (g_running)
                printf("recv failed: %d\n", WSAGetLastError());
            break;
        }

        for (int i = 0; i < n; i++) {
            if (lineLen >= MAX_LINE - 1)   /* Line too long without '\n': discard it */
                lineLen = 0;
            line[lineLen++] = buf[i];

            if (buf[i] == '\n') {          /* Complete line */
                line[lineLen] = '\0';
                printf("Received: %s", line);
                forward_line(s, line, lineLen);
                lineLen = 0;               /* Anything left stays in the buffer */
            }
        }
    }

    remove_client(s);
    return 0;
}

/* Accept thread: waits for new clients */
static DWORD WINAPI accept_thread(LPVOID param)
{
    (void)param;
    while (g_running) {
        SOCKET c = accept(g_listen, NULL, NULL);
        if (c == INVALID_SOCKET) {
            if (g_running)
                printf("accept failed: %d\n", WSAGetLastError());
            break;
        }

        int placed = 0;
        EnterCriticalSection(&g_lock);
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (g_clients[i] == INVALID_SOCKET) {
                g_clients[i] = c;
                placed = 1;
                break;
            }
        }
        LeaveCriticalSection(&g_lock);

        if (!placed) {
            printf("Too many clients, rejected.\n");
            closesocket(c);
            continue;
        }

        printf("Client connected.\n");
        HANDLE h = CreateThread(NULL, 0, client_thread, (LPVOID)(UINT_PTR)c, 0, NULL);
        if (h) CloseHandle(h);
        else   remove_client(c);
    }
    return 0;
}

bool server_start(int port)
{
    WSADATA wsa;
    struct sockaddr_in addr;

    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        printf("WSAStartup failed: %d\n", WSAGetLastError());
        return false;
    }

    g_listen = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (g_listen == INVALID_SOCKET) {
        printf("socket failed: %d\n", WSAGetLastError());
        WSACleanup();
        return false;
    }

    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port        = htons((u_short)port);
    memset(addr.sin_zero, 0, sizeof(addr.sin_zero));

    if (bind(g_listen, (struct sockaddr *)&addr, sizeof(addr)) == SOCKET_ERROR) {
        printf("bind failed: %d\n", WSAGetLastError());
        closesocket(g_listen);
        WSACleanup();
        return false;
    }

    if (listen(g_listen, SOMAXCONN) == SOCKET_ERROR) {
        printf("listen failed: %d\n", WSAGetLastError());
        closesocket(g_listen);
        WSACleanup();
        return false;
    }

    InitializeCriticalSection(&g_lock);
    for (int i = 0; i < MAX_CLIENTS; i++)
        g_clients[i] = INVALID_SOCKET;

    g_running = 1;
    g_acceptThread = CreateThread(NULL, 0, accept_thread, NULL, 0, NULL);
    if (!g_acceptThread) {
        printf("CreateThread failed: %lu\n", GetLastError());
        g_running = 0;
        closesocket(g_listen);
        DeleteCriticalSection(&g_lock);
        WSACleanup();
        return false;
    }

    printf("Server listening on port %d...\n", port);
    return true;
}

void server_stop(void)
{
    if (!g_running) return;
    g_running = 0;

    closesocket(g_listen);                 /* Makes accept() fail so the accept thread exits */
    g_listen = INVALID_SOCKET;
    WaitForSingleObject(g_acceptThread, 2000);
    CloseHandle(g_acceptThread);

    EnterCriticalSection(&g_lock);         /* Close the clients so their recv() calls return */
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (g_clients[i] != INVALID_SOCKET) {
            closesocket(g_clients[i]);
            g_clients[i] = INVALID_SOCKET;
        }
    }
    LeaveCriticalSection(&g_lock);

    Sleep(200);                            /* Short wait for the threads to finish */
    DeleteCriticalSection(&g_lock);
    WSACleanup();
    printf("Server stopped.\n");
}
