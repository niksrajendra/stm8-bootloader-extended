#include "mainwindow.h"
#include "uartsettingsdialog.h"
#include <QMenuBar>
#include <QMenu>
#include <QApplication>
#include <QAction>
#include <QPushButton>
#include <QVBoxLayout>
#include <QFileDialog>
#include <QStatusBar>
#include <QDebug>
#include <QFile>
#include <QElapsedTimer>
#include <QThread>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), m_serialPort(nullptr)
{
    // 1. Properly set up the Menu Bar using the window's built-in instance
    QMenuBar *menu = this->menuBar();
    QMenu *fileMenu = new QMenu("&File", this);
    QMenu *settingMenu = new QMenu("&Setting", this);
    QMenu *aboutMenu = new QMenu("&About", this);

    QAction *quitAction = new QAction("&Quit", this);
    QAction *uartSetting = new QAction("&UART setting", this);
    QAction *aboutAction = new QAction("&About", this);
    connect(quitAction, &QAction::triggered, qApp, &QApplication::quit);
    fileMenu->addAction(quitAction);
    settingMenu->addAction(uartSetting);
    aboutMenu->addAction(aboutAction);

    menu->addMenu(fileMenu);
    menu->addMenu(settingMenu);
    menu->addMenu(aboutMenu);

    // 2. Create the central container widget
    QWidget *centralWidget = new QWidget(this);
    QVBoxLayout *layout = new QVBoxLayout(centralWidget);

    // 3. Create and add child widgets to layout
    QPushButton *fileButton = new QPushButton("Choose Firmware File...", centralWidget);
    QPushButton *button1 = new QPushButton("Connect", centralWidget);
    QPushButton *button2 = new QPushButton("Flash", centralWidget);
    QPushButton *button3 = new QPushButton("Disconnect", centralWidget);

    layout->addWidget(fileButton);
    layout->addWidget(button1);
    layout->addWidget(button2);
    layout->addWidget(button3);

    // NEW: Initialize and style the diagnostic Log Window
    m_logWindow = new QPlainTextEdit(centralWidget);
    m_logWindow->setReadOnly(true); // Prevents the user from typing inside it

    // Style it to look like a terminal window
    m_logWindow->setStyleSheet(
        "QPlainTextEdit {"
        "   background-color: #1e1e1e;" // Dark charcoal background
        "   color: #00ff00;"            // Classic terminal green text
        "   font-family: 'Courier New', monospace;"
        "   font-size: 11pt;"
        "}"
        );

    // Add a placeholder indicator text
    m_logWindow->appendPlainText("[SYSTEM LOG INITIALIZED]");

    // Add the log window directly to the main vertical layout stretch
    layout->addWidget(m_logWindow);

    // 4. Handle the file chooser click event using a Lambda function
    connect(fileButton, &QPushButton::clicked, this, [this]() {
        this->m_firmwarePath = QFileDialog::getOpenFileName(
            this,
            "Select STM8 Hex/Bin File",
            "",
            "Hex Files (*.hex);;Binary Files (*.bin);;All Files (*)",
            nullptr,
            QFileDialog::DontUseNativeDialog
            );

        if (!this->m_firmwarePath.isEmpty()) {
            qDebug() << "Successfully tracked firmware file:" << this->m_firmwarePath;
        }
    });

    // 5. Connect the UART settings click event (CLEANED DUPES)
    connect(uartSetting, &QAction::triggered, this, [this]() {
        UartSettingsDialog dialog(this);
        if (dialog.exec() == QDialog::Accepted) {
            UartSettings config = dialog.getSettings();

            if (config.portName.isEmpty()) return;

            QString parityText = "None";
            if (config.parity == QSerialPort::EvenParity) parityText = "Even";
            else if (config.parity == QSerialPort::OddParity) parityText = "Odd";

            QString statusMsg = QString("Port: %1 | Baud: %2 | Bits: %3 | Stop: %4 | Parity: %5")
                                    .arg(config.portName)
                                    .arg(config.baudRate)
                                    .arg(config.dataBits == QSerialPort::Data8 ? "8" : QString::number(config.dataBits))
                                    .arg(config.stopBits == QSerialPort::OneStop ? "1" : "2")
                                    .arg(parityText);

            m_statusLabel->setText(statusMsg);
            this->m_uartConfig = config;
        }
    });

    // Map Flash button to executeBootloader
    connect(button2, &QPushButton::clicked, this, &MainWindow::executeBootloader);

    this->setCentralWidget(centralWidget);

    // Initialize the permanent label widget at the bottom right
    m_statusLabel = new QLabel("UART: Not Configured", this);
    this->statusBar()->addPermanentWidget(m_statusLabel);
}

