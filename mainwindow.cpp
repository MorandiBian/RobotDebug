#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QAction>
#include <QInputDialog>
#include <QtMath>
#include <QRandomGenerator>
#include <QFile>
#include <QCoreApplication>
#include <QSerialPortInfo>
#include <QDateTime>
#include <QDir>
#include <QStandardPaths>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    // ===== 1. 加载 .ui 布局（自动创建所有控件） =====
    ui->setupUi(this);

    // Qt 6.11 的 uic 不再为 QStatusBar 的直接子控件生成 addWidget()，
    // 三个状态栏标签会全部重叠在 (0,0)。手动加入状态栏布局。
    ui->statusBar->addWidget(ui->statusSerial);
    ui->statusBar->addWidget(ui->statusTcp);
    ui->statusBar->addWidget(ui->statusFps);

    // 给 Splitter 分隔条染色 + 鼠标悬停高亮，让主区/日志分界更明显
    ui->vSplitter->setStyleSheet(
        "QSplitter::handle:vertical {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1,"
        "    stop:0 #B0B0B0, stop:0.5 #808080, stop:1 #B0B0B0);"
        "  border: 1px solid #606060;"
        "  border-radius: 2px;"
        "}"
        "QSplitter::handle:vertical:hover {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1,"
        "    stop:0 #4080C0, stop:0.5 #185FA5, stop:1 #4080C0);"
        "}"
    );
    ui->hSplitter->setStyleSheet(
        "QSplitter::handle:horizontal {"
        "  background: qlineargradient(x1:0, y1:0, x2:1, y2:0,"
        "    stop:0 #B0B0B0, stop:0.5 #808080, stop:1 #B0B0B0);"
        "  border: 1px solid #606060;"
        "  border-radius: 2px;"
        "}"
        "QSplitter::handle:horizontal:hover {"
        "  background: qlineargradient(x1:0, y1:0, x2:1, y2:0,"
        "    stop:0 #4080C0, stop:0.5 #185FA5, stop:1 #4080C0);"
        "}"
    );
    // 给实时图/PID 面板保留足够的初始高度，日志区仍可由用户拖动调整。
    ui->vSplitter->setStretchFactor(0, 3);
    ui->vSplitter->setStretchFactor(1, 1);
    ui->vSplitter->setSizes({650, 250});
    ui->hSplitter->setStretchFactor(0, 7);
    ui->hSplitter->setStretchFactor(1, 3);
    ui->hSplitter->setSizes({980, 420});

    // ===== 2. 获取 .ui 中提升的自定义控件（uic 已生成成员，直接取） =====
    m_waveform   = ui->waveformView;
    m_paramPanel = ui->parameterPanel;
    m_logPanel   = ui->logPanel;

    // ===== 3. 创建非 UI 组件（纯代码） =====
    m_commMgr    = new ConnectionManager(this);
    m_configMgr  = new ConfigManager(this);
    m_dataBuffer = new DataBuffer(5000, this);

    // ===== 4. 初始禁用"关闭/停止"按钮 =====
    ui->actSerialClose->setEnabled(false);
    ui->actTcpStop->setEnabled(false);

    // ===== 5. 连接信号槽 =====
    setupConnections();

    // ===== 6. 加载配置文件 =====
    // 用户配置写入系统可写配置目录，避免从只读发布目录启动时保存失败。
    const QString configDir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (!configDir.isEmpty() && QDir().mkpath(configDir)) {
        m_configPath = QDir(configDir).filePath("config.json");
    } else {
        m_configPath = QDir(QCoreApplication::applicationDirPath()).filePath("config.json");
    }

    QString loadPath;
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        m_configPath,                         // 用户上次保存的配置
        QDir::current().filePath("config.json"),
        appDir + "/config.json",             // 便携发布包
        appDir + "/../config.json",          // Qt Creator 构建目录
        appDir + "/../../config.json",
        appDir + "/../../../config.json",
    };
    for (const QString &candidate : candidates) {
        if (QFile::exists(candidate)) {
            loadPath = QDir::cleanPath(candidate);
            break;
        }
    }
    if (loadPath.isEmpty() || !m_configMgr->loadFromFile(loadPath)) {
        m_paramPanel->loadConfig(m_configMgr->config());
        m_logPanel->appendLog("未找到有效配置文件，已使用内置默认参数", LogPanel::WARN);
    }

    // ===== 7. 演示模式定时器 =====
    m_demoTimer = new QTimer(this);
    connect(m_demoTimer, &QTimer::timeout, this, &MainWindow::onDemoTick);

    // ===== 8. 帧率统计定时器 =====
    m_fpsTimer = new QTimer(this);
    connect(m_fpsTimer, &QTimer::timeout, this, &MainWindow::onFpsTimer);
    m_fpsTimer->start(1000);  // 每秒统计一次

    m_logPanel->appendLog("程序启动完成", LogPanel::INFO);
}

MainWindow::~MainWindow()
{
    if (m_demoTimer && m_demoTimer->isActive()) {
        m_demoTimer->stop();
    }
    delete ui;
}

