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

public:

    // الجزء الثاني: تعريف الدوال المستخدمة في الاتصال
    // هذه الدوال تسمح لباقي أجزاء البرنامج بالتعامل مع السيرفر.
    Client();
    ~Client();

    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    bool connectToServer(const std::string& ip, int port);

    bool sendText(const std::string& line);

    bool receiveLine(std::string& out);

    void disconnect();
};

#endif