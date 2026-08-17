#ifndef SERIALWORKER_H
#define SERIALWORKER_H

#include<QObject>
#include<QByteArray>
#include<QSerialPort>

class SerialWorker : public QObject
{
    Q_OBJECT

public:
    explicit SerialWorker(QObject *parent = nullptr);
    ~SerialWorker() override;

public slots:
    //打开串口
    void openPort(const QString &portName, int baudRate);

    //关闭串口
    void closePort();

    //发送数据
    void sendData(const QByteArray &data);

signals:
    //收到原始数据
    void dataReceived(const QByteArray &data);
    //状态变了
    void statusChanged(const QString &msg);
    //出错了
    void errorOccurred(const QString &msg);
    //成功打开
    void portOpened();
    //已关闭
    void portClosed();

private slots:
    void onReadyRead();

private:
    QSerialPort *m_serialPort = nullptr;
};




#endif // SERIALWORKER_H