// ============================
//  信号槽连接
// ============================

void MainWindow::setupConnections()
{
    // --- ConnectionManager → MainWindow ---
    connect(m_commMgr, &ConnectionManager::dataFrameReady,
            this, &MainWindow::onDataFrame);
    connect(m_commMgr, &ConnectionManager::logMessage,
            this, [this](const QString &msg, const QString &level) {
                m_logPanel->appendLog(msg, level);
            });
    // 诊断：统计每秒收到的原始字节数，用于区分"下位机没发"还是"Qt 处理慢"
    connect(m_commMgr, &ConnectionManager::rawDataReceived,
            this, [this](int bytes) {
                m_rxBytesThisSec += bytes;
            });

    // 串口状态变化 → 更新 UI
    connect(m_commMgr, &ConnectionManager::serialOpened,
            this, [this](const QString &port) {
                ui->actSerialOpen->setEnabled(false);
                ui->actSerialClose->setEnabled(true);
                ui->statusSerial->setText("串口: " + port + " 已连接");
                m_logPanel->appendLog("串口已打开: " + port, LogPanel::INFO);
                m_serialDiagActive = true;
                m_diagEnabled = m_serialDiagActive || m_tcpDiagActive;
            });
    connect(m_commMgr, &ConnectionManager::serialClosed,
            this, [this]() {
                ui->actSerialOpen->setEnabled(true);
                ui->actSerialClose->setEnabled(false);
                ui->statusSerial->setText("串口: 未连接");
                m_serialDiagActive = false;
                m_diagEnabled = m_serialDiagActive || m_tcpDiagActive;
            });

    // TCP 服务器监听状态 → 切换 启动/停止 按钮
    connect(m_commMgr, &ConnectionManager::tcpServerStarted,
            this, [this]() {
                ui->actTcpStart->setEnabled(false);
                ui->actTcpStop->setEnabled(true);
                ui->statusTcp->setText("TCP: 监听中（无客户端）");
            });
    connect(m_commMgr, &ConnectionManager::tcpServerStopped,
            this, [this]() {
                ui->actTcpStart->setEnabled(true);
                ui->actTcpStop->setEnabled(false);
                ui->statusTcp->setText("TCP: 未监听");
                m_tcpDiagActive = false;
                m_diagEnabled = m_serialDiagActive || m_tcpDiagActive;
            });

    // TCP 客户端连接/断开 → 只更新状态栏文本
    connect(m_commMgr, &ConnectionManager::tcpClientConnected,
            this, [this](const QString &addr) {
                ui->statusTcp->setText("TCP: " + addr);
                m_tcpDiagActive = true;
                m_diagEnabled = m_serialDiagActive || m_tcpDiagActive;
            });
    connect(m_commMgr, &ConnectionManager::tcpClientDisconnected,
            this, [this]() {
                ui->statusTcp->setText("TCP: 监听中（无客户端）");
                m_tcpDiagActive = false;
                m_diagEnabled = m_serialDiagActive || m_tcpDiagActive;
            });
    connect(m_commMgr, &ConnectionManager::statusChanged,
            this, [this](const QString &msg) {
                ui->statusTcp->setText("TCP: " + msg);
            });

    // --- ParameterPanel → MainWindow ---
    connect(m_paramPanel, &ParameterPanel::saveRequested,
            this, &MainWindow::onSaveConfig);
    connect(m_paramPanel, &ParameterPanel::sendRequested,
            this, &MainWindow::onSendConfig);

    // --- ConfigManager → ParameterPanel / LogPanel ---
    connect(m_configMgr, &ConfigManager::configLoaded,
            m_paramPanel, &ParameterPanel::loadConfig);
    connect(m_configMgr, &ConfigManager::errorOccurred,
            this, [this](const QString &msg) {
                m_logPanel->appendLog(msg, LogPanel::ERROR);
            });

    // --- 工具栏按钮（actions 在 .ui 中定义） ---
    connect(ui->actSerialOpen, &QAction::triggered, this, &MainWindow::onOpenSerial);
    connect(ui->actSerialClose, &QAction::triggered, this, &MainWindow::onCloseSerial);
    connect(ui->actTcpStart, &QAction::triggered, this, &MainWindow::onStartTcp);
    connect(ui->actTcpStop, &QAction::triggered, this, &MainWindow::onStopTcp);
    connect(ui->actDemo, &QAction::triggered, this, &MainWindow::onToggleDemo);
}

// ============================
//  数据通路
// ============================

void MainWindow::onDataFrame(quint8 cmd, QVector<float> channels)
{
    if (cmd == 0x01) {
        // 数据上报 → 推入缓冲 + 波形
        m_dataBuffer->append(channels);
        m_waveform->appendData(channels);
        m_fpsCounter++;
        m_lastFrameMs = QDateTime::currentMSecsSinceEpoch();

        // 偶尔打一条 DATA 日志，避免刷屏
        if (m_fpsCounter % 50 == 0) {
            QStringList parts;
            for (int i = 0; i < qMin(4, channels.size()); ++i) {
                parts.append(QString("CH%1=%2").arg(i + 1).arg(channels[i], 0, 'f', 3));
            }
            m_logPanel->appendLog(parts.join(" "), LogPanel::DATA);
        }
    } else if (cmd == 0x02) {
        // 参数应答
        m_logPanel->appendLog("下位机已确认参数更新", LogPanel::INFO);
    }
}

