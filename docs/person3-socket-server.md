# Person 3 — Socket Server

Branch: `feature/socket-server`
Files you create: `src/socket_server/Server.h`, `src/socket_server/Server.cpp`
Works **with Person 4**: your code and his only talk if you agree the protocol first.

## Step 0 — Agree with Person 4 (15 minutes, before coding)

Decide together, then write it in `common/SocketProtocol.h`:
- Port: **5000**, protocol TCP.
- Message format (recommended simple line protocol, pick one and freeze it):
  one message per line — `senderName: text` followed by `'\n'`.
  Example bytes: `Ali: hello\n`
- Server forwards each complete line to the other connected client.
  Scope is 2 devices for the demo; forwarding to all others is fine.

## Your job in one line

Run on PC 1: accept the client connection, receive lines in a thread,
forward each line to the other side.

## Steps (in this order)

1. `WSAStartup` → `socket(AF_INET, SOCK_STREAM, IPPROTO_TCP)` →
   `bind` to `INADDR_ANY`, port 5000 → `listen` → loop `accept`.
   `WSACleanup` on exit. Check every return value, print errors with `WSAGetLastError()`.
2. Thread per client (`std::thread`): loop `recv` into a buffer and append to a
   string. TCP is a byte stream — a message may arrive split or two may arrive
   together. Only forward **complete lines** (up to `'\n'`); keep the rest buffered.
3. Send with a loop: `send` may send fewer bytes than requested — keep sending
   until all bytes are gone.
4. Interface suggestion (keep it Qt-free):
   ```cpp
   class Server {
   public:
       bool start(int port);   // startup + bind + listen, then accept loop blocks/threads
       void stop();
   };
   ```
5. Test alone: run your server, connect with a tiny dummy client
   (PowerShell `TcpClient` script is enough) that sends `Ali: hello\n`.
   Server must print the full line. Then test on one PC first
   (client to `127.0.0.1`) before the two-PC test.
6. Push branch, write 3–5 lines at the bottom of this file.

## Done when

- [ ] Client on PC 2 connects; lines arrive whole, in order, no cut messages.
- [ ] Server survives client disconnect (prints it, keeps listening).
- [ ] Windows Firewall prompt handled for the demo (allow on private network).

## Viva questions to prepare

- Socket vs IP/port? `bind/listen/accept` each do what?
- TCP vs UDP? Why TCP for chat?
- Why threads: what blocks if accept/recv runs on the main thread?
- Why can one `recv` return half a message?
