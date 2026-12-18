#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QHostAddress>
#include <QLabel>
#include <QLineEdit>
#include <QVBoxLayout>
#include <QWidget>
#include <QListWidget>
#include <QListWidgetItem>
#include <QNetworkInterface>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QThread>
#include <cstdio>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    ui->stackedWidget->setCurrentWidget(ui->page);
    ui->modelLabel->setText("Disconnected");

    // Show only the fields the selected mode needs, and pre-fill the
    // Server Ip field with this machine's LAN address in Network mode.
    auto updateModeFields = [this]() {
        const bool network = ui->networkRadio->isChecked();
        ui->label_4->setVisible(network);   // "Server Ip" label
        ui->ipInput->setVisible(network);
        ui->label_5->setVisible(network);   // "Port" label
        ui->portInput->setVisible(network);
        ui->label_3->setVisible(!network);  // "Choose Role" label
        ui->roleCombo->setVisible(!network);
        if (network && ui->ipInput->text().trimmed().isEmpty()) {
            ui->ipInput->setText(localLanIp());
        }
    };
    connect(ui->sharedMemoryRadio, &QRadioButton::toggled, this, updateModeFields);
    connect(ui->networkRadio, &QRadioButton::toggled, this, updateModeFields);
    updateModeFields();

    connect(this, &MainWindow::messageReceived, this, [this](const QString& line) {
        // Network lines arrive as "Name: text"; split to color own vs other.
        const int sep = line.indexOf(": ");
        if (sep > 0) {
            appendMessage(line.left(sep), line.mid(sep + 2), line.left(sep) == myName_);
        } else {
            appendMessage(line, QString(), false);
        }
    });
    connect(this, &MainWindow::incomingMessage, this, [this](const QString& sender, const QString& text) {
        appendMessage(sender, text, false);
    });
    connect(this, &MainWindow::connectionFailed, this, [this](const QString& why) {
        QMessageBox::warning(this, "Connection failed", why);
    });

    // Open Chat button
    connect(ui->openChatButton, &QPushButton::clicked, this, [this]() {
        QString name = ui->nameInput->text().trimmed();

        if (!ui->sharedMemoryRadio->isChecked() &&
            !ui->networkRadio->isChecked()) {
            QMessageBox::warning(this, "Missing Selection",
                                 "Please select Shared Memory or Network.");
            return;
        }

        QString mode;

        // Shared Memory mode (Person 1 memory + Person 2 synchronization)
        if (ui->sharedMemoryRadio->isChecked()) {
            QString role = ui->roleCombo->currentText().trimmed();
            if (role != "A" && role != "B") {
                QMessageBox::warning(this, "Invalid Role",
                                     "Please select role A or B.");
                return;
            }
            if (name.isEmpty()) {
                QMessageBox::warning(this, "Missing Name",
                                     "Please enter your name.");
                return;
            }
            startSharedMemory(role, name);
            mode = "Shared Memory | " + myName_ + " (role " + role + ")";
        }
        // Network mode (Person 4 client talks to Person 3 server)
        else {
            if (name.isEmpty()) {
                QMessageBox::warning(this, "Missing Name",
                                     "Please enter your name.");
                return;
            }
            QString ip = ui->ipInput->text().trimmed();
            QString portText = ui->portInput->text().trimmed();

            QHostAddress address;
            if (!address.setAddress(ip)) {
                QMessageBox::warning(this, "Invalid IP",
                                     "Please enter a valid server IP address.");
                return;
            }
            bool ok;
            int port = portText.toInt(&ok);
            if (!ok || port < 1 || port > 65535) {
                QMessageBox::warning(this, "Invalid Port",
                                     "Please enter a port between 1 and 65535.");
                return;
            }
            startNetwork(name, ip, port);
            mode = "Network | " + name + " | " + ip + ":" + QString::number(port);
        }

        ui->modelLabel->setText(mode);
        ui->stackedWidget->setCurrentWidget(ui->page_2);
        ui->messageInput->setFocus();
    });

    // Send message
    auto sendMessage = [this]() {
        QString message = ui->messageInput->text().trimmed();
        if (message.isEmpty()) {
            return;
        }

        bool sent = false;
        if (mode_ == SharedMemMode) {
            ChatMessage msg{};
            msg.seq = 0;
            std::snprintf(msg.sender, sizeof(msg.sender), "%s",
                          myName_.toUtf8().constData());
            std::snprintf(msg.text, sizeof(msg.text), "%s",
                          message.toUtf8().constData());
            sent = sync_.send(msg, endpoint_);
        } else if (mode_ == Network && client_) {
            sent = client_->sendText((myName_ + ": " + message).toStdString());
        }

        if (!sent) {
            QMessageBox::warning(this, "Send failed",
                                 "The message could not be sent. Check the connection.");
            return;
        }
        appendMessage(myName_, message, true);
        ui->messageInput->clear();
    };

    connect(ui->sendButton, &QPushButton::clicked, this, sendMessage);
    connect(ui->messageInput, &QLineEdit::returnPressed, this, sendMessage);
}

