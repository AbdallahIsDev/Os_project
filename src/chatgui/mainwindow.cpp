#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <objbase.h>
#include <oleauto.h>
#include <initguid.h>
#include <netfw.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <shellapi.h>

#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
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
#include <QRegularExpression>
#include <QThread>
#include <algorithm>
#include <cstdio>

namespace {

// True when a firewall port list such as "5000", "5000-5020" or "80,5000"
// covers the given port.
bool portListContains(const QString& portList, quint16 port)
{
    const QStringList parts = portList.split(',', Qt::SkipEmptyParts);
    for (const QString& raw : parts) {
        const QString part = raw.trimmed();
        const int dash = part.indexOf('-');
        bool okLo = false;
        bool okHi = false;
        int lo = 0;
        int hi = 0;
        if (dash < 0) {
            lo = part.toInt(&okLo);
            hi = lo;
            okHi = okLo;
        } else {
            lo = part.left(dash).toInt(&okLo);
            hi = part.mid(dash + 1).toInt(&okHi);
        }
        if (okLo && okHi && port >= lo && port <= hi)
            return true;
    }
    return false;
}

QString normalizedPath(const QString& path)
{
    return QDir::fromNativeSeparators(path).toLower();
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    ui->stackedWidget->setCurrentWidget(ui->page);
    ui->modelLabel->setText("Disconnected");

    // Show only the fields the selected mode needs. In Network mode the user
    // first picks what this PC is: the Host (runs socket_server.exe) or a
    // Client (joins the Host PC by IP).
    connect(ui->sharedMemoryRadio, &QRadioButton::toggled, this, [this]() { updateNetworkFields(); });
    connect(ui->networkRadio, &QRadioButton::toggled, this, [this]() { updateNetworkFields(); });
    connect(ui->netRoleCombo, &QComboBox::currentIndexChanged, this, [this]() { updateNetworkFields(); });
    connect(ui->portInput, &QLineEdit::textChanged, this, [this]() {
        if (ui->networkRadio->isChecked() && ui->netRoleCombo->currentIndex() == 1)
            refreshHostInfo();
    });
    connect(ui->firewallButton, &QPushButton::clicked, this, [this]() {
        bool ok = false;
        const int port = ui->portInput->text().trimmed().toInt(&ok);
        if (!ok || port < 1 || port > 65535) {
            QMessageBox::warning(this, "Invalid Port", "Please enter a port between 1 and 65535.");
            return;
        }
        QString error;
        if (!addFirewallRule(static_cast<quint16>(port), &error)) {
            QMessageBox::warning(this, "Firewall rule not added", error);
        }
        refreshHostInfo();
    });
    updateNetworkFields();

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
            ui->modelLabel->setText("Shared Memory | " + myName_ + " (role " + role + ")");
        }
        // Network mode (Person 3 server + Person 4 client)
        else {
            if (name.isEmpty()) {
                QMessageBox::warning(this, "Missing Name",
                                     "Please enter your name.");
                return;
            }
            bool ok = false;
            const int port = ui->portInput->text().trimmed().toInt(&ok);
            if (!ok || port < 1 || port > 65535) {
                QMessageBox::warning(this, "Invalid Port",
                                     "Please enter a port between 1 and 65535.");
                return;
            }

            const int role = ui->netRoleCombo->currentIndex();
            if (role == 0) {
                QMessageBox::warning(this, "Missing Network Role",
                                     "Choose what this PC is:\n"
                                     "Host on the PC that runs the server, "
                                     "Client on the other PC.");
                return;
            }

            if (role == 1) {
                // Host: this PC runs the server and the GUI joins it over loopback.
                const QString serverExe = QCoreApplication::applicationDirPath() + "/socket_server.exe";
                if (!firewallAllowsTcpPort(static_cast<quint16>(port), serverExe)) {
                    const auto answer = QMessageBox::question(this, "Windows Firewall",
                        QString("Windows Firewall is not allowing incoming connections on TCP port %1 "
                                "on this PC.\nThe other PC will not be able to connect until it is allowed."
                                "\n\nAdd the firewall rule now? (Windows will ask for administrator permission.)")
                            .arg(port),
                        QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
                    if (answer == QMessageBox::Yes) {
                        QString fwError;
                        if (!addFirewallRule(static_cast<quint16>(port), &fwError)) {
                            QMessageBox::warning(this, "Firewall rule not added",
                                fwError + "\n\nYou can still continue: allow socket_server.exe when "
                                "Windows asks, or allow TCP port " + QString::number(port) +
                                " in Windows Firewall manually.");
                        }
                    }
                }
                if (!startNetworkHost(name, port))
                    return;
            } else {
                // Client: join the server that runs on the Host PC.
                const QString ip = ui->ipInput->text().trimmed();
                QHostAddress address;
                if (!address.setAddress(ip) ||
                    address.protocol() != QAbstractSocket::IPv4Protocol) {
                    QMessageBox::warning(this, "Invalid IP",
                                         "Enter the Host PC's IPv4 address (for example 192.168.1.20).");
                    return;
                }
                if (!startNetworkClient(name, ip, port))
                    return;
            }
            updateHeaderStatus();
        }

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

// Show/hide the start-screen fields for the selected mode and network role.
void MainWindow::updateNetworkFields()
{
    const bool network = ui->networkRadio->isChecked();
    const int role = ui->netRoleCombo->currentIndex(); // 0 none, 1 Host, 2 Client
    const bool host = network && role == 1;
    const bool client = network && role == 2;

    ui->label_3->setVisible(!network);          // "Choose Role"
    ui->roleCombo->setVisible(!network);
    ui->netRoleCombo->setVisible(network);
    ui->label_4->setVisible(client);            // "Host IP"
    ui->ipInput->setVisible(client);
    ui->label_5->setVisible(network);           // "Port"
    ui->portInput->setVisible(network);
    ui->hostInfoLabel->setVisible(host);
    ui->firewallButton->setVisible(host);
    ui->netHintLabel->setVisible(network);

    if (!network)
        return;

    ui->label_4->setText("Host IP");
    if (host) {
        refreshHostInfo();
        ui->netHintLabel->setText("On the other PC: choose Network, pick Client, and enter this IP and port.");
    } else if (client) {
        ui->netHintLabel->setText("Enter the IP shown on the Host PC. Both PCs must be on the same Wi-Fi/LAN.");
    } else {
        ui->netHintLabel->setText("Host = the PC that runs the server. Client = the other PC that joins it.");
    }
}

// Host info line: this PC's real LAN address + firewall state.
void MainWindow::refreshHostInfo()
{
    const QStringList ips = localLanIps();
    bool ok = false;
    const int typedPort = ui->portInput->text().trimmed().toInt(&ok);
    const int port = (ok && typedPort >= 1 && typedPort <= 65535) ? typedPort : 5000;

    if (ips.isEmpty()) {
        ui->hostInfoLabel->setText("This PC's IP: not found - connect to Wi-Fi/LAN first");
        ui->hostInfoLabel->setToolTip(QString());
    } else {
        ui->hostInfoLabel->setText("This PC's IP: " + ips.first() + ":" + QString::number(port));
        ui->hostInfoLabel->setToolTip("All LAN addresses on this PC:\n" + ips.join("\n"));
    }

    const QString serverExe = QCoreApplication::applicationDirPath() + "/socket_server.exe";
    const bool allowed = firewallAllowsTcpPort(static_cast<quint16>(port), serverExe);
    ui->firewallButton->setEnabled(!allowed);
    ui->firewallButton->setText(allowed ? "Firewall: allowed" : "Allow in Firewall");
}

// Header line on the chat page; the Host also shows whether the other PC joined.
void MainWindow::updateHeaderStatus()
{
    if (mode_ != Network)
        return;
    const QString where = hostIp_ + ":" + QString::number(hostPort_);
    if (!hosting_) {
        ui->modelLabel->setText("Network | Client | " + where);
        return;
    }
    // serverClients_ counts every connected client, including this GUI itself.
    const int peers = serverClients_ > 1 ? serverClients_ - 1 : 0;
    ui->modelLabel->setText("Network | Host | " + where +
                            (peers > 0 ? QString(" | %1 other user connected").arg(peers)
                                       : QString(" | waiting for the other PC to join")));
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

// Host role: start Person 3's server on this PC and join it as a local client.
bool MainWindow::startNetworkHost(const QString& name, int port)
{
    const QString serverExe = QCoreApplication::applicationDirPath() + "/socket_server.exe";
    if (!QFileInfo::exists(serverExe)) {
        QMessageBox::warning(this, "Server missing",
                             "socket_server.exe was not found next to chatgui.exe.\n"
                             "Keep both files in the same folder.");
        return false;
    }

    mode_ = Network;
    hosting_ = true;
    myName_ = name;
    hostPort_ = port;
    const QStringList ips = localLanIps();
    hostIp_ = ips.isEmpty() ? QString("127.0.0.1") : ips.first();
    serverLog_.clear();
    serverLineBuf_.clear();
    serverClients_ = 0;

    serverProcess_ = new QProcess(this);
    serverProcess_->setProgram(serverExe);
    serverProcess_->setProcessChannelMode(QProcess::MergedChannels);
    connect(serverProcess_, &QProcess::readyReadStandardOutput, this, [this]() {
        const QString chunk = QString::fromLocal8Bit(serverProcess_->readAllStandardOutput());
        serverLog_ += chunk;
        if (serverLog_.size() > 4000)
            serverLog_ = serverLog_.right(4000);
        serverLineBuf_ += chunk;
        int nl;
        while ((nl = serverLineBuf_.indexOf('\n')) >= 0) {
            const QString line = serverLineBuf_.left(nl).trimmed();
            serverLineBuf_.remove(0, nl + 1);
            if (line == "Client connected.") {
                ++serverClients_;
                updateHeaderStatus();
            } else if (line == "Client disconnected.") {
                if (serverClients_ > 0)
                    --serverClients_;
                updateHeaderStatus();
            }
        }
    });
    serverProcess_->start();

    // The GUI joins through 127.0.0.1 (loopback, never blocked by the firewall).
    // Retry briefly: the freshly spawned server needs a moment before listening.
    client_ = std::make_unique<Client>();
    bool connected = false;
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 5000) {
        if (client_->connectToServer("127.0.0.1", port, 400)) {
            connected = true;
            break;
        }
        if (serverProcess_->state() == QProcess::NotRunning)
            break;
        QThread::msleep(100);
    }
    if (!connected && serverProcess_->state() == QProcess::NotRunning) {
        // A server from an earlier launch may already own the port; one last try.
        connected = client_->connectToServer("127.0.0.1", port, 400);
    }
    if (!connected) {
        QString why = "The chat server could not start on port " + QString::number(port) + ".";
        if (serverLog_.contains("bind failed", Qt::CaseInsensitive))
            why += "\nPort " + QString::number(port) + " is probably used by another program.";
        else if (serverProcess_->state() == QProcess::NotRunning)
            why += "\n" + serverLog_.trimmed();
        QMessageBox::warning(this, "Server failed", why);
        if (serverProcess_) {
            if (serverProcess_->state() != QProcess::NotRunning) {
                serverProcess_->kill();
                serverProcess_->waitForFinished(500);
            }
            serverProcess_->deleteLater();
            serverProcess_ = nullptr;
        }
        client_.reset();
        hosting_ = false;
        mode_ = None;
        return false;
    }

    stopReceiver_ = false;
    startNetworkReceiver();
    return true;
}

// Client role: connect to the server running on the Host PC.
bool MainWindow::startNetworkClient(const QString& name, const QString& ip, int port)
{
    mode_ = Network;
    hosting_ = false;
    myName_ = name;
    hostIp_ = ip;
    hostPort_ = port;

    client_ = std::make_unique<Client>();
    if (!client_->connectToServer(ip.toStdString(), port, 5000)) {
        const QString reason = QString::fromStdString(client_->lastErrorText());
        client_.reset();
        mode_ = None;
        QMessageBox::warning(this, "Connection failed",
            "Could not connect to " + ip + ":" + QString::number(port) +
            (reason.isEmpty() ? QString() : "\nReason: " + reason) + "\n\nCheck that:\n"
            "- the other PC chose Network > Host and has the chat window open,\n"
            "- the IP is the one shown on the Host PC,\n"
            "- both PCs are on the same Wi-Fi/LAN,\n"
            "- Windows Firewall on the Host PC allows TCP port " + QString::number(port) +
            " (the Host screen has an \"Allow in Firewall\" button).\n"
            "- if this PC is the one running the server, choose Host instead of Client.");
        return false;
    }

    stopReceiver_ = false;
    startNetworkReceiver();
    return true;
}

void MainWindow::startNetworkReceiver()
{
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

// IPv4 addresses another PC on the same LAN can reach, best first.
// The first entry is the address of the adapter Windows uses for its default
// route; virtual adapters (Hyper-V, WSL, VirtualBox, VPN/Tailscale...) are
// pushed to the back, and loopback / link-local (169.254.x.x) are left out.
QStringList MainWindow::localLanIps()
{
    struct Candidate {
        int score;
        int order;
        QString ip;
    };
    QList<Candidate> candidates;
    int order = 0;

    auto addCandidate = [&candidates, &order](const QString& ip, int score) {
        for (const Candidate& c : candidates) {
            if (c.ip == ip)
                return;
        }
        candidates.append({score, order++, ip});
    };

    const QRegularExpression virtualName(
        "vEthernet|Hyper-V|VirtualBox|VMware|WSL|Tailscale|ZeroTier|Docker|Loopback|"
        "Bluetooth|TAP-Windows|OpenVPN|WireGuard|NordLynx|Npcap",
        QRegularExpression::CaseInsensitiveOption);

    // 1) All non-loopback, non-link-local IPv4 addresses on running adapters.
    for (const QNetworkInterface& iface : QNetworkInterface::allInterfaces()) {
        const auto flags = iface.flags();
        if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning) ||
            (flags & QNetworkInterface::IsLoopBack))
            continue;
        const bool virtualAdapter = virtualName.match(iface.humanReadableName()).hasMatch() ||
                                    virtualName.match(iface.name()).hasMatch();
        for (const QNetworkAddressEntry& entry : iface.addressEntries()) {
            const QHostAddress addr = entry.ip();
            if (addr.protocol() != QAbstractSocket::IPv4Protocol)
                continue;
            const QString ip = addr.toString();
            if (ip.startsWith("127.") || ip.startsWith("169.254."))
                continue;
            int score = 0;
            bool isPrivate = ip.startsWith("192.168.") || ip.startsWith("10.");
            if (ip.startsWith("172.")) {
                const int second = ip.section('.', 1, 1).toInt();
                isPrivate = second >= 16 && second <= 31;
            }
            if (isPrivate)
                score += 3;
            else if (ip.startsWith("100."))
                score -= 1; // CGNAT / Tailscale range
            if (virtualAdapter)
                score -= 2;
            addCandidate(ip, score);
        }
    }

    // 2) The adapter of the default route gets the strongest boost: that is
    //    the interface the PC really uses to talk to the rest of the network.
    SOCKADDR_INET dest{};
    dest.si_family = AF_INET;
    dest.Ipv4.sin_addr.s_addr = htonl(0x08080808); // 8.8.8.8, nothing is sent
    MIB_IPFORWARD_ROW2 route{};
    SOCKADDR_INET source{};
    if (GetBestRoute2(nullptr, 0, nullptr, &dest, 0, &route, &source) == NO_ERROR &&
        source.si_family == AF_INET) {
        char text[INET_ADDRSTRLEN] = {0};
        if (InetNtopA(AF_INET, &source.Ipv4.sin_addr, text, sizeof(text))) {
            const QString best = QString::fromLatin1(text);
            for (Candidate& c : candidates) {
                if (c.ip == best)
                    c.score += 5;
            }
        }
    }

    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const Candidate& a, const Candidate& b) {
                         if (a.score != b.score)
                             return a.score > b.score;
                         return a.order < b.order;
                     });

    QStringList result;
    for (const Candidate& c : candidates)
        result << c.ip;
    return result;
}

