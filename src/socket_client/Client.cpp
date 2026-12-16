#include "Client.h"

Client::Client()
    : clientSocket(INVALID_SOCKET),
      buffer(""),
      winsockInitialized(false) {
}

Client::~Client() {
    disconnect();
}

// الجزء الأول: الاتصال بالسيرفر
bool Client::connectToServer(const std::string& ip, int port) {

    if (clientSocket != INVALID_SOCKET) {
        return false; // already connected; disconnect first
    }
    if (port < 1 || port > 65535) {
        return false;
    }

    WSADATA wsaData;

    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        return false;
    }

    winsockInitialized = true;

    clientSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);

    if (clientSocket == INVALID_SOCKET) {
        disconnect();
        return false;
    }

    sockaddr_in serverAddress{};

    serverAddress.sin_family = AF_INET;
    serverAddress.sin_port = htons(port);

    if (inet_pton(AF_INET, ip.c_str(), &serverAddress.sin_addr) != 1) {
        disconnect();
        return false;
    }

    if (connect(
        clientSocket,
        (sockaddr*)&serverAddress,
        sizeof(serverAddress)
    ) == SOCKET_ERROR) {
        disconnect();
        return false;
    }

    return true;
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