#include"communication/tcpworker.h"


TcpWorker::TcpWorker(QObject *parent)
    :QObject(parent)
{
}

TcpWorker::~TcpWorker()
{
    // 只做资源清理，不发信号（析构时发射信号不安全）
    if (m_clientSocket) {
        delete m_clientSocket;
        m_clientSocket = nullptr;
    }
    if (m_server) {
        delete m_server;
        m_server = nullptr;
    }
}

void TcpWorker::startServer(int port)
{
    if(m_server){
        stopServer();
    }

    m_server = new QTcpServer(this);
    connect(m_server,&QTcpServer::newConnection,
            this,&TcpWorker::onNewConnection);
    if(m_server->listen(QHostAddress::Any,port)){
        emit statusChanged("TCP服务器已在端口" + QString::number(port) + "监听");
        emit serverStarted();
    }else{
        emit errorOccurred("TCP监听失败" + m_server->errorString());
        delete m_server;
        m_server = nullptr;
    }
}

void TcpWorker::stopServer()
{
    //先让客户端断开连接
    if(m_clientSocket){
        QTcpSocket *sock = m_clientSocket;
        m_clientSocket = nullptr;
        disconnect(sock, nullptr, this, nullptr);
        sock->abort();
        delete sock;
        emit clientDisconnected();
    }

    //然后关闭服务器
    if(m_server){
        m_server->close();
        delete m_server;
        m_server = nullptr;
        emit statusChanged("TCP服务器已停止");
        emit serverStopped();
    }

}

void TcpWorker::sendToClient(const QByteArray &data)
{
    if(m_clientSocket && m_clientSocket->state() == QAbstractSocket::ConnectedState){
        const qint64 queued = m_clientSocket->write(data);
        if (queued != data.size()) {
            emit errorOccurred("TCP发送失败：" + m_clientSocket->errorString());
        } else {
            m_clientSocket->flush();
        }
    }else{
        emit errorOccurred("无客户端连接，发送失败");
    }
}

void TcpWorker::onNewConnection()
{
    //使用但链接模式，如果已经有客户端连接，那么则拒绝
    if(m_clientSocket){
        QTcpSocket *rejected = m_server->nextPendingConnection();
        rejected->disconnectFromHost();
        rejected->deleteLater();
        emit statusChanged("已有客户端连接，拒绝新请求");
        return;
    }

    m_clientSocket = m_server->nextPendingConnection();
    connect(m_clientSocket,&QTcpSocket::readyRead,
            this,&TcpWorker::onReadyRead);
    connect(m_clientSocket,&QTcpSocket::disconnected,
            this,&TcpWorker::onClientDisconnected);

    QString addr = m_clientSocket->peerAddress().toString();
    emit clientConnected(addr);
    emit statusChanged("客户端已连接："+addr);
}

void TcpWorker::onReadyRead()
{
    QByteArray data = m_clientSocket->readAll();
    emit dataReceived(data);
}

void TcpWorker::onClientDisconnected()
{
    emit clientDisconnected();
    emit statusChanged("客户端已断开");
    if(m_clientSocket){
        m_clientSocket->deleteLater();
        m_clientSocket = nullptr;
    }
}













