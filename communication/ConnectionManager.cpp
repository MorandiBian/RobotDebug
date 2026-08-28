#include"communication/ConnectionManager.h"


ConnectionManager::ConnectionManager(QObject *parent)
    :QObject(parent)
{
    // 串口与 TCP 是两条独立字节流，必须分别拼帧。
    m_serialParser = new ProtocolParser(this);
    m_tcpParser = new ProtocolParser(this);
    auto connectParser = [this](ProtocolParser *parser, const QString &source) {
        connect(parser, &ProtocolParser::dataFrameReady,
                this, &ConnectionManager::dataFrameReady);
        connect(parser, &ProtocolParser::parseError,
                this, [this, source](const QString &msg) {
            emit logMessage(source + "协议解析失败: " + msg, "WARN");
        });
    };
    connectParser(m_serialParser, "串口");
    connectParser(m_tcpParser, "TCP");

    //串口线程
    m_serialThread = new QThread(this);
    m_serialWorker = new SerialWorker;
    m_serialWorker->moveToThread(m_serialThread);

    //线程结束时自动删除worker
    connect(m_serialThread,&QThread::finished,
            m_serialWorker,&QObject::deleteLater);

    //收到数据，喂给解析器
    connect(m_serialWorker,&SerialWorker::dataReceived,
            m_serialParser,&ProtocolParser::feedData);
    // 同时统计原始字节数（诊断 fps 波动用）
    connect(m_serialWorker,&SerialWorker::dataReceived,
            this,[this](const QByteArray &data){
        emit rawDataReceived(data.size());
    });

    //主线程的请求信号 → 子线程槽（AutoConnection 自动排队到子线程执行）
    connect(this,&ConnectionManager::requestSerialOpen,
            m_serialWorker,&SerialWorker::openPort);
    connect(this,&ConnectionManager::requestSerialClose,
            m_serialWorker,&SerialWorker::closePort);
    connect(this,&ConnectionManager::requestSerialSend,
            m_serialWorker,&SerialWorker::sendData);

    //状态或者错误转发
    connect(m_serialWorker,&SerialWorker::statusChanged,
            this,[this](const QString &msg){
                emit logMessage(msg,"INFO");
    });

    connect(m_serialWorker,&SerialWorker::errorOccurred,
            this,[this](const QString &msg){
        emit logMessage(msg,"ERROR");
    });
    connect(m_serialWorker,&SerialWorker::portOpened,
            this,[this](){
        m_serialActive = true;
        emit serialOpened(m_serialPortName);   // 转发给主窗口更新状态栏/按钮
    });

    connect(m_serialWorker,&SerialWorker::portClosed,
            this,[this](){
        m_serialActive = false;
        m_serialParser->reset();
        emit serialClosed();                   // 转发给主窗口恢复状态栏/按钮
    });

    m_serialThread->start();

    //TCP线程
    m_tcpThread = new QThread(this);
    m_tcpWorker = new TcpWorker;
    m_tcpWorker->moveToThread(m_tcpThread);

    connect(m_tcpThread,&QThread::finished,
            m_tcpWorker,&QObject::deleteLater);
    connect(m_tcpWorker, &TcpWorker::dataReceived,
            m_tcpParser, &ProtocolParser::feedData);

    connect(this,&ConnectionManager::requestTcpStart,
            m_tcpWorker,&TcpWorker::startServer);
    connect(this,&ConnectionManager::requestTcpStop,
            m_tcpWorker,&TcpWorker::stopServer);
    connect(this,&ConnectionManager::requestTcpSend,
            m_tcpWorker,&TcpWorker::sendToClient);

    connect(m_tcpWorker, &TcpWorker::statusChanged,
            this, [this](const QString &msg) {
                emit logMessage(msg, "INFO");
                emit statusChanged(msg);
            });
    connect(m_tcpWorker, &TcpWorker::serverStarted,
            this, &ConnectionManager::tcpServerStarted);
    connect(m_tcpWorker, &TcpWorker::serverStopped,
            this, [this]() {
                m_tcpActive = false;
                m_tcpParser->reset();
                emit tcpServerStopped();
            });
    connect(m_tcpWorker, &TcpWorker::errorOccurred,
            this, [this](const QString &msg) {
                emit logMessage(msg, "ERROR");
            });
    connect(m_tcpWorker, &TcpWorker::clientConnected,
            this, [this](const QString &addr) {
                m_tcpActive = true;
                emit tcpClientConnected(addr);
            });
    connect(m_tcpWorker, &TcpWorker::clientDisconnected,
            this, [this]() {
                m_tcpActive = false;
                m_tcpParser->reset();
                emit tcpClientDisconnected();
            });

    m_tcpThread->start();
}

ConnectionManager::~ConnectionManager()
{
    //停止工作线程
    stopSerial();
    stopTcpServer();

    m_serialThread->quit();
    if (!m_serialThread->wait(3000)) {
        qWarning("串口线程未能按时退出");
    }

    m_tcpThread->quit();
    if (!m_tcpThread->wait(3000)) {
        qWarning("TCP线程未能按时退出");
    }
}

void ConnectionManager::startSerial(const QString &portName, int baudRate)
{
    // 记录端口名，打开成功后 serialOpened 信号要带它（子线程回调时用）
    m_serialPortName = portName;
    // 发信号，槽函数在子线程执行（类型安全，拼错名编译期就报错）
    emit requestSerialOpen(portName, baudRate);
}

void ConnectionManager::stopSerial()
{
    emit requestSerialClose();
    m_serialActive = false;
}

void ConnectionManager::startTcpServer(int port)
{
    emit requestTcpStart(port);
}

void ConnectionManager::stopTcpServer()
{
    emit requestTcpStop();
    m_tcpActive = false;
}

bool ConnectionManager::sendCommand(const QByteArray &data)
{
    // 优先通过串口发送；串口不可用则尝试 TCP（与头文件注释"优先串口，后TCP"一致）。
    // 若两者都活跃只走串口，避免下位机收到重复指令。
    if (m_serialActive) {
        emit requestSerialSend(data);
        return true;
    } else if (m_tcpActive) {
        emit requestTcpSend(data);
        return true;
    } else {
        emit logMessage("无活跃连接，发送失败", "WARN");
        return false;
    }
}






















