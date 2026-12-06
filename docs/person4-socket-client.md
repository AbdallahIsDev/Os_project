# Person 4 — Socket Client

Branch: `feature/socket-client`
Files you create: `src/socket_client/Client.h`, `src/socket_client/Client.cpp`
Works **with Person 3**: your code and his only talk if you agree the protocol first.

## Step 0 — Agree with Person 3 (15 minutes, before coding)

Decide together, then write it in `common/SocketProtocol.h`:
- Port: **5000**, protocol TCP. Server IP is entered by the user (or given as argument).
- Message format (recommended simple line protocol, pick one and freeze it):
  one message per line — `senderName: text` followed by `'\n'`.

## Your job in one line

Run on PC 2: connect to the server, send lines, receive lines.

## Steps (in this order)

1. `WSAStartup` → `socket(AF_INET, SOCK_STREAM, IPPROTO_TCP)` →
   convert IP text with `inet_pton` → `connect(serverIP, 5000)`. Check every return.
2. Send: append `'\n'`, then loop `send` until all bytes are sent (partial sends happen).
3. Receive in a background thread: loop `recv`, append to a string buffer,
   split on `'\n'` — TCP may split one message or join two. Deliver complete
   lines one by one. Keep this class Qt-free (no Qt types in the header).
4. Interface suggestion:
   ```cpp
   class Client {
   public:
       bool connectToServer(const std::string& ip, int port);
       bool sendText(const std::string& line);        // adds '\n' per protocol
       bool receiveLine(std::string& out);            // blocks; GUI calls from worker thread
       void disconnect();
   };
   ```
5. Test alone: connect to Person 3's server **on the same PC first**
   (`127.0.0.1`), send/receive a few lines. Then the real test: server on PC 1,
   client on PC 2, same Wi-Fi. (Connection fails on PC 2 but works on PC 1?
   Almost always Windows Firewall on PC 1 — allow the server app.)
6. Push branch, write 3–5 lines at the bottom of this file.

## Done when

- [ ] Sends and receives whole lines both ways with Person 3's server.
- [ ] Clean handling of disconnect (server closed → receive returns false, no hang/crash).
- [ ] Works on two physical devices, not only localhost.

## Viva questions to prepare

- Client vs server: who calls `bind/listen/accept`, who calls `connect`?
- What is an IP address + port? `inet_pton` does what?
- Why must receive run on a thread when a GUI uses this class?
- Why can one `recv` return half a message?
