#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QTimer>
#include <QMessageBox>
#include <QLineEdit>
#include <QPushButton>
#include <QHostAddress>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    ui->stackedWidget->setCurrentWidget(ui->page);
    ui->modelLabel->setText("Dummy Mode");

    // Open Chat button
    connect(ui->openChatButton, &QPushButton::clicked, this, [this]() {

        QString name = ui->nameInput->text().trimmed();

        if (!ui->sharedMemoryRadio->isChecked() &&
            !ui->networkRadio->isChecked()) {

            QMessageBox::warning(
                this, "Missing Selection",
                "Please select Shared Memory or Network."
                );
            return;
        }

        QString mode;

        // Shared Memory mode
        if (ui->sharedMemoryRadio->isChecked()) {

            QString role = ui->roleCombo->currentText().trimmed();

            if (role != "A" && role != "B") {
                QMessageBox::warning(
                    this, "Invalid Role",
                    "Please select role A or B."
                    );
                return;
            }

            mode = "Shared Memory - Person " + role;
        }

        // Network mode
        else {

            if (name.isEmpty()) {
                QMessageBox::warning(
                    this, "Missing Name",
                    "Please enter your name."
                    );
                return;
            }

            QString ip = ui->ipInput->text().trimmed();
            QString portText = ui->portInput->text().trimmed();

            QHostAddress address;

            if (!address.setAddress(ip)) {
                QMessageBox::warning(
                    this, "Invalid IP",
                    "Please enter a valid server IP address."
                    );
                return;
            }

            bool ok;
            int port = portText.toInt(&ok);

            if (!ok || port < 1 || port > 65535) {
                QMessageBox::warning(
                    this, "Invalid Port",
                    "Please enter a port between 1 and 65535."
                    );
                return;
            }

            mode = "Network - " + name;
        }

        ui->modelLabel->setText("Dummy Mode | " + mode);

        ui->stackedWidget->setCurrentWidget(ui->page_2);
    });


    // Send message
    auto sendMessage = [this]() {

        QString message = ui->messageInput->text().trimmed();

        if (message.isEmpty()) {
            return;
        }

        ui->messageList->addItem("Me: " + message);

        ui->messageInput->clear();

        QString replyName = "Other";

        if (ui->sharedMemoryRadio->isChecked()) {

            QString role = ui->roleCombo->currentText().trimmed();

            if (role == "A") {
                replyName = "Person B";
            }
            else {
                replyName = "Person A";
            }
        }

        QTimer::singleShot(1000, this, [this, replyName]() {

            ui->messageList->addItem(
                replyName + " (dummy): Message received!"
                );

        });
    };

    // Send button
    connect(ui->sendButton, &QPushButton::clicked,
            this, sendMessage);

    // Send message using Enter
    connect(ui->messageInput, &QLineEdit::returnPressed,
            this, sendMessage);
}

MainWindow::~MainWindow()
{
    delete ui;
}