void MainWindow::startSharedMemory(const QString& role, const QString& name)
{
    mode_ = SharedMemMode;
    endpoint_ = (role == "A") ? Endpoint::A : Endpoint::B;
    myName_ = name.isEmpty() ? ("Person " + role) : name;
    peerName_ = (role == "A") ? "Person B" : "Person A";

    if (!sharedMemory_.init() || !sync_.init(sharedMemory_.state())) {
        emit connectionFailed("Could not open the shared memory. "
                              "Start the other copy first, or restart both.");
        mode_ = None;
        return;
    }

    stopReceiver_ = false;
    receiverThread_ = QThread::create([this]() {
        while (!stopReceiver_) {
            ChatMessage incoming{};
            if (sync_.receiveTimeout(incoming, endpoint_, 200)) {
                const QString from = incoming.sender[0] ? QString(incoming.sender) : peerName_;
                emit incomingMessage(from, QString(incoming.text));
            }
        }
    });
    receiverThread_->start();
}

void MainWindow::startNetwork(const QString& name, const QString& ip, int port)
{
    mode_ = Network;
    myName_ = name;

    // If the server is not running yet (typical on the server PC), start
    // the bundled socket_server.exe next to chatgui.exe. The connect below
    // will simply fail with a clear message if no server is reachable.
    const QString serverExe = QCoreApplication::applicationDirPath() + "/socket_server.exe";
    if (QFileInfo::exists(serverExe)) {
        auto* server = new QProcess(this);
        server->setProgram(serverExe);
        server->start();
    }

    client_ = std::make_unique<Client>();

    if (!client_->connectToServer(ip.toStdString(), port)) {
        emit connectionFailed("Could not connect to " + ip + ":" + QString::number(port) +
                              ". Is the server running on that PC?");
        mode_ = None;
        client_.reset();
        return;
    }

    Client* raw = client_.get();
    receiverThread_ = QThread::create([this, raw]() {
        std::string line;
        while (raw->receiveLine(line)) {
            emit messageReceived(QString::fromStdString(line));
        }
        if (!stopReceiver_) {
            emit connectionFailed("Connection to the server was lost.");
        }
    });
    receiverThread_->start();
}

void MainWindow::addLine(const QString& line)
{
    ui->messageList->addItem(line);
}

void MainWindow::appendMessage(const QString& sender, const QString& text, bool mine)
{
    auto* item = new QListWidgetItem();
    // Own messages: light blue tint. Other side: dark gray. Sender name is
    // bold, with "(you)" appended for own messages so the sides are obvious.
    auto* widget = new QWidget();
    auto* layout = new QVBoxLayout(widget);
    layout->setContentsMargins(10, 6, 10, 6);
    layout->setSpacing(2);
    widget->setStyleSheet(mine
        ? "background-color: #dbeafe; border-radius: 8px;"
        : "background-color: #374151; border-radius: 8px;");
    auto* nameLabel = new QLabel(mine ? (sender + " (you)") : sender, widget);
    nameLabel->setStyleSheet(mine ? "font-weight: bold; color: #1e40af; background: transparent;"
                                  : "font-weight: bold; color: #e5e7eb; background: transparent;");
    auto* textLabel = new QLabel(text, widget);
    textLabel->setWordWrap(true);
    textLabel->setStyleSheet(mine ? "color: #1e3a8a; background: transparent;"
                                  : "color: #f3f4f6; background: transparent;");
    layout->addWidget(nameLabel);
    layout->addWidget(textLabel);
    // Size the item from the widget BEFORE adding it, and let the list
    // respect per-item heights (Adjust mode) — otherwise rows collapse.
    ui->messageList->setResizeMode(QListView::Adjust);
    widget->setMinimumHeight(nameLabel->sizeHint().height()
                             + textLabel->sizeHint().height() + 16);
    const int rowH = widget->minimumHeight() + 4;
    item->setSizeHint(QSize(ui->messageList->viewport()->width(), rowH));
    ui->messageList->addItem(item);
    ui->messageList->setItemWidget(item, widget);
    ui->messageList->scrollToBottom();
}

QString MainWindow::localLanIp()
{
    // First non-loopback IPv4 address of this machine (no ipconfig needed).
    for (const QNetworkInterface& iface : QNetworkInterface::allInterfaces()) {
        if (!(iface.flags() & QNetworkInterface::IsUp) || (iface.flags() & QNetworkInterface::IsLoopBack)) {
            continue;
        }
        for (const QNetworkAddressEntry& entry : iface.addressEntries()) {
            const QHostAddress addr = entry.ip();
            if (addr.protocol() == QAbstractSocket::IPv4Protocol && !addr.isLoopback()) {
                return addr.toString();
            }
        }
    }
    return "127.0.0.1";
}

MainWindow::~MainWindow()
{
    stopReceiver_ = true;
    if (client_) {
        client_->disconnect(); // wakes the blocked receiveLine
    }
    if (receiverThread_) {
        receiverThread_->wait();
        delete receiverThread_;
    }
    sync_.cleanup();
    sharedMemory_.cleanup();
    delete ui;
}
