#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QStringList>
#include <QThread>
#include <memory>

#include "Client.h"
#include "SharedChat.h"
#include "SharedMemory.h"
#include "Synchronization.h"

class QProcess;

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

signals:
    void messageReceived(const QString& line);
    void incomingMessage(const QString& sender, const QString& text);
    void connectionFailed(const QString& why);

private:
    Ui::MainWindow *ui;

    enum Mode { None, SharedMemMode, Network };
    Mode mode_ = None;
    Endpoint endpoint_ = Endpoint::A;
    QString myName_ = "Me";
    QString peerName_; // display name of the other user in shared-memory mode

    // Shared memory mode (Person 1 + Person 2)
    SharedMemory sharedMemory_;
    Synchronization sync_;
    QThread* receiverThread_ = nullptr;
    volatile bool stopReceiver_ = false;

    // Network mode (Person 3 server + Person 4 client)
    std::unique_ptr<Client> client_;
    QProcess* serverProcess_ = nullptr; // socket_server.exe started by the Host
    QString serverLog_;                 // raw server output, for error messages
    QString serverLineBuf_;             // partial line while parsing server output
    int serverClients_ = 0;             // clients currently accepted by the server
    bool hosting_ = false;              // true: Host role, false: Client role
    QString hostIp_;                    // Host address shown in the header
    int hostPort_ = 0;

    void startSharedMemory(const QString& role, const QString& name);
    void appendMessage(const QString& sender, const QString& text, bool mine);
    bool startNetworkHost(const QString& name, int port);
    bool startNetworkClient(const QString& name, const QString& ip, int port);
    void startNetworkReceiver();
    void updateNetworkFields();
    void refreshHostInfo();
    void updateHeaderStatus();
    void addLine(const QString& line);
    static QStringList localLanIps();
    static bool firewallAllowsTcpPort(quint16 port, const QString& exePath);
    static bool addFirewallRule(quint16 port, QString* error);
};
#endif // MAINWINDOW_H
