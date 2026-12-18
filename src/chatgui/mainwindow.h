#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QThread>
#include <memory>

#include "Client.h"
#include "SharedChat.h"
#include "SharedMemory.h"
#include "Synchronization.h"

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

    // Network mode (Person 4)
    std::unique_ptr<Client> client_;

    void startSharedMemory(const QString& role, const QString& name);
    void appendMessage(const QString& sender, const QString& text, bool mine);
    void startNetwork(const QString& name, const QString& ip, int port);
    void addLine(const QString& line);
    static QString localLanIp();
};
#endif // MAINWINDOW_H