// True when Windows Firewall already lets other PCs reach TCP `port` on this
// machine: either a rule for this exact socket_server.exe, or a port rule
// without a program restriction, active on the current network profile.
bool MainWindow::firewallAllowsTcpPort(quint16 port, const QString& exePath)
{
    const HRESULT initHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool uninit = SUCCEEDED(initHr);
    bool allowed = false;

    INetFwPolicy2* policy = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_NetFwPolicy2, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_INetFwPolicy2, reinterpret_cast<void**>(&policy))) &&
        policy) {
        LONG profiles = 0;
        policy->get_CurrentProfileTypes(&profiles);

        // Nothing is blocked when the firewall is off for every active profile.
        bool active = false;
        for (int bit = 1; bit <= 4; bit <<= 1) {
            if (!(profiles & bit))
                continue;
            VARIANT_BOOL enabled = VARIANT_FALSE;
            VARIANT_BOOL blockAll = VARIANT_FALSE;
            policy->get_FirewallEnabled(static_cast<NET_FW_PROFILE_TYPE2>(bit), &enabled);
            policy->get_BlockAllInboundTraffic(static_cast<NET_FW_PROFILE_TYPE2>(bit), &blockAll);
            if (enabled && !blockAll)
                active = true;
        }

        if (!active) {
            allowed = true;
        } else {
            const QString exeLower = normalizedPath(exePath);
            const LONG kProtocolAny = 256;
            INetFwRules* rules = nullptr;
            if (SUCCEEDED(policy->get_Rules(&rules)) && rules) {
                IUnknown* unknown = nullptr;
                if (SUCCEEDED(rules->get__NewEnum(&unknown)) && unknown) {
                    IEnumVARIANT* enumerator = nullptr;
                    if (SUCCEEDED(unknown->QueryInterface(
                                      IID_IEnumVARIANT,
                                      reinterpret_cast<void**>(&enumerator))) &&
                        enumerator) {
                        for (;;) {
                            VARIANT item;
                            VariantInit(&item);
                            ULONG fetched = 0;
                            const HRESULT next = enumerator->Next(1, &item, &fetched);
                            if (next != S_OK || fetched == 0) {
                                VariantClear(&item);
                                break;
                            }
                            if (item.vt == VT_DISPATCH && item.pdispVal) {
                                INetFwRule* rule = nullptr;
                                if (SUCCEEDED(item.pdispVal->QueryInterface(
                                                  IID_INetFwRule,
                                                  reinterpret_cast<void**>(&rule))) &&
                                    rule) {
                                    NET_FW_RULE_DIRECTION dir = NET_FW_RULE_DIR_MAX;
                                    VARIANT_BOOL enabled = VARIANT_FALSE;
                                    NET_FW_ACTION action = NET_FW_ACTION_MAX;
                                    LONG ruleProfiles = 0;
                                    LONG protocol = 0;
                                    rule->get_Direction(&dir);
                                    rule->get_Enabled(&enabled);
                                    rule->get_Action(&action);
                                    rule->get_Profiles(&ruleProfiles);
                                    rule->get_Protocol(&protocol);

                                    if (dir == NET_FW_RULE_DIR_IN && enabled &&
                                        action == NET_FW_ACTION_ALLOW &&
                                        (ruleProfiles & profiles)) {
                                        BSTR app = nullptr;
                                        BSTR localPorts = nullptr;
                                        rule->get_ApplicationName(&app);
                                        rule->get_LocalPorts(&localPorts);
                                        const QString appPath =
                                            app ? normalizedPath(QString::fromWCharArray(app, SysStringLen(app)))
                                                : QString();
                                        const QString ports =
                                            localPorts ? QString::fromWCharArray(localPorts, SysStringLen(localPorts))
                                                       : QString();
                                        if (app)
                                            SysFreeString(app);
                                        if (localPorts)
                                            SysFreeString(localPorts);

                                        if (!appPath.isEmpty()) {
                                            // Program rule: must be exactly our socket_server.exe.
                                            if (appPath == exeLower)
                                                allowed = true;
                                        } else if ((protocol == NET_FW_IP_PROTOCOL_TCP ||
                                                    protocol == kProtocolAny) &&
                                                   !ports.isEmpty() &&
                                                   portListContains(ports, port)) {
                                            // Port rule that is not tied to another program.
                                            allowed = true;
                                        }
                                    }
                                    rule->Release();
                                }
                            }
                            VariantClear(&item);
                            if (allowed)
                                break;
                        }
                        enumerator->Release();
                    }
                    unknown->Release();
                }
                rules->Release();
            }
        }
        policy->Release();
    }

    if (uninit)
        CoUninitialize();
    return allowed;
}