quint8 MainWindow::crc8Update(quint8 data, quint8 crc) {
    crc ^= data;
    for (int i = 0; i < 8; ++i) {
        if (crc & 0x80) {
            crc = (crc << 1) ^ 0x07;
        } else {
            crc <<= 1;
        }
    }
    return crc & 0xFF;
}

quint8 MainWindow::calculateFileCrc(const QString &filePath, int blockSize) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) return 0;

    quint8 crc = 0x0;
    while (!file.atEnd()) {
        QByteArray chunk = file.read(blockSize);
        if (chunk.size() < blockSize) {
            chunk.append(QByteArray(blockSize - chunk.size(), (char)0xFF));
        }
        for (char byte : chunk) {
            crc = crc8Update(static_cast<quint8>(byte), crc);
        }
    }
    return crc;
}

void MainWindow::executeBootloader() {
    if (m_firmwarePath.isEmpty()) {
        this->statusBar()->showMessage("Error: No firmware file selected.");
        return;
    }
    if (m_uartConfig.portName.isEmpty()) {
        this->statusBar()->showMessage("Error: UART interface not configured.");
        return;
    }

    QFile file(m_firmwarePath);
    if (!file.open(QIODevice::ReadOnly)) {
        m_logWindow->appendPlainText("ERROR: Failed to open firmware file.");
        return;
    }

    // ==========================================
    // FIXED: Move port allocation to the TOP
    // ==========================================
    if (!m_serialPort) {
        m_serialPort = new QSerialPort(this);
    }

    m_serialPort->setPortName(m_uartConfig.portName);
    m_serialPort->setBaudRate(m_uartConfig.baudRate);
    m_serialPort->setDataBits(m_uartConfig.dataBits);
    m_serialPort->setStopBits(m_uartConfig.stopBits);
    m_serialPort->setParity(m_uartConfig.parity);

    if (!m_serialPort->isOpen() && !m_serialPort->open(QIODevice::ReadWrite)) {
        m_logWindow->appendPlainText("ERROR: Failed to open port: " + m_serialPort->errorString());
        file.close();
        return;
    }

    m_logWindow->appendPlainText("\n--- Starting Flashing Sequence ---");
    this->statusBar()->showMessage("Resetting STM8 target hardware...");

    // Now this call is completely safe from crashing!
    m_serialPort->setDataTerminalReady(true);
    QThread::msleep(100);
    m_serialPort->setDataTerminalReady(false);

    // Give the STM8 ample time to finish resetting and outputting hardware noise
    QThread::msleep(300);

    // Read and completely discard the initial hardware startup bytes (0x00 0x80... noise)
    if (m_serialPort->bytesAvailable() > 0) {
        QByteArray startupNoise = m_serialPort->readAll();
        m_logWindow->appendPlainText(QString("Discarded startup hardware noise: %1")
                                         .arg(QString(startupNoise.toHex(' ').toUpper())));
    }

    m_serialPort->clear(QSerialPort::Input);

    auto readResponse = [this](int expectedBytes, int timeoutMs) {
        QByteArray response;
        QElapsedTimer timer;
        timer.start();

        while (response.size() < expectedBytes) {
            const int remainingMs = timeoutMs - static_cast<int>(timer.elapsed());
            if (remainingMs <= 0) {
                break;
            }

            if (m_serialPort->bytesAvailable() == 0) {
                m_serialPort->waitForReadyRead(remainingMs < 100 ? remainingMs : 100);
            }
            if (m_serialPort->bytesAvailable() > 0) {
                response.append(m_serialPort->read(expectedBytes - response.size()));
            }
        }
        return response;
    };
    auto sendBytes = [this](const QByteArray &bytes) {
        if (m_serialPort->write(bytes) != bytes.size()) {
            return false;
        }
        return m_serialPort->flush();
    };
    auto reportFailure = [this, &file](const QString &message) {
        m_logWindow->appendPlainText(message);
        this->statusBar()->showMessage(message);
        m_serialPort->close();
        file.close();
    };

    if (!sendBytes(QByteArray::fromHex("deadbefe"))) {
        reportFailure("ERROR: Failed to send bootloader info request.");
        return;
    }

    const QByteArray infoResponse = readResponse(5, 500);
    if (!infoResponse.isEmpty() &&
        (infoResponse.size() != 5 || infoResponse.left(4) != QByteArray("boot", 4))) {
        reportFailure(QString("ERROR: Invalid or missing bootloader info response: %1")
                          .arg(QString(infoResponse.toHex(' ').toUpper())));
        return;
    }

    const int blockSize = infoResponse.isEmpty() ? 64 : static_cast<quint8>(infoResponse.at(4));
    if (blockSize != 64 && blockSize != 128) {
        reportFailure(QString("ERROR: Unsupported bootloader block size: %1").arg(blockSize));
        return;
    }
    m_logWindow->appendPlainText(infoResponse.isEmpty()
                                     ? "Target did not support block-size discovery; using legacy 64-byte blocks."
                                     : QString("Target reports %1-byte blocks.").arg(blockSize));

    const qint64 fileSize = file.size();
    if (fileSize <= 0) {
        reportFailure("ERROR: Firmware file is empty.");
        return;
    }

    const qint64 totalChunks64 = (fileSize + blockSize - 1) / blockSize;
    if (totalChunks64 > 255) {
        reportFailure("ERROR: Firmware requires more than 255 blocks.");
        return;
    }
    const int totalChunks = static_cast<int>(totalChunks64);
    const quint8 fileCrc = calculateFileCrc(m_firmwarePath, blockSize);

    QByteArray request;
    request.append(QByteArray::fromHex("deadbeef"));
    request.append(static_cast<char>(totalChunks));
    request.append(static_cast<char>(fileCrc));
    request.append(static_cast<char>(fileCrc));

    m_logWindow->appendPlainText(QString("TX -> Transfer metadata: %1").arg(QString(request.toHex(' ').toUpper())));
    if (!sendBytes(request)) {
        reportFailure("ERROR: Failed to send transfer metadata.");
        return;
    }

    const QByteArray bootResponse = readResponse(4, 2000);
    if (bootResponse != QByteArray("boot", 4)) {
        reportFailure(QString("ERROR: Invalid bootloader start response: %1")
                          .arg(QString(bootResponse.toHex(' ').toUpper())));
        return;
    }

    const QByteArray expectedAck = QByteArray::fromHex("aabb");
    const QByteArray expectedNack = QByteArray::fromHex("dead");
    this->statusBar()->showMessage("Streaming firmware blocks...");

    for (int currentChunk = 0; currentChunk < totalChunks; ++currentChunk) {
        QByteArray chunk = file.read(blockSize);
        if (chunk.size() < blockSize) {
            chunk.append(QByteArray(blockSize - chunk.size(), static_cast<char>(0xFF)));
        }

        if (!sendBytes(chunk)) {
            reportFailure(QString("ERROR: Failed to send block %1.").arg(currentChunk + 1));
            return;
        }

        const QByteArray blockAck = readResponse(2, 2000);
        if (blockAck != expectedAck) {
            reportFailure(blockAck == expectedNack
                              ? QString("ERROR: Target rejected block %1.").arg(currentChunk + 1)
                              : QString("ERROR: Timeout or invalid response for block %1.")
                                    .arg(currentChunk + 1));
            return;
        }

        // Log the exact raw payload block bytes sent down the wire
        m_logWindow->appendPlainText(QString("TX -> Block %1/%2 Raw Bytes:\n%3")
                                         .arg(currentChunk + 1)
                                         .arg(totalChunks)
                                         .arg(QString(chunk.toHex(' ').toUpper())));

        QApplication::processEvents();
        QThread::msleep(100);
    }

    m_logWindow->appendPlainText("Transmission complete. Awaiting final MCU validation check...");
    this->statusBar()->showMessage("Verifying final CRC check validation...");

    const QByteArray finalAck = readResponse(2, 2000);
    m_logWindow->appendPlainText(QString("RX <- Final Verification Code (Raw Hex): %1")
                                     .arg(QString(finalAck.toHex(' ').toUpper())));
    if (finalAck == expectedAck) {
        m_logWindow->appendPlainText("RESULT: SUCCESS! [ACK Received (AA BB)] -> Firmware flashed and verified.");
        this->statusBar()->showMessage("Firmware Flash Successful!");
    } else if (finalAck == expectedNack) {
        m_logWindow->appendPlainText("RESULT: FAILED! [NACK Received (DE AD)] -> CRC Checksum Mismatch.");
        this->statusBar()->showMessage("Flash Failed: CRC Checksum Mismatch.");
    } else {
        m_logWindow->appendPlainText("RESULT: FAILED! Invalid or missing final validation response.");
        this->statusBar()->showMessage("Flash Failed: Invalid hardware validation.");
    }

    m_serialPort->close();
    file.close();
}

MainWindow::~MainWindow() = default;
