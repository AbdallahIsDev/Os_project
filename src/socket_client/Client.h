#ifndef CLIENT_H
#define CLIENT_H

#include <string>
#include <winsock2.h>
#include <ws2tcpip.h>

// الجزء الأول: تعريف كلاس Client والمتغيرات الداخلية
// الكلاس مسؤول عن إنشاء الاتصال بالسيرفر وإرسال واستقبال الرسائل.
class Client {

private:
    SOCKET clientSocket;
    std::string buffer;
    bool winsockInitialized;
    std::string lastError;

public:

    // الجزء الثاني: تعريف الدوال المستخدمة في الاتصال
    // هذه الدوال تسمح لباقي أجزاء البرنامج بالتعامل مع السيرفر.
    Client();
    ~Client();

    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    // timeoutMs bounds the TCP handshake so an unreachable or firewalled
    // server fails quickly instead of blocking for the Windows default (~21 s).
    bool connectToServer(const std::string& ip, int port, int timeoutMs = 5000);

    bool sendText(const std::string& line);

    bool receiveLine(std::string& out);

    void disconnect();

    // Human-readable reason for the last failed connectToServer() call.
    const std::string& lastErrorText() const;
};

#endif