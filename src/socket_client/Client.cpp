#include "Client.h"

#include <string>

Client::Client()
    : clientSocket(INVALID_SOCKET),
      buffer(""),
      winsockInitialized(false),
      lastError("") {
}

Client::~Client() {
    disconnect();
}

// الجزء الأول: الاتصال بالسيرفر
bool Client::connectToServer(const std::string& ip, int port, int timeoutMs) {

    lastError.clear();

    if (clientSocket != INVALID_SOCKET) {
        lastError = "already connected";
        return false; // already connected; disconnect first
    }
    if (port < 1 || port > 65535) {
        lastError = "invalid port";
        return false;
    }

    WSADATA wsaData;

    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        lastError = "WSAStartup failed";
        return false;
    }

    winsockInitialized = true;

    clientSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);

    if (clientSocket == INVALID_SOCKET) {
        lastError = "socket() failed";
        disconnect();
        return false;
    }

    sockaddr_in serverAddress{};

    serverAddress.sin_family = AF_INET;
    serverAddress.sin_port = htons(static_cast<u_short>(port));

    if (inet_pton(AF_INET, ip.c_str(), &serverAddress.sin_addr) != 1) {
        lastError = "not a valid IPv4 address";
        disconnect();
        return false;
    }

    // Non-blocking connect with a bounded wait: an unreachable or firewalled
    // host now fails after timeoutMs instead of hanging for ~21 s.
    u_long nonBlocking = 1;
    ioctlsocket(clientSocket, FIONBIO, &nonBlocking);

    int rc = connect(clientSocket, (sockaddr*)&serverAddress, sizeof(serverAddress));
    if (rc == SOCKET_ERROR) {
        int err = WSAGetLastError();
        if (err != WSAEWOULDBLOCK) {
            lastError = "connect failed (WSA error " + std::to_string(err) + ")";
            disconnect();
            return false;
        }

        // Winsock reports a completed connect in writefds and a failed one
        // in exceptfds, so wait on both and then read the real result from SO_ERROR.
        fd_set writeSet;
        fd_set exceptSet;
        FD_ZERO(&writeSet);
        FD_ZERO(&exceptSet);
        FD_SET(clientSocket, &writeSet);
        FD_SET(clientSocket, &exceptSet);

        timeval tv;
        tv.tv_sec = timeoutMs / 1000;
        tv.tv_usec = (timeoutMs % 1000) * 1000;

        int ready = select(0, nullptr, &writeSet, &exceptSet, &tv);
        if (ready == 0) {
            lastError = "timed out after " + std::to_string(timeoutMs) +
                        " ms (wrong IP, not on the same network, or blocked by the host firewall)";
            disconnect();
            return false;
        }
        if (ready == SOCKET_ERROR) {
            lastError = "select failed (WSA error " + std::to_string(WSAGetLastError()) + ")";
            disconnect();
            return false;
        }

        int soError = 0;
        int soErrorLen = sizeof(soError);
        getsockopt(clientSocket, SOL_SOCKET, SO_ERROR, (char*)&soError, &soErrorLen);
        if (soError != 0 || FD_ISSET(clientSocket, &exceptSet)) {
            if (soError == 0)
                soError = WSAECONNREFUSED;
            if (soError == WSAECONNREFUSED) {
                lastError = "connection refused (no server is listening on that IP and port)";
            } else {
                lastError = "connect failed (WSA error " + std::to_string(soError) + ")";
            }
            disconnect();
            return false;
        }
    }

    nonBlocking = 0;
    ioctlsocket(clientSocket, FIONBIO, &nonBlocking);

    // A dead server must not block the GUI thread inside sendText() either.
    DWORD sendTimeoutMs = 5000;
    setsockopt(clientSocket, SOL_SOCKET, SO_SNDTIMEO,
               (const char*)&sendTimeoutMs, sizeof(sendTimeoutMs));

    return true;
}

const std::string& Client::lastErrorText() const {
    return lastError;
}

// الجزء الثاني: إرسال رسالة إلى السيرفر
bool Client::sendText(const std::string& line) {

    if (clientSocket == INVALID_SOCKET) {
        return false;
    }

    std::string message = line + "\n";

    size_t totalSent = 0;

    while (totalSent < message.size()) {

        int sent = send(
            clientSocket,
            message.c_str() + totalSent,
            static_cast<int>(message.size() - totalSent),
            0
        );

        if (sent == SOCKET_ERROR || sent == 0) {
            return false;
        }

        totalSent += sent;
    }

    return true;
}

// الجزء الثالث: استقبال رسالة من السيرفر
bool Client::receiveLine(std::string& out) {

    if (clientSocket == INVALID_SOCKET) {
        return false;
    }

    while (true) {

        size_t pos = buffer.find('\n');

        if (pos != std::string::npos) {
            out = buffer.substr(0, pos);
            buffer.erase(0, pos + 1);
            return true;
        }

        char temp[512];

        int bytesReceived = recv(
            clientSocket,
            temp,
            sizeof(temp),
            0
        );

        if (bytesReceived <= 0) {
            return false;
        }

        buffer.append(temp, static_cast<size_t>(bytesReceived));
    }
}

// الجزء الرابع: قطع الاتصال وتنظيف الموارد
void Client::disconnect() {

    if (clientSocket != INVALID_SOCKET) {
        shutdown(clientSocket, SD_BOTH); // wake a blocked recv on another thread
        closesocket(clientSocket);
        clientSocket = INVALID_SOCKET;
    }

    if (winsockInitialized) {
        WSACleanup();
        winsockInitialized = false;
    }

    buffer.clear();
}