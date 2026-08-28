#include"communication/serialworker.h"


SerialWorker::SerialWorker(QObject *parent)
    :QObject(parent)
{
}

SerialWorker::~SerialWorker()
{
    // 只做资源清理，不发信号（析构时发射信号不安全）
    if (m_serialPort) {
        m_serialPort->close();
        delete m_serialPort;
        m_serialPort = nullptr;
    }
}

void SerialWorker::openPort(const QString &portName, int baudRate)
{
    //如果已经打开了，就先关闭
    if(m_serialPort){
        m_serialPort->close();
        delete m_serialPort;
        m_serialPort = nullptr;
    }

    //打开串口，定参
    m_serialPort = new QSerialPort(portName, this);
    m_serialPort->setBaudRate(baudRate);
    m_serialPort->setDataBits(QSerialPort::Data8);
    m_serialPort->setParity(QSerialPort::NoParity);
    m_serialPort->setStopBits(QSerialPort::OneStop);
    m_serialPort->setFlowControl(QSerialPort::NoFlowControl);

    if(m_serialPort->open(QIODevice::ReadWrite)){
        connect(m_serialPort,&QSerialPort::readyRead,
                this,&SerialWorker::onReadyRead);
        emit portOpened();
        emit statusChanged("串口 " + portName + " 已打开，波特率 " + QString::number(baudRate));
    }else{
        emit errorOccurred("无法打开串口 "+portName+"："+m_serialPort->errorString());
        delete m_serialPort;
        m_serialPort = nullptr;
    }
}

void SerialWorker::closePort()
{
    if(m_serialPort){
        m_serialPort->close();
        delete m_serialPort;
        m_serialPort = nullptr;
        emit portClosed();
        emit statusChanged("串口已关闭");
    }
}

void SerialWorker::sendData(const QByteArray &data)
{
    if(m_serialPort&&m_serialPort->isOpen()){
        const qint64 queued = m_serialPort->write(data);
        if (queued != data.size()) {
            emit errorOccurred("串口发送失败：" + m_serialPort->errorString());
        } else {
            m_serialPort->flush();
        }
    }else{
        emit errorOccurred("串口未打开，发送失败");
    }
}

void SerialWorker::onReadyRead()
{
    QByteArray data = m_serialPort->readAll();
    emit dataReceived(data);
}




