// Adds an inbound allow rule for TCP `port` on all profiles. Needs admin, so
// Windows shows a UAC prompt; the user can decline and continue anyway.
bool MainWindow::addFirewallRule(quint16 port, QString* error)
{
    const QString ruleName = QString("OS Chat Server (TCP %1)").arg(port);
    const QString args = QString("advfirewall firewall add rule name=\"%1\" dir=in action=allow "
                                 "protocol=TCP localport=%2 profile=any enable=yes")
                             .arg(ruleName)
                             .arg(port);

    std::wstring params = args.toStdWString();
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    sei.hwnd = nullptr; // the UAC prompt is shown by Windows, no owner window needed
    sei.lpVerb = L"runas";
    sei.lpFile = L"netsh.exe";
    sei.lpParameters = params.c_str();
    sei.nShow = SW_HIDE;

    if (!ShellExecuteExW(&sei)) {
        const DWORD err = GetLastError();
        if (error) {
            if (err == ERROR_CANCELLED)
                *error = "Administrator permission was declined, so the firewall rule was not added.";
            else
                *error = QString("Could not start netsh.exe (error %1).").arg(err);
        }
        return false;
    }

    DWORD exitCode = 1;
    if (sei.hProcess) {
        WaitForSingleObject(sei.hProcess, 15000);
        GetExitCodeProcess(sei.hProcess, &exitCode);
        CloseHandle(sei.hProcess);
    }
    if (exitCode != 0) {
        if (error)
            *error = QString("netsh.exe could not add the firewall rule (exit code %1).").arg(exitCode);
        return false;
    }
    return true;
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
        receiverThread_ = nullptr;
    }
    if (serverProcess_ && serverProcess_->state() != QProcess::NotRunning) {
        serverProcess_->kill();
        serverProcess_->waitForFinished(1000);
    }
    sync_.cleanup();
    sharedMemory_.cleanup();
    delete ui;
}