// ============================
//  配置操作
// ============================

void MainWindow::onSaveConfig(const RobotConfig &cfg)
{
    m_configMgr->setConfig(cfg);
    if (m_configMgr->saveToFile(m_configPath)) {
        m_logPanel->appendLog("配置已保存到 " + m_configPath, LogPanel::INFO);
    } else {
        m_logPanel->appendLog("配置保存失败！", LogPanel::ERROR);
    }
}

void MainWindow::onSendConfig(const RobotConfig &cfg)
{
    m_configMgr->setConfig(cfg);
    QByteArray cmd = m_configMgr->configToCommand();
    if (m_commMgr->sendCommand(cmd)) {
        m_logPanel->appendLog(
            QString("参数命令已提交发送（%1 字节）").arg(cmd.size()),
            LogPanel::INFO);
    }
}

// ============================
//  工具栏操作
// ============================

void MainWindow::onOpenSerial()
{
    // 列出系统当前可用的串口让用户选，避免手输错端口名（如 "abc"、"COM999"）。
    QStringList ports;
    for (const QSerialPortInfo &info : QSerialPortInfo::availablePorts()) {
        ports << info.portName();
    }
    if (ports.isEmpty()) {
        m_logPanel->appendLog("未检测到任何可用串口", LogPanel::ERROR);
        return;
    }

    QString port = QInputDialog::getItem(this, "打开串口",
                                        "选择串口:", ports, 0, false);
    if (port.isEmpty()) return;

    bool ok;
    int baud = QInputDialog::getInt(this, "波特率", "波特率:", 115200, 9600, 921600, 100, &ok);
    if (!ok) return;

    m_commMgr->startSerial(port, baud);
    m_logPanel->appendLog(QString("正在打开 %1 @ %2...").arg(port).arg(baud), LogPanel::INFO);
}

void MainWindow::onCloseSerial()
{
    m_commMgr->stopSerial();
    m_logPanel->appendLog("正在关闭串口...", LogPanel::INFO);
}

void MainWindow::onStartTcp()
{
    bool ok;
    int port = QInputDialog::getInt(this, "启动 TCP", "监听端口:", 9527, 1024, 65535, 1, &ok);
    if (!ok) return;

    m_commMgr->startTcpServer(port);
    m_logPanel->appendLog(QString("TCP 服务器正在端口 %1 启动...").arg(port), LogPanel::INFO);
}

void MainWindow::onStopTcp()
{
    m_commMgr->stopTcpServer();
    m_logPanel->appendLog("正在停止 TCP 服务器...", LogPanel::INFO);
}

void MainWindow::onToggleDemo()
{
    if (m_demoTimer->isActive()) {
        m_demoTimer->stop();
        ui->actDemo->setChecked(false);
        m_logPanel->appendLog("演示模式已停止", LogPanel::INFO);
    } else {
        m_demoTimer->start(20);  // 20ms = 50fps
        ui->actDemo->setChecked(true);
        m_logPanel->appendLog("演示模式已启动（50fps，生成模拟正弦波数据）", LogPanel::INFO);
    }
}

void MainWindow::onDemoTick()
{
    m_demoPhase += 0.1;
    QVector<float> data(8);
    for (int i = 0; i < 8; ++i) {
        data[i] = static_cast<float>(
            qSin(m_demoPhase + i * 0.5) * (i + 1) * 0.5
            + QRandomGenerator::global()->bounded(100) / 500.0
        );
    }
    m_dataBuffer->append(data);
    m_waveform->appendData(data);
    m_fpsCounter++;
}

// ============================
//  帧率统计
// ============================

void MainWindow::onFpsTimer()
{
    m_fpsCurrent = m_fpsCounter;
    m_fpsCounter = 0;
    ui->statusFps->setText(QString("帧率: %1 fps").arg(m_fpsCurrent));

    // === 诊断日志：定位 fps 波动是"下位机没发"还是"Qt 处理慢" ===
    // 只在串口/TCP 活跃时打印（避免演示模式刷屏）
    if (m_diagEnabled) {
        qint64 now = QDateTime::currentMSecsSinceEpoch();
        qint64 gap = (m_lastFrameMs > 0) ? (now - m_lastFrameMs) : -1;
        // 每帧 65 字节（2头+1cmd+2len+56data+1chk=62... 实际取决于 LEN）
        // 这里用实际收到的字节数判断下位机是否在发数据
        m_logPanel->appendLog(
            QString("诊断 fps=%1  收到字节=%2  距上帧=%3ms")
                .arg(m_fpsCurrent)
                .arg(m_rxBytesThisSec)
                .arg(gap),
            LogPanel::DEBUG);
    }
    m_rxBytesThisSec = 0;
}
