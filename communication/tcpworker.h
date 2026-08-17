#ifndef TCPWORKER_H
#define TCPWORKER_H

#include<QObject>
#include<QByteArray>
#include<QTcpServer>
#include<QTcpSocket>

class TcpWorker :public QObject{
    Q_OBJECT
public:
    explicit TcpWorker(QObject *parent = nullptr);
    ~TcpWorker() override;

public slots:
    //开启服务
    void startServer(int port);
    //停止服务
    void stopServer();
    //向客户端发送数据
    void sendToClient(const QByteArray &data);


signals:
    //接受到数据
    void dataReceived(const QByteArray &data);
    //检测到连接
    void clientConnected(const QString &address);
    //检测到断开连接
    void clientDisconnected();
    //服务器开始监听成功（主窗口据此切换 启动/停止 按钮）
    void serverStarted();
    //服务器已停止
    void serverStopped();
    //检测到状态改变
    void statusChanged(const QString &msg);
    //检测到错误消息
    void errorOccurred(const QString &msg);


private slots:

    void onNewConnection();

    void onReadyRead();

    void onClientDisconnected();

private:
    QTcpServer *m_server = nullptr;
    QTcpSocket *m_clientSocket = nullptr;

};


#endif // TCPWORKER_H
