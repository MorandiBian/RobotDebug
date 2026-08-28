#ifndef CONNECTIONMANAGER_H
#define CONNECTIONMANAGER_H

#include"protocol/protocolparser.h"
#include"communication/serialworker.h"
#include"communication/tcpworker.h"
#include<QThread>
#include<QString>

class ConnectionManager : public QObject
{
    Q_OBJECT
public:
    explicit ConnectionManager(QObject *parent);
    ~ConnectionManager() override;

    //启动串口通信
    void startSerial(const QString& portName, int baudRate);
    //停止串口通信
    void stopSerial();

    //启动TCP通信
    void startTcpServer(int port);
    //停止TCP通信
    void stopTcpServer();

    //发送数据-->活跃连接（优先串口，后TCP）
    bool sendCommand(const QByteArray &data);


signals:
    //——以下 6 个信号是"主线程 → 子线程 worker"的请求通道 ——
    //connect 时用函数指针，槽名拼错会编译期报错（不会像 invokeMethod 那样静默失败）
    void requestSerialOpen(const QString &portName, int baudRate);
    void requestSerialClose();
    void requestSerialSend(const QByteArray &data);
    void requestTcpStart(int port);
    void requestTcpStop();
    void requestTcpSend(const QByteArray &data);

    //解析出一帧完整的数据，转发给MainWindow
    void dataFrameReady(quint8 cmd,QVector<float> channels);

    //原始字节数统计（诊断用，每次 SerialWorker/TcpWorker 收到数据时发射字节数）
    void rawDataReceived(int bytes);

    //日志消息
    void logMessage(const QString &msg,const QString &level);

    //串口已打开
    void serialOpened(const QString &port);

    //串口已关闭
    void serialClosed();

    //TCP客户端已连接
    void tcpClientConnected(const QString &addr);

    //TCP客户端断开
    void tcpClientDisconnected();

    //TCP服务器开始监听成功（主窗口据此切换按钮状态）
    void tcpServerStarted();

    //TCP服务器已停止
    void tcpServerStopped();

    //通信状态变化
    void statusChanged(const QString &msg);


private:
    // 两种传输各自维护拼帧状态，避免串口/TCP 字节流互相穿插。
    ProtocolParser *m_serialParser;
    ProtocolParser *m_tcpParser;

    //串口
    QThread *m_serialThread;
    SerialWorker *m_serialWorker;
    bool m_serialActive = false;
    QString m_serialPortName;   // 当前串口名（portOpened 时转发给 serialOpened）

    //TCP
    QThread *m_tcpThread;
    TcpWorker *m_tcpWorker;
    bool m_tcpActive = false;
};





#endif // CONNECTIONMANAGER_H
