# 机器人数据监控一体机 — 完整代码参考

> **说明**：本文档记录项目早期开发阶段的完整代码方案，适合结合《02_逐个文件详解》理解实现过程。由于项目已持续迭代，当前接口、线程管理和边界处理以仓库源代码为准。
> **版本提示**：文中的 `CommunicationManager` 是早期名称，当前版本已更名为 `ConnectionManager`，并为串口和 TCP 分别维护独立协议解析器。
> **编码规范**：类名大驼峰、成员变量 `m_` 前缀、函数名小驼峰、信号名描述发生了什么。

---

## 文件 1：RobotDebug.pro

```qmake
QT       += core gui widgets serialport network printsupport

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++17

TARGET = RobotDebug
TEMPLATE = app

SOURCES += \
    main.cpp \
    mainwindow.cpp \
    protocol/protocolparser.cpp \
    communication/serialworker.cpp \
    communication/tcpworker.cpp \
    communication/communicationmanager.cpp \
    config/configmanager.cpp \
    ui/waveformview.cpp \
    ui/parameterpanel.cpp \
    ui/logpanel.cpp \
    data/databuffer.cpp \
    qcustomplot.cpp

HEADERS += \
    mainwindow.h \
    protocol/protocolparser.h \
    communication/serialworker.h \
    communication/tcpworker.h \
    communication/communicationmanager.h \
    config/configmanager.h \
    ui/waveformview.h \
    ui/parameterpanel.h \
    ui/logpanel.h \
    data/databuffer.h \
    qcustomplot.h

FORMS += \
    mainwindow.ui \
    ui/waveformview.ui \
    ui/parameterpanel.ui \
    ui/logpanel.ui

INCLUDEPATH += . protocol communication config ui data
```

---

## 文件 2：config.json

```json
{
    "position": {
        "kp": 1.0,
        "ki": 0.1,
        "kd": 0.01,
        "target": 0.0,
        "limit": 100.0
    },
    "velocity": {
        "kp": 0.5,
        "ki": 0.05,
        "kd": 0.0,
        "target": 0.0,
        "limit": 200.0
    },
    "current": {
        "kp": 2.0,
        "ki": 0.2,
        "kd": 0.02,
        "target": 0.0,
        "limit": 10.0
    }
}
```

---

## 文件 3：mainwindow.ui（Qt Designer 布局文件）

> **使用方式**：在 Qt Creator 中双击 `mainwindow.ui` → 进入设计模式 → 拖拽控件 + 提升自定义类。
> 也可以在文本模式下直接粘贴下面的 XML，Qt Creator 会自动识别。
> **这份 XML 就是"拖出来的结果"**：工具栏 5 个 Action、QSplitter 嵌套（垂直套水平）、
> 三个提升的自定义控件（WaveformView / ParameterPanel / LogPanel）、状态栏 3 个标签，全部定义在这里，
> 代码里一个布局都不写。拖拽步骤见《02_逐个文件详解》13.1 和附录C。

```xml
<?xml version="1.0" encoding="UTF-8"?>
<ui version="4.0">
 <class>MainWindow</class>
 <widget class="QMainWindow" name="MainWindow">
  <property name="geometry">
   <rect>
    <x>0</x>
    <y>0</y>
    <width>1400</width>
    <height>900</height>
   </rect>
  </property>
  <property name="windowTitle">
   <string>机器人数据监控与参数调节一体机 v1.0</string>
  </property>
  <property name="styleSheet">
   <string notr="true">QMainWindow { background-color: #1E1E1E; }</string>
  </property>

  <!-- ===== 工具栏 ===== -->
  <widget class="QToolBar" name="mainToolBar">
   <property name="movable"><bool>false</bool></property>
   <property name="styleSheet">
    <string>QToolBar { background: #333; border-bottom: 1px solid #555; spacing: 4px; padding: 2px; }</string>
   </property>
   <attribute name="toolBarArea"><enum>TopToolBarArea</enum></attribute>
   <attribute name="toolBarBreak"><bool>false</bool></attribute>
   <addaction name="actSerialOpen"/>
   <addaction name="actSerialClose"/>
   <addaction name="separator"/>
   <addaction name="actTcpStart"/>
   <addaction name="actTcpStop"/>
   <addaction name="separator"/>
   <addaction name="actDemo"/>
  </widget>

  <!-- ===== 状态栏（三个标签直接拖进状态栏） ===== -->
  <widget class="QStatusBar" name="statusBar">
   <property name="styleSheet">
    <string>QStatusBar { background: #2A2A2A; border-top: 1px solid #555; color: #CCC; }</string>
   </property>
   <widget class="QLabel" name="statusSerial">
    <property name="text"><string>串口: 未连接</string></property>
    <property name="styleSheet"><string>padding: 0 10px; color: #CCC;</string></property>
   </widget>
   <widget class="QLabel" name="statusTcp">
    <property name="text"><string>TCP: 未监听</string></property>
    <property name="styleSheet"><string>padding: 0 10px; color: #CCC;</string></property>
   </widget>
   <widget class="QLabel" name="statusFps">
    <property name="text"><string>帧率: 0 fps</string></property>
    <property name="styleSheet"><string>padding: 0 10px; color: #CCC;</string></property>
   </widget>
  </widget>

  <!-- ===== 中央区域 ===== -->
  <widget class="QWidget" name="centralWidget">
   <layout class="QVBoxLayout" name="centralLayout">
    <property name="spacing"><number>0</number></property>
    <property name="leftMargin"><number>0</number></property>
    <property name="topMargin"><number>0</number></property>
    <property name="rightMargin"><number>0</number></property>
    <property name="bottomMargin"><number>0</number></property>
    <item>
     <!-- 垂直分割：主区(上) / 日志(下) -->
     <widget class="QSplitter" name="vSplitter">
      <property name="orientation"><enum>Qt::Vertical</enum></property>
      <widget class="QSplitter" name="hSplitter">
       <property name="orientation"><enum>Qt::Horizontal</enum></property>
       <!-- 左侧：波形图（提升为 WaveformView） -->
       <widget class="WaveformView" name="waveformView">
        <property name="sizePolicy">
         <sizepolicy hsizetype="Expanding" vsizetype="Expanding">
          <horstretch>7</horstretch>
          <verstretch>0</verstretch>
         </sizepolicy>
        </property>
       </widget>
       <!-- 右侧：参数面板（提升为 ParameterPanel） -->
       <widget class="ParameterPanel" name="parameterPanel">
        <property name="sizePolicy">
         <sizepolicy hsizetype="Expanding" vsizetype="Expanding">
          <horstretch>3</horstretch>
          <verstretch>0</verstretch>
         </sizepolicy>
        </property>
       </widget>
      </widget>
      <!-- 底部：日志面板（提升为 LogPanel） -->
      <widget class="LogPanel" name="logPanel">
       <property name="sizePolicy">
        <sizepolicy hsizetype="Expanding" vsizetype="Expanding">
         <horstretch>0</horstretch>
         <verstretch>2</verstretch>
        </sizepolicy>
       </property>
      </widget>
     </widget>
    </item>
   </layout>
  </widget>

  <!-- ===== 工具栏 Action 定义 ===== -->
  <action name="actSerialOpen">
   <property name="text"><string>🔌 打开串口</string></property>
  </action>
  <action name="actSerialClose">
   <property name="text"><string>⏹ 关闭串口</string></property>
  </action>
  <action name="actTcpStart">
   <property name="text"><string>🌐 启动TCP</string></property>
  </action>
  <action name="actTcpStop">
   <property name="text"><string>⏹ 停止TCP</string></property>
  </action>
  <action name="actDemo">
   <property name="checkable"><bool>true</bool></property>
   <property name="text"><string>🎬 演示模式</string></property>
  </action>
 </widget>

 <!-- ===== 自定义控件提升声明 ===== -->
 <customwidgets>
  <customwidget>
   <class>WaveformView</class>
   <extends>QWidget</extends>
   <header>ui/waveformview.h</header>
  </customwidget>
  <customwidget>
   <class>ParameterPanel</class>
   <extends>QWidget</extends>
   <header>ui/parameterpanel.h</header>
  </customwidget>
  <customwidget>
   <class>LogPanel</class>
   <extends>QWidget</extends>
   <header>ui/logpanel.h</header>
  </customwidget>
 </customwidgets>

 <resources/>
 <connections/>
</ui>
```

> **关于控件提升**：在 Qt Designer 中，从控件箱拖一个普通 `QWidget` 到界面上 → 右键 → "提升为..." → 填写类名和头文件路径。这样 Designer 就能识别你的自定义控件。上面的 XML 已经帮你写好了，直接在 Designer 中打开就能看到效果。

---

## 文件 4：protocol/protocolparser.h

```cpp
#ifndef PROTOCOLPARSER_H
#define PROTOCOLPARSER_H

#include <QObject>
#include <QVector>
#include <QByteArray>

class ProtocolParser : public QObject
{
    Q_OBJECT
public:
    explicit ProtocolParser(QObject *parent = nullptr);

    /// 喂原始字节数据进来，内部自动拼帧、校验、解析
    void feedData(const QByteArray &data);

    /// 清空缓冲区（断开连接时调用）
    void reset();

signals:
    /// 解析出一帧完整数据
    /// @param cmd      命令字：0x01=数据上报, 0x02=参数应答
    /// @param channels 各通道的 float 值
    void dataFrameReady(quint8 cmd, QVector<float> channels);

    /// 解析过程中发现错误（校验失败、帧头异常等）
    void parseError(const QString &errorMsg);

private:
    QByteArray m_buffer;  // 拼帧缓冲区

    static const quint8 FRAME_HEAD1 = 0xAA;
    static const quint8 FRAME_HEAD2 = 0x55;

    /// 尝试从 m_buffer 中解析一帧
    /// @return true=解析了一帧（可能成功也可能失败），false=数据不够继续等
    bool tryParseFrame();

    /// 计算 XOR 校验和，范围 [from, to] 闭区间
    static quint8 calcChecksum(const QByteArray &data, int from, int to);
};

#endif // PROTOCOLPARSER_H
```

---

## 文件 5：protocol/protocolparser.cpp

```cpp
#include "protocolparser.h"
#include <QDebug>

ProtocolParser::ProtocolParser(QObject *parent)
    : QObject(parent)
{
}

void ProtocolParser::feedData(const QByteArray &data)
{
    m_buffer.append(data);
    while (tryParseFrame()) {
        // 一直解析到数据不够一帧为止
    }
}

void ProtocolParser::reset()
{
    m_buffer.clear();
}

bool ProtocolParser::tryParseFrame()
{
    // 1. 搜索帧头 0xAA 0x55
    int headIdx = -1;
    for (int i = 0; i < m_buffer.size() - 1; ++i) {
        if ((quint8)m_buffer[i] == FRAME_HEAD1 &&
            (quint8)m_buffer[i + 1] == FRAME_HEAD2) {
            headIdx = i;
            break;
        }
    }

    if (headIdx < 0) {
        // 没找到帧头，保留最后一个字节（它可能是 0xAA 的开头）
        if (m_buffer.size() > 1) {
            m_buffer.remove(0, m_buffer.size() - 1);
        }
        return false;
    }

    // 2. 丢弃帧头之前的垃圾数据
    if (headIdx > 0) {
        m_buffer.remove(0, headIdx);
        headIdx = 0;
    }

    // 3. 检查最小长度：帧头2 + CMD1 + LEN2 = 5
    if (m_buffer.size() < 5) {
        return false;  // 等更多数据
    }

    // 4. 读 CMD 和 LEN
    quint8 cmd = (quint8)m_buffer[2];
    quint16 len = (quint8)m_buffer[3] | ((quint8)m_buffer[4] << 8);

    // 5. 校验 LEN 合法性（最多 8 通道 × 4 字节 = 32）
    if (len > 32 || len % 4 != 0) {
        emit parseError(QString("帧长度异常: LEN=%1，跳过帧头").arg(len));
        m_buffer.remove(0, 2);  // 跳过 0xAA，继续搜索
        return true;
    }

    // 6. 检查是否收到完整帧：帧头2 + CMD1 + LEN2 + DATA + CHKSUM1
    int frameLen = 2 + 1 + 2 + len + 1;
    if (m_buffer.size() < frameLen) {
        return false;  // 等更多数据
    }

    // 7. 验证校验和
    int chkEnd = 2 + 1 + 2 + len - 1;  // CMD 到 DATA 末尾
    quint8 expected = calcChecksum(m_buffer, 2, chkEnd);
    quint8 received = (quint8)m_buffer[frameLen - 1];

    if (expected != received) {
        emit parseError(QString("校验失败: 期望0x%1, 收到0x%2")
                            .arg(expected, 2, 16, QChar('0'))
                            .arg(received, 2, 16, QChar('0')));
        m_buffer.remove(0, 2);  // 跳过 0xAA，继续搜索
        return true;
    }

    // 8. 解析 DATA 区
    int channelCount = len / 4;
    QVector<float> channels;
    channels.reserve(channelCount);

    const char *dataPtr = m_buffer.constData() + 5;  // 跳过帧头+CMD+LEN
    for (int i = 0; i < channelCount; ++i) {
        float value;
        memcpy(&value, dataPtr + i * 4, 4);
        channels.append(value);
    }

    // 9. 发出信号
    emit dataFrameReady(cmd, channels);

    // 10. 从缓冲区删除本帧
    m_buffer.remove(0, frameLen);
    return true;
}

quint8 ProtocolParser::calcChecksum(const QByteArray &data, int from, int to)
{
    quint8 chk = 0;
    for (int i = from; i <= to && i < data.size(); ++i) {
        chk ^= (quint8)data[i];
    }
    return chk;
}
```

---

## 文件 6a：data/databuffer.h

```cpp
#ifndef DATABUFFER_H
#define DATABUFFER_H

#include <QObject>
#include <QVector>
#include <QMutex>
#include <QDateTime>

/// 单个采样点的数据结构
struct DataPoint {
    qint64 timestamp;          // 毫秒时间戳
    QVector<float> channels;   // 各通道值
};

/// 线程安全的环形数据缓冲区
class DataBuffer : public QObject
{
    Q_OBJECT
public:
    explicit DataBuffer(int maxPoints = 5000, QObject *parent = nullptr);

    /// 追加一个数据点（线程安全）
    void append(const QVector<float> &channels);

    /// 取最近 n 个点（线程安全）
    QVector<DataPoint> getRecent(int n) const;

    /// 取全部数据点（线程安全）
    QVector<DataPoint> getAll() const;

    /// 当前缓冲的点数（线程安全）
    int count() const;

    /// 清空缓冲区（线程安全）
    void clear();

    /// 设置最大容量（线程安全）
    void setMaxPoints(int n);

private:
    QVector<DataPoint> m_buffer;
    int m_maxPoints;
    mutable QMutex m_mutex;
};

#endif // DATABUFFER_H
```

---

## 文件 6b：data/databuffer.cpp

```cpp
#include "databuffer.h"

DataBuffer::DataBuffer(int maxPoints, QObject *parent)
    : QObject(parent)
    , m_maxPoints(maxPoints)
{
}

void DataBuffer::append(const QVector<float> &channels)
{
    QMutexLocker locker(&m_mutex);

    DataPoint point;
    point.timestamp = QDateTime::currentMSecsSinceEpoch();
    point.channels = channels;
    m_buffer.append(point);

    // 环形缓冲区：超出容量则删除最旧的
    while (m_buffer.size() > m_maxPoints) {
        m_buffer.removeFirst();
    }
}

QVector<DataPoint> DataBuffer::getRecent(int n) const
{
    QMutexLocker locker(&m_mutex);

    QVector<DataPoint> result;
    int start = qMax(0, m_buffer.size() - n);
    for (int i = start; i < m_buffer.size(); ++i) {
        result.append(m_buffer[i]);
    }
    return result;
}

QVector<DataPoint> DataBuffer::getAll() const
{
    QMutexLocker locker(&m_mutex);
    return m_buffer;
}

int DataBuffer::count() const
{
    QMutexLocker locker(&m_mutex);
    return m_buffer.size();
}

void DataBuffer::clear()
{
    QMutexLocker locker(&m_mutex);
    m_buffer.clear();
}

void DataBuffer::setMaxPoints(int n)
{
    QMutexLocker locker(&m_mutex);
    m_maxPoints = n;
    while (m_buffer.size() > m_maxPoints) {
        m_buffer.removeFirst();
    }
}
```

---

## 文件 7a：communication/serialworker.h

```cpp
#ifndef SERIALWORKER_H
#define SERIALWORKER_H

#include <QObject>
#include <QByteArray>
#include <QSerialPort>

/// 串口通信工作类（活在子线程中）
class SerialWorker : public QObject
{
    Q_OBJECT
public:
    explicit SerialWorker(QObject *parent = nullptr);
    ~SerialWorker() override;

public slots:
    /// 打开串口（在子线程中执行）
    void openPort(const QString &portName, int baudRate);

    /// 关闭串口（在子线程中执行）
    void closePort();

    /// 发送数据（在子线程中执行）
    void sendData(const QByteArray &data);

signals:
    /// 收到原始数据
    void dataReceived(const QByteArray &data);

    /// 状态变化消息
    void statusChanged(const QString &msg);

    /// 错误消息
    void errorOccurred(const QString &msg);

    /// 串口已成功打开
    void portOpened();

    /// 串口已关闭
    void portClosed();

private slots:
    /// QSerialPort::readyRead 的槽（在子线程中执行）
    void onReadyRead();

private:
    QSerialPort *m_serialPort = nullptr;
};

#endif // SERIALWORKER_H
```

---

## 文件 7b：communication/serialworker.cpp

```cpp
#include "serialworker.h"

SerialWorker::SerialWorker(QObject *parent)
    : QObject(parent)
{
}

SerialWorker::~SerialWorker()
{
    closePort();
}

void SerialWorker::openPort(const QString &portName, int baudRate)
{
    // 如果已经打开了，先关闭
    if (m_serialPort) {
        m_serialPort->close();
        delete m_serialPort;
        m_serialPort = nullptr;
    }

    m_serialPort = new QSerialPort(portName);
    m_serialPort->setBaudRate(baudRate);
    m_serialPort->setDataBits(QSerialPort::Data8);
    m_serialPort->setParity(QSerialPort::NoParity);
    m_serialPort->setStopBits(QSerialPort::OneStop);
    m_serialPort->setFlowControl(QSerialPort::NoFlowControl);

    if (m_serialPort->open(QIODevice::ReadWrite)) {
        connect(m_serialPort, &QSerialPort::readyRead,
                this, &SerialWorker::onReadyRead);
        emit portOpened();
        emit statusChanged("串口 " + portName + " 已打开，波特率 " + QString::number(baudRate));
    } else {
        emit errorOccurred("无法打开串口 " + portName + ": " + m_serialPort->errorString());
        delete m_serialPort;
        m_serialPort = nullptr;
    }
}

void SerialWorker::closePort()
{
    if (m_serialPort) {
        m_serialPort->close();
        delete m_serialPort;
        m_serialPort = nullptr;
        emit portClosed();
        emit statusChanged("串口已关闭");
    }
}

void SerialWorker::sendData(const QByteArray &data)
{
    if (m_serialPort && m_serialPort->isOpen()) {
        m_serialPort->write(data);
        m_serialPort->flush();
    } else {
        emit errorOccurred("串口未打开，发送失败");
    }
}

void SerialWorker::onReadyRead()
{
    QByteArray data = m_serialPort->readAll();
    emit dataReceived(data);
}
```

---

## 文件 8a：communication/tcpworker.h

```cpp
#ifndef TCPWORKER_H
#define TCPWORKER_H

#include <QObject>
#include <QByteArray>
#include <QTcpServer>
#include <QTcpSocket>

/// TCP 服务端工作类（活在子线程中）
class TcpWorker : public QObject
{
    Q_OBJECT
public:
    explicit TcpWorker(QObject *parent = nullptr);
    ~TcpWorker() override;

public slots:
    /// 启动 TCP 服务器（在子线程中执行）
    void startServer(int port);

    /// 停止 TCP 服务器（在子线程中执行）
    void stopServer();

    /// 向已连接的客户端发送数据（在子线程中执行）
    void sendToClient(const QByteArray &data);

signals:
    /// 收到客户端发来的原始数据
    void dataReceived(const QByteArray &data);

    /// 有客户端连接
    void clientConnected(const QString &address);

    /// 客户端断开
    void clientDisconnected();

    /// 状态变化消息
    void statusChanged(const QString &msg);

    /// 错误消息
    void errorOccurred(const QString &msg);

private slots:
    /// QTcpServer::newConnection 的槽
    void onNewConnection();

    /// QTcpSocket::readyRead 的槽
    void onReadyRead();

    /// QTcpSocket::disconnected 的槽
    void onClientDisconnected();

private:
    QTcpServer *m_server = nullptr;
    QTcpSocket *m_clientSocket = nullptr;
};

#endif // TCPWORKER_H
```

---

## 文件 8b：communication/tcpworker.cpp

```cpp
#include "tcpworker.h"

TcpWorker::TcpWorker(QObject *parent)
    : QObject(parent)
{
}

TcpWorker::~TcpWorker()
{
    stopServer();
}

void TcpWorker::startServer(int port)
{
    if (m_server) {
        stopServer();
    }

    m_server = new QTcpServer();
    connect(m_server, &QTcpServer::newConnection,
            this, &TcpWorker::onNewConnection);

    if (m_server->listen(QHostAddress::Any, port)) {
        emit statusChanged("TCP 服务器已在端口 " + QString::number(port) + " 监听");
    } else {
        emit errorOccurred("TCP 监听失败: " + m_server->errorString());
        delete m_server;
        m_server = nullptr;
    }
}

void TcpWorker::stopServer()
{
    // 断开客户端
    if (m_clientSocket) {
        m_clientSocket->disconnectFromHost();
        if (m_clientSocket->state() != QAbstractSocket::UnconnectedState) {
            m_clientSocket->waitForDisconnected(1000);
        }
        m_clientSocket->deleteLater();
        m_clientSocket = nullptr;
    }

    // 关闭服务器
    if (m_server) {
        m_server->close();
        m_server->deleteLater();
        m_server = nullptr;
        emit statusChanged("TCP 服务器已停止");
    }
}

void TcpWorker::sendToClient(const QByteArray &data)
{
    if (m_clientSocket && m_clientSocket->state() == QAbstractSocket::ConnectedState) {
        m_clientSocket->write(data);
        m_clientSocket->flush();
    } else {
        emit errorOccurred("无客户端连接，发送失败");
    }
}

void TcpWorker::onNewConnection()
{
    // 单连接模式：如果已有客户端，拒绝新连接
    if (m_clientSocket) {
        QTcpSocket *rejected = m_server->nextPendingConnection();
        rejected->disconnectFromHost();
        rejected->deleteLater();
        emit statusChanged("已有客户端连接，拒绝新连接");
        return;
    }

    m_clientSocket = m_server->nextPendingConnection();
    connect(m_clientSocket, &QTcpSocket::readyRead,
            this, &TcpWorker::onReadyRead);
    connect(m_clientSocket, &QTcpSocket::disconnected,
            this, &TcpWorker::onClientDisconnected);

    QString addr = m_clientSocket->peerAddress().toString();
    emit clientConnected(addr);
    emit statusChanged("客户端已连接: " + addr);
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

    if (m_clientSocket) {
        m_clientSocket->deleteLater();
        m_clientSocket = nullptr;
    }
}
```

---

## 文件 9a：communication/communicationmanager.h

```cpp
#ifndef COMMUNICATIONMANAGER_H
#define COMMUNICATIONMANAGER_H

#include <QObject>
#include <QThread>
#include "protocol/protocolparser.h"
#include "communication/serialworker.h"
#include "communication/tcpworker.h"

/// 通信总管：管理串口/TCP 线程和协议解析器
class CommunicationManager : public QObject
{
    Q_OBJECT
public:
    explicit CommunicationManager(QObject *parent = nullptr);
    ~CommunicationManager() override;

    /// 启动串口通信
    void startSerial(const QString &portName, int baudRate);

    /// 停止串口通信
    void stopSerial();

    /// 启动 TCP 服务器
    void startTcpServer(int port);

    /// 停止 TCP 服务器
    void stopTcpServer();

    /// 向当前活跃的连接发送数据（优先串口，其次TCP）
    void sendCommand(const QByteArray &data);

signals:
    /// 解析出一帧完整数据，转发给 MainWindow
    void dataFrameReady(quint8 cmd, QVector<float> channels);

    /// 日志消息
    void logMessage(const QString &msg, const QString &level);

    /// 串口已打开
    void serialOpened(const QString &port);

    /// 串口已关闭
    void serialClosed();

    /// TCP 客户端已连接
    void tcpClientConnected(const QString &addr);

    /// TCP 客户端已断开
    void tcpClientDisconnected();

    /// 通信状态变化
    void statusChanged(const QString &msg);

private:
    // 协议解析器（主线程）
    ProtocolParser *m_parser;

    // 串口
    QThread *m_serialThread;
    SerialWorker *m_serialWorker;
    bool m_serialActive = false;

    // TCP
    QThread *m_tcpThread;
    TcpWorker *m_tcpWorker;
    bool m_tcpActive = false;
};

#endif // COMMUNICATIONMANAGER_H
```

---

## 文件 9b：communication/communicationmanager.cpp

```cpp
#include "communicationmanager.h"

CommunicationManager::CommunicationManager(QObject *parent)
    : QObject(parent)
{
    // ===== 协议解析器（在主线程） =====
    m_parser = new ProtocolParser(this);

    // 转发解析结果
    connect(m_parser, &ProtocolParser::dataFrameReady,
            this, &CommunicationManager::dataFrameReady);
    connect(m_parser, &ProtocolParser::parseError,
            this, [this](const QString &msg) {
                emit logMessage(msg, "WARN");
            });

    // ===== 串口线程 =====
    m_serialThread = new QThread(this);
    m_serialWorker = new SerialWorker;   // ⚠️ 不传 parent

    m_serialWorker->moveToThread(m_serialThread);

    // 线程结束时自动删除 worker
    connect(m_serialThread, &QThread::finished,
            m_serialWorker, &QObject::deleteLater);

    // 收到数据 → 喂给解析器
    connect(m_serialWorker, &SerialWorker::dataReceived,
            m_parser, &ProtocolParser::feedData);

    // 状态/错误转发
    connect(m_serialWorker, &SerialWorker::statusChanged,
            this, [this](const QString &msg) {
                emit logMessage(msg, "INFO");
                emit statusChanged(msg);
            });
    connect(m_serialWorker, &SerialWorker::errorOccurred,
            this, [this](const QString &msg) {
                emit logMessage(msg, "ERROR");
            });
    connect(m_serialWorker, &SerialWorker::portOpened,
            this, [this]() { m_serialActive = true; });
    connect(m_serialWorker, &SerialWorker::portClosed,
            this, [this]() { m_serialActive = false; });

    m_serialThread->start();

    // ===== TCP 线程 =====
    m_tcpThread = new QThread(this);
    m_tcpWorker = new TcpWorker;       // ⚠️ 不传 parent

    m_tcpWorker->moveToThread(m_tcpThread);

    connect(m_tcpThread, &QThread::finished,
            m_tcpWorker, &QObject::deleteLater);

    connect(m_tcpWorker, &TcpWorker::dataReceived,
            m_parser, &ProtocolParser::feedData);

    connect(m_tcpWorker, &TcpWorker::statusChanged,
            this, [this](const QString &msg) {
                emit logMessage(msg, "INFO");
                emit statusChanged(msg);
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
                emit tcpClientDisconnected();
            });

    m_tcpThread->start();
}

CommunicationManager::~CommunicationManager()
{
    // 停止工作线程
    stopSerial();
    stopTcpServer();

    m_serialThread->quit();
    m_serialThread->wait(3000);

    m_tcpThread->quit();
    m_tcpThread->wait(3000);
}

void CommunicationManager::startSerial(const QString &portName, int baudRate)
{
    QMetaObject::invokeMethod(m_serialWorker, "openPort",
                              Qt::QueuedConnection,
                              Q_ARG(QString, portName),
                              Q_ARG(int, baudRate));
}

void CommunicationManager::stopSerial()
{
    QMetaObject::invokeMethod(m_serialWorker, "closePort",
                              Qt::QueuedConnection);
    m_serialActive = false;
}

void CommunicationManager::startTcpServer(int port)
{
    QMetaObject::invokeMethod(m_tcpWorker, "startServer",
                              Qt::QueuedConnection,
                              Q_ARG(int, port));
}

void CommunicationManager::stopTcpServer()
{
    QMetaObject::invokeMethod(m_tcpWorker, "stopServer",
                              Qt::QueuedConnection);
    m_tcpActive = false;
}

void CommunicationManager::sendCommand(const QByteArray &data)
{
    // 优先通过串口发送
    if (m_serialActive) {
        QMetaObject::invokeMethod(m_serialWorker, "sendData",
                                  Qt::QueuedConnection,
                                  Q_ARG(QByteArray, data));
    }
    // TCP 也发送
    if (m_tcpActive) {
        QMetaObject::invokeMethod(m_tcpWorker, "sendToClient",
                                  Qt::QueuedConnection,
                                  Q_ARG(QByteArray, data));
    }
    if (!m_serialActive && !m_tcpActive) {
        emit logMessage("无活跃连接，发送失败", "WARN");
    }
}
```

---

## 文件 10a：ui/waveformview.ui（Qt Designer 布局文件）

> 内容就一个控件：空白 QWidget **提升为 QCustomPlot**。
> **实际操作**：新建 Qt Designer Form（模板选 Widget）→ 拖一个 Widget →
> 右键"提升为…"（类名 `QCustomPlot`，头文件 `qcustomplot.h`）→ F2 改名 `plot` →
> 右键空白 → 栅格布局。以下 XML 是拖出来的结果，也可直接粘贴到文本模式。

```xml
<?xml version="1.0" encoding="UTF-8"?>
<ui version="4.0">
 <class>WaveformView</class>
 <widget class="QWidget" name="WaveformView">
  <property name="geometry">
   <rect>
    <x>0</x>
    <y>0</y>
    <width>800</width>
    <height>480</height>
   </rect>
  </property>
  <layout class="QVBoxLayout" name="verticalLayout">
   <item>
    <widget class="QCustomPlot" name="plot"/>
   </item>
  </layout>
 </widget>
 <customwidgets>
  <customwidget>
   <class>QCustomPlot</class>
   <extends>QWidget</extends>
   <header>qcustomplot.h</header>
  </customwidget>
 </customwidgets>
 <resources/>
 <connections/>
</ui>
```

> **注意**：画布上看到红框占位符是正常的（设计时渲染不了第三方控件），运行时就出来了。
> 每次在 Designer 里保存，Qt Creator 自动重新生成 `ui_waveformview.h`。

---

## 文件 10b：ui/waveformview.h

```cpp
#ifndef WAVEFORMVIEW_H
#define WAVEFORMVIEW_H

#include <QWidget>
#include <QVector>
#include <QTimer>
#include "qcustomplot.h"

namespace Ui {
class WaveformView;
}

/// 波形显示组件：8 条曲线，深色主题，支持缩放拖拽
/// 控件本体在 waveformview.ui 里拖好（提升为 QCustomPlot），本类只负责"画"
class WaveformView : public QWidget
{
    Q_OBJECT
public:
    explicit WaveformView(QWidget *parent = nullptr);
    ~WaveformView() override;

    /// 追加一个数据点（线程安全，可在主线程直接调用）
    void appendData(const QVector<float> &channels);

    /// 清空所有曲线数据
    void clear();

    /// 设置某条曲线的可见性
    void setChannelVisible(int channel, bool visible);

    /// 设置最大显示点数
    void setMaxPoints(int n);

private slots:
    /// 定时刷新画面（由 m_refreshTimer 触发）
    void onRefresh();

private:
    void setupPlot();

    Ui::WaveformView *ui;               // uic 从 .ui 生成的控件成员（plot 在里面）

    QCustomPlot *m_plot;
    QVector<QCPGraph*> m_graphs;        // 8 条曲线
    QVector<QVector<double>> m_dataX;   // 每条曲线的 X 数据
    QVector<QVector<double>> m_dataY;   // 每条曲线的 Y 数据

    QTimer *m_refreshTimer;
    int m_pointCount = 0;               // 总采样点数（用作 X 轴序号）
    int m_maxPoints = 5000;             // 每条曲线最多保留点数
};

#endif // WAVEFORMVIEW_H
```

---

## 文件 10c：ui/waveformview.cpp

```cpp
#include "waveformview.h"
#include "ui_waveformview.h"

WaveformView::WaveformView(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::WaveformView)
{
    ui->setupUi(this);        // ← 创建 .ui 里拖好的 QCustomPlot
    m_plot = ui->plot;        // ← 取指针（uic 自动生成的成员）
    setupPlot();

    // 30ms 刷新一次（约 33fps）
    m_refreshTimer = new QTimer(this);
    connect(m_refreshTimer, &QTimer::timeout, this, &WaveformView::onRefresh);
    m_refreshTimer->start(30);
}

WaveformView::~WaveformView()
{
    delete ui;
}

void WaveformView::setupPlot()
{
    // === 外观：深色主题（控件本身已由 .ui 创建，这里只管"画"） ===
    m_plot->setBackground(QBrush(QColor(30, 30, 30)));
    m_plot->axisRect()->setBackground(QBrush(QColor(40, 40, 40)));

    // X 轴
    m_plot->xAxis->setBasePen(QPen(Qt::white));
    m_plot->xAxis->setTickPen(QPen(Qt::gray));
    m_plot->xAxis->setSubTickPen(QPen(QColor(60, 60, 60)));
    m_plot->xAxis->setTickLabelColor(Qt::lightGray);
    m_plot->xAxis->setLabel("采样点");
    m_plot->xAxis->setLabelColor(Qt::lightGray);

    // Y 轴
    m_plot->yAxis->setBasePen(QPen(Qt::white));
    m_plot->yAxis->setTickPen(QPen(Qt::gray));
    m_plot->yAxis->setSubTickPen(QPen(QColor(60, 60, 60)));
    m_plot->yAxis->setTickLabelColor(Qt::lightGray);
    m_plot->yAxis->setLabel("数值");
    m_plot->yAxis->setLabelColor(Qt::lightGray);

    // === 交互：水平拖拽 + 水平缩放 ===
    m_plot->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom);
    m_plot->axisRect()->setRangeDrag(Qt::Horizontal);
    m_plot->axisRect()->setRangeZoom(Qt::Horizontal);

    // === 图例 ===
    m_plot->legend->setVisible(true);
    m_plot->legend->setTextColor(Qt::lightGray);
    m_plot->legend->setBrush(QBrush(QColor(50, 50, 50, 200)));
    m_plot->legend->setBorderPen(QPen(QColor(80, 80, 80)));

    // === 8 条曲线：不同颜色 ===
    QColor colors[] = {
        QColor(255, 80, 80),    // CH1 红
        QColor(80, 160, 255),   // CH2 蓝
        QColor(80, 255, 80),    // CH3 绿
        QColor(255, 180, 50),   // CH4 橙
        QColor(200, 80, 255),   // CH5 紫
        QColor(50, 255, 255),   // CH6 青
        QColor(255, 130, 180),  // CH7 粉
        QColor(255, 255, 80),   // CH8 黄
    };
    QString names[] = {"CH1", "CH2", "CH3", "CH4", "CH5", "CH6", "CH7", "CH8"};

    for (int i = 0; i < 8; ++i) {
        QCPGraph *graph = m_plot->addGraph();
        graph->setPen(QPen(colors[i], 1.2));
        graph->setName(names[i]);
        m_graphs.append(graph);
        m_dataX.append(QVector<double>());
        m_dataY.append(QVector<double>());
    }

    // === 初始范围 ===
    m_plot->xAxis->setRange(0, 500);
    m_plot->yAxis->setRange(-5, 5);
}

void WaveformView::appendData(const QVector<float> &channels)
{
    for (int i = 0; i < channels.size() && i < 8; ++i) {
        m_dataX[i].append(m_pointCount);
        m_dataY[i].append(static_cast<double>(channels[i]));

        // 限制数据量，防止内存无限增长
        if (m_dataX[i].size() > m_maxPoints) {
            m_dataX[i].removeFirst();
            m_dataY[i].removeFirst();
        }
    }
    m_pointCount++;

    // 不在这里 replot，由定时器统一刷新
}

void WaveformView::onRefresh()
{
    for (int i = 0; i < 8; ++i) {
        if (!m_dataX[i].isEmpty()) {
            // 第三个参数 true = 数据已经按 X 排序
            m_graphs[i]->setData(m_dataX[i], m_dataY[i], true);
        }
    }
    m_plot->replot();
}

void WaveformView::clear()
{
    for (int i = 0; i < 8; ++i) {
        m_dataX[i].clear();
        m_dataY[i].clear();
        m_graphs[i]->data()->clear();
    }
    m_pointCount = 0;
    m_plot->replot();
}

void WaveformView::setChannelVisible(int channel, bool visible)
{
    if (channel >= 0 && channel < m_graphs.size()) {
        m_graphs[channel]->setVisible(visible);
        m_plot->replot();
    }
}

void WaveformView::setMaxPoints(int n)
{
    m_maxPoints = n;
}
```

---

## 文件 11a：ui/logpanel.ui（Qt Designer 布局文件）

> 就一个 QPlainTextEdit，属性都在 Designer 里设好（只读、最多 1 万行、深色样式）。
> **实际操作**：新建 Qt Designer Form（Widget 模板）→ 拖 QPlainTextEdit → F2 改名 `textEdit` →
> 属性编辑器设置 readOnly、maximumBlockCount、styleSheet → 右键空白 → 栅格布局。

```xml
<?xml version="1.0" encoding="UTF-8"?>
<ui version="4.0">
 <class>LogPanel</class>
 <widget class="QWidget" name="LogPanel">
  <property name="geometry">
   <rect>
    <x>0</x>
    <y>0</y>
    <width>800</width>
    <height>200</height>
   </rect>
  </property>
  <layout class="QVBoxLayout" name="verticalLayout">
   <item>
    <widget class="QPlainTextEdit" name="textEdit">
     <property name="readOnly"><bool>true</bool></property>
     <property name="maximumBlockCount"><number>10000</number></property>
     <property name="styleSheet">
      <string>QPlainTextEdit { background-color: rgb(30,30,30); color: rgb(200,200,200); font-family: 'Consolas','Courier New',monospace; font-size: 12px; }</string>
     </property>
    </widget>
   </item>
  </layout>
 </widget>
 <resources/>
 <connections/>
</ui>
```

> 行数上限由 `maximumBlockCount` 属性自动控制，代码里不再需要手动删旧行。

---

## 文件 11b：ui/logpanel.h

```cpp
#ifndef LOGPANEL_H
#define LOGPANEL_H

#include <QWidget>
#include <QPlainTextEdit>
#include <QDateTime>

namespace Ui {
class LogPanel;
}


class LogPanel : public QWidget
{
    Q_OBJECT
public:
    /// 日志级别
    enum Level {
        INFO,
        WARN,
        ERROR,
        DATA,
        DEBUG
    };

    explicit LogPanel(QWidget *parent = nullptr);
    ~LogPanel() override;

    /// 追加一条日志（枚举版）
    void appendLog(const QString &msg, Level level = INFO);

    /// 追加一条日志（字符串版，方便其他模块直接用）
    void appendLog(const QString &msg, const QString &levelStr);

    /// 清空日志
    void clear();

    /// 导出为纯文本文件（去掉 HTML 标签）
    bool saveToFile(const QString &path);

    /// 设置最大行数
    void setMaxLines(int n);

private:
    Ui::LogPanel *ui;               // uic 从 .ui 生成的控件成员（textEdit 在里面）

    QPlainTextEdit *m_textEdit;
    int m_maxLines = 10000;
};

#endif // LOGPANEL_H
```

---

## 文件 11c：ui/logpanel.cpp

```cpp
#include "logpanel.h"
#include "ui_logpanel.h"
#include <QFile>
#include <QTextStream>
#include <QTextCursor>
#include <QTextBlock>

LogPanel::LogPanel(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::LogPanel)
{
    ui->setupUi(this);
    // 只读 / 最大行数 / 深色样式都在 .ui 属性里设好了，这里只取指针
    m_textEdit = ui->textEdit;
}

LogPanel::~LogPanel()
{
    delete ui;
}

void LogPanel::appendLog(const QString &msg, Level level)
{
    // 1. 生成时间戳
    QString timestamp = QDateTime::currentDateTime().toString("hh:mm:ss.zzz");

    // 2. 根据级别选颜色和标签
    QString color, tag;
    switch (level) {
    case INFO:
        color = "#00CC00";
        tag = "INFO ";
        break;
    case WARN:
        color = "#FFAA00";
        tag = "WARN ";
        break;
    case ERROR:
        color = "#FF4444";
        tag = "ERROR";
        break;
    case DATA:
        color = "#00CCFF";
        tag = "DATA ";
        break;
    case DEBUG:
        color = "#888888";
        tag = "DEBUG";
        break;
    }

    // 3. 拼接 HTML，注意转义日志内容中的特殊字符
    QString html = QString("<font color='#888888'>[%1]</font> "
                           "<font color='%2'>[%3]</font> "
                           "%4<br>")
                       .arg(timestamp, color, tag, msg.toHtmlEscaped());

    // 4. 追加到末尾
    m_textEdit->moveCursor(QTextCursor::End);
    m_textEdit->insertHtml(html);

    // 5. 自动滚动到底部
    QTextCursor cursor = m_textEdit->textCursor();
    cursor.movePosition(QTextCursor::End);
    m_textEdit->setTextCursor(cursor);
}

void LogPanel::appendLog(const QString &msg, const QString &levelStr)
{
    Level lv = INFO;
    if (levelStr == "WARN")  lv = WARN;
    if (levelStr == "ERROR") lv = ERROR;
    if (levelStr == "DATA")  lv = DATA;
    if (levelStr == "DEBUG") lv = DEBUG;
    appendLog(msg, lv);
}

void LogPanel::clear()
{
    m_textEdit->clear();
}

bool LogPanel::saveToFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }

    QTextStream stream(&file);
    // 导出纯文本（去掉 HTML 标签）
    stream << m_textEdit->toPlainText();
    file.close();
    return true;
}

void LogPanel::setMaxLines(int n)
{
    m_maxLines = n;
    m_textEdit->setMaximumBlockCount(n);
}
```

---

## 文件 12a：config/configmanager.h

```cpp
#ifndef CONFIGMANAGER_H
#define CONFIGMANAGER_H

#include <QObject>
#include <QString>
#include <QByteArray>

/// 单组 PID 参数
struct PidParams {
    float kp = 0.0f;
    float ki = 0.0f;
    float kd = 0.0f;
    float target = 0.0f;
    float limit = 100.0f;
};

/// 机器人完整配置：位置环 + 速度环 + 电流环
struct RobotConfig {
    PidParams position;
    PidParams velocity;
    PidParams current;
};

/// 配置管理器：JSON 文件的读写 + 二进制命令序列化
class ConfigManager : public QObject
{
    Q_OBJECT
public:
    explicit ConfigManager(QObject *parent = nullptr);

    /// 获取当前内存中的配置
    RobotConfig config() const;

    /// 设置当前配置
    void setConfig(const RobotConfig &cfg);

    /// 从 JSON 文件加载配置
    bool loadFromFile(const QString &path);

    /// 保存配置到 JSON 文件
    bool saveToFile(const QString &path) const;

    /// 将当前配置序列化为下位机指令帧
    QByteArray configToCommand() const;

signals:
    /// 配置加载完成
    void configLoaded(const RobotConfig &cfg);

    /// 错误消息
    void errorOccurred(const QString &msg);

private:
    RobotConfig m_config;
};

#endif // CONFIGMANAGER_H
```

---

## 文件 12b：config/configmanager.cpp

```cpp
#include "configmanager.h"
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDebug>

// --- 辅助：从 JSON 对象读取一组 PID 参数 ---
static PidParams parsePidGroup(const QJsonObject &obj)
{
    PidParams p;
    p.kp     = static_cast<float>(obj["kp"].toDouble(0.0));
    p.ki     = static_cast<float>(obj["ki"].toDouble(0.0));
    p.kd     = static_cast<float>(obj["kd"].toDouble(0.0));
    p.target = static_cast<float>(obj["target"].toDouble(0.0));
    p.limit  = static_cast<float>(obj["limit"].toDouble(100.0));
    return p;
}

// --- 辅助：将一组 PID 参数写入 JSON 对象 ---
static QJsonObject pidGroupToJson(const PidParams &p)
{
    QJsonObject obj;
    obj["kp"]     = static_cast<double>(p.kp);
    obj["ki"]     = static_cast<double>(p.ki);
    obj["kd"]     = static_cast<double>(p.kd);
    obj["target"] = static_cast<double>(p.target);
    obj["limit"]  = static_cast<double>(p.limit);
    return obj;
}

ConfigManager::ConfigManager(QObject *parent)
    : QObject(parent)
{
}

RobotConfig ConfigManager::config() const
{
    return m_config;
}

void ConfigManager::setConfig(const RobotConfig &cfg)
{
    m_config = cfg;
}

bool ConfigManager::loadFromFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        emit errorOccurred("无法打开配置文件: " + path);
        return false;
    }

    QByteArray data = file.readAll();
    file.close();

    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        emit errorOccurred("JSON 解析错误: " + parseError.errorString());
        return false;
    }

    QJsonObject root = doc.object();

    m_config.position = parsePidGroup(root["position"].toObject());
    m_config.velocity = parsePidGroup(root["velocity"].toObject());
    m_config.current  = parsePidGroup(root["current"].toObject());

    emit configLoaded(m_config);
    return true;
}

bool ConfigManager::saveToFile(const QString &path) const
{
    QJsonObject root;
    root["position"] = pidGroupToJson(m_config.position);
    root["velocity"] = pidGroupToJson(m_config.velocity);
    root["current"]  = pidGroupToJson(m_config.current);

    QJsonDocument doc(root);

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        // const 方法中不能 emit，用 qDebug 代替
        qDebug() << "无法写入配置文件:" << path;
        return false;
    }

    file.write(doc.toJson(QJsonDocument::Indented));
    file.close();
    return true;
}

QByteArray ConfigManager::configToCommand() const
{
    QByteArray cmd;

    // 帧头 + CMD
    cmd.append((char)0xAA);
    cmd.append((char)0x55);
    cmd.append((char)0x02);  // CMD = 参数设置

    // LEN = 15 个 float × 4 = 60
    quint16 len = 60;
    cmd.append((char)(len & 0xFF));
    cmd.append((char)(len >> 8));

    // 辅助：追加一个 float 的 4 字节原始数据
    auto appendFloat = [&](float v) {
        cmd.append(reinterpret_cast<const char*>(&v), 4);
    };

    const auto &c = m_config;

    // 位置环: kp, ki, kd, target, limit
    appendFloat(c.position.kp);
    appendFloat(c.position.ki);
    appendFloat(c.position.kd);
    appendFloat(c.position.target);
    appendFloat(c.position.limit);

    // 速度环
    appendFloat(c.velocity.kp);
    appendFloat(c.velocity.ki);
    appendFloat(c.velocity.kd);
    appendFloat(c.velocity.target);
    appendFloat(c.velocity.limit);

    // 电流环
    appendFloat(c.current.kp);
    appendFloat(c.current.ki);
    appendFloat(c.current.kd);
    appendFloat(c.current.target);
    appendFloat(c.current.limit);

    // 校验和：从 CMD（索引2）到帧尾 XOR
    quint8 chk = 0;
    for (int i = 2; i < cmd.size(); ++i) {
        chk ^= static_cast<quint8>(cmd[i]);
    }
    cmd.append(static_cast<char>(chk));

    return cmd;
}
```

---

## 文件 13a：ui/parameterpanel.ui（Qt Designer 布局文件）

> 最复杂的一个 .ui：QTabWidget 3 页 × 每页 5 行（Kp/Ki/Kd 各带滑块，目标值/限幅值只有输入框），
> 顶部两个说明 QLabel，底部两个按钮。
> **实际操作**：新建 Qt Designer Form（Widget 模板）→ 按《02_逐个文件详解》12.1 的四步走：
> 垂直布局整列 → tabWidget 加 3 页改标题 → 每页"label + [spin 水平布局 slider]"再表单布局 →
> 按钮放底部 + 垂直弹簧。对象名规则：`环缩写(pos/vel/cur) + Spin/Slider + 参数名`。
> 范围（maximum）写在各 SpinBox 的属性里。以下 XML 是拖出来的结果。

```xml
<?xml version="1.0" encoding="UTF-8"?>
<ui version="4.0">
 <class>ParameterPanel</class>
 <widget class="QWidget" name="ParameterPanel">
  <property name="geometry">
   <rect>
    <x>0</x>
    <y>0</y>
    <width>340</width>
    <height>640</height>
   </rect>
  </property>
  <layout class="QVBoxLayout" name="mainLayout">
   <item>
    <widget class="QLabel" name="lblTitle">
     <property name="text"><string>PID 参数配置</string></property>
     <property name="styleSheet"><string>font-size: 16px; font-weight: bold; color: #DDD; padding: 5px;</string></property>
    </widget>
   </item>
   <item>
    <widget class="QLabel" name="lblHint">
     <property name="text"><string>拖动滑块或直接输入数值修改参数
修改后点击[发送]实时生效，点击[保存]写入文件</string></property>
     <property name="wordWrap"><bool>true</bool></property>
     <property name="styleSheet"><string>color: #888; padding: 5px;</string></property>
    </widget>
   </item>
   <item>
    <widget class="QTabWidget" name="tabWidget">
     <property name="styleSheet">
      <string>QTabWidget::pane { border: 1px solid #555; background: #2A2A2A; } QTabBar::tab { background: #333; color: #CCC; padding: 8px 20px; } QTabBar::tab:selected { background: #444; color: #FFF; }</string>
     </property>
     <widget class="QWidget" name="tabPosition">
      <attribute name="title"><string>位置环</string></attribute>
      <layout class="QFormLayout" name="formLayoutPos">
       <item row="0" column="0">
        <widget class="QLabel" name="lblPosKp">
         <property name="text"><string>Kp:</string></property>
        </widget>
       </item>
       <item row="0" column="1">
        <layout class="QHBoxLayout" name="rowPosKp">
         <item>
          <widget class="QDoubleSpinBox" name="posSpinKp">
           <property name="maximum"><double>10.0</double></property>
           <property name="singleStep"><double>0.01</double></property>
           <property name="decimals"><number>4</number></property>
           <property name="styleSheet"><string>background: #444; color: #FFF; padding: 4px;</string></property>
          </widget>
         </item>
         <item>
          <widget class="QSlider" name="posSliderKp">
           <property name="maximum"><number>10000</number></property>
           <property name="orientation"><enum>Qt::Horizontal</enum></property>
          </widget>
         </item>
        </layout>
       </item>
       <item row="1" column="0">
        <widget class="QLabel" name="lblPosKi">
         <property name="text"><string>Ki:</string></property>
        </widget>
       </item>
       <item row="1" column="1">
        <layout class="QHBoxLayout" name="rowPosKi">
         <item>
          <widget class="QDoubleSpinBox" name="posSpinKi">
           <property name="maximum"><double>5.0</double></property>
           <property name="singleStep"><double>0.01</double></property>
           <property name="decimals"><number>4</number></property>
           <property name="styleSheet"><string>background: #444; color: #FFF; padding: 4px;</string></property>
          </widget>
         </item>
         <item>
          <widget class="QSlider" name="posSliderKi">
           <property name="maximum"><number>10000</number></property>
           <property name="orientation"><enum>Qt::Horizontal</enum></property>
          </widget>
         </item>
        </layout>
       </item>
       <item row="2" column="0">
        <widget class="QLabel" name="lblPosKd">
         <property name="text"><string>Kd:</string></property>
        </widget>
       </item>
       <item row="2" column="1">
        <layout class="QHBoxLayout" name="rowPosKd">
         <item>
          <widget class="QDoubleSpinBox" name="posSpinKd">
           <property name="maximum"><double>1.0</double></property>
           <property name="singleStep"><double>0.001</double></property>
           <property name="decimals"><number>4</number></property>
           <property name="styleSheet"><string>background: #444; color: #FFF; padding: 4px;</string></property>
          </widget>
         </item>
         <item>
          <widget class="QSlider" name="posSliderKd">
           <property name="maximum"><number>10000</number></property>
           <property name="orientation"><enum>Qt::Horizontal</enum></property>
          </widget>
         </item>
        </layout>
       </item>
       <item row="3" column="0">
        <widget class="QLabel" name="lblPosTarget">
         <property name="text"><string>目标值:</string></property>
        </widget>
       </item>
       <item row="3" column="1">
        <widget class="QDoubleSpinBox" name="posSpinTarget">
         <property name="minimum"><double>-10000.0</double></property>
         <property name="maximum"><double>10000.0</double></property>
         <property name="decimals"><number>2</number></property>
         <property name="styleSheet"><string>background: #444; color: #FFF; padding: 4px;</string></property>
        </widget>
       </item>
       <item row="4" column="0">
        <widget class="QLabel" name="lblPosLimit">
         <property name="text"><string>限幅值:</string></property>
        </widget>
       </item>
       <item row="4" column="1">
        <widget class="QDoubleSpinBox" name="posSpinLimit">
         <property name="maximum"><double>10000.0</double></property>
         <property name="decimals"><number>2</number></property>
         <property name="styleSheet"><string>background: #444; color: #FFF; padding: 4px;</string></property>
        </widget>
       </item>
      </layout>
     </widget>
     <widget class="QWidget" name="tabVelocity">
      <attribute name="title"><string>速度环</string></attribute>
      <layout class="QFormLayout" name="formLayoutVel">
       <item row="0" column="0">
        <widget class="QLabel" name="lblVelKp">
         <property name="text"><string>Kp:</string></property>
        </widget>
       </item>
       <item row="0" column="1">
        <layout class="QHBoxLayout" name="rowVelKp">
         <item>
          <widget class="QDoubleSpinBox" name="velSpinKp">
           <property name="maximum"><double>5.0</double></property>
           <property name="singleStep"><double>0.01</double></property>
           <property name="decimals"><number>4</number></property>
           <property name="styleSheet"><string>background: #444; color: #FFF; padding: 4px;</string></property>
          </widget>
         </item>
         <item>
          <widget class="QSlider" name="velSliderKp">
           <property name="maximum"><number>10000</number></property>
           <property name="orientation"><enum>Qt::Horizontal</enum></property>
          </widget>
         </item>
        </layout>
       </item>
       <item row="1" column="0">
        <widget class="QLabel" name="lblVelKi">
         <property name="text"><string>Ki:</string></property>
        </widget>
       </item>
       <item row="1" column="1">
        <layout class="QHBoxLayout" name="rowVelKi">
         <item>
          <widget class="QDoubleSpinBox" name="velSpinKi">
           <property name="maximum"><double>2.0</double></property>
           <property name="singleStep"><double>0.01</double></property>
           <property name="decimals"><number>4</number></property>
           <property name="styleSheet"><string>background: #444; color: #FFF; padding: 4px;</string></property>
          </widget>
         </item>
         <item>
          <widget class="QSlider" name="velSliderKi">
           <property name="maximum"><number>10000</number></property>
           <property name="orientation"><enum>Qt::Horizontal</enum></property>
          </widget>
         </item>
        </layout>
       </item>
       <item row="2" column="0">
        <widget class="QLabel" name="lblVelKd">
         <property name="text"><string>Kd:</string></property>
        </widget>
       </item>
       <item row="2" column="1">
        <layout class="QHBoxLayout" name="rowVelKd">
         <item>
          <widget class="QDoubleSpinBox" name="velSpinKd">
           <property name="maximum"><double>0.5</double></property>
           <property name="singleStep"><double>0.001</double></property>
           <property name="decimals"><number>4</number></property>
           <property name="styleSheet"><string>background: #444; color: #FFF; padding: 4px;</string></property>
          </widget>
         </item>
         <item>
          <widget class="QSlider" name="velSliderKd">
           <property name="maximum"><number>10000</number></property>
           <property name="orientation"><enum>Qt::Horizontal</enum></property>
          </widget>
         </item>
        </layout>
       </item>
       <item row="3" column="0">
        <widget class="QLabel" name="lblVelTarget">
         <property name="text"><string>目标值:</string></property>
        </widget>
       </item>
       <item row="3" column="1">
        <widget class="QDoubleSpinBox" name="velSpinTarget">
         <property name="minimum"><double>-10000.0</double></property>
         <property name="maximum"><double>10000.0</double></property>
         <property name="decimals"><number>2</number></property>
         <property name="styleSheet"><string>background: #444; color: #FFF; padding: 4px;</string></property>
        </widget>
       </item>
       <item row="4" column="0">
        <widget class="QLabel" name="lblVelLimit">
         <property name="text"><string>限幅值:</string></property>
        </widget>
       </item>
       <item row="4" column="1">
        <widget class="QDoubleSpinBox" name="velSpinLimit">
         <property name="maximum"><double>10000.0</double></property>
         <property name="decimals"><number>2</number></property>
         <property name="styleSheet"><string>background: #444; color: #FFF; padding: 4px;</string></property>
        </widget>
       </item>
      </layout>
     </widget>
     <widget class="QWidget" name="tabCurrent">
      <attribute name="title"><string>电流环</string></attribute>
      <layout class="QFormLayout" name="formLayoutCur">
       <item row="0" column="0">
        <widget class="QLabel" name="lblCurKp">
         <property name="text"><string>Kp:</string></property>
        </widget>
       </item>
       <item row="0" column="1">
        <layout class="QHBoxLayout" name="rowCurKp">
         <item>
          <widget class="QDoubleSpinBox" name="curSpinKp">
           <property name="maximum"><double>10.0</double></property>
           <property name="singleStep"><double>0.01</double></property>
           <property name="decimals"><number>4</number></property>
           <property name="styleSheet"><string>background: #444; color: #FFF; padding: 4px;</string></property>
          </widget>
         </item>
         <item>
          <widget class="QSlider" name="curSliderKp">
           <property name="maximum"><number>10000</number></property>
           <property name="orientation"><enum>Qt::Horizontal</enum></property>
          </widget>
         </item>
        </layout>
       </item>
       <item row="1" column="0">
        <widget class="QLabel" name="lblCurKi">
         <property name="text"><string>Ki:</string></property>
        </widget>
       </item>
       <item row="1" column="1">
        <layout class="QHBoxLayout" name="rowCurKi">
         <item>
          <widget class="QDoubleSpinBox" name="curSpinKi">
           <property name="maximum"><double>5.0</double></property>
           <property name="singleStep"><double>0.01</double></property>
           <property name="decimals"><number>4</number></property>
           <property name="styleSheet"><string>background: #444; color: #FFF; padding: 4px;</string></property>
          </widget>
         </item>
         <item>
          <widget class="QSlider" name="curSliderKi">
           <property name="maximum"><number>10000</number></property>
           <property name="orientation"><enum>Qt::Horizontal</enum></property>
          </widget>
         </item>
        </layout>
       </item>
       <item row="2" column="0">
        <widget class="QLabel" name="lblCurKd">
         <property name="text"><string>Kd:</string></property>
        </widget>
       </item>
       <item row="2" column="1">
        <layout class="QHBoxLayout" name="rowCurKd">
         <item>
          <widget class="QDoubleSpinBox" name="curSpinKd">
           <property name="maximum"><double>1.0</double></property>
           <property name="singleStep"><double>0.001</double></property>
           <property name="decimals"><number>4</number></property>
           <property name="styleSheet"><string>background: #444; color: #FFF; padding: 4px;</string></property>
          </widget>
         </item>
         <item>
          <widget class="QSlider" name="curSliderKd">
           <property name="maximum"><number>10000</number></property>
           <property name="orientation"><enum>Qt::Horizontal</enum></property>
          </widget>
         </item>
        </layout>
       </item>
       <item row="3" column="0">
        <widget class="QLabel" name="lblCurTarget">
         <property name="text"><string>目标值:</string></property>
        </widget>
       </item>
       <item row="3" column="1">
        <widget class="QDoubleSpinBox" name="curSpinTarget">
         <property name="minimum"><double>-10000.0</double></property>
         <property name="maximum"><double>10000.0</double></property>
         <property name="decimals"><number>2</number></property>
         <property name="styleSheet"><string>background: #444; color: #FFF; padding: 4px;</string></property>
        </widget>
       </item>
       <item row="4" column="0">
        <widget class="QLabel" name="lblCurLimit">
         <property name="text"><string>限幅值:</string></property>
        </widget>
       </item>
       <item row="4" column="1">
        <widget class="QDoubleSpinBox" name="curSpinLimit">
         <property name="maximum"><double>10000.0</double></property>
         <property name="decimals"><number>2</number></property>
         <property name="styleSheet"><string>background: #444; color: #FFF; padding: 4px;</string></property>
        </widget>
       </item>
      </layout>
     </widget>
    </widget>
   </item>
   <item>
    <layout class="QHBoxLayout" name="btnLayout">
     <item>
      <widget class="QPushButton" name="btnSave">
       <property name="text"><string>💾 保存到文件</string></property>
       <property name="styleSheet"><string>QPushButton { background: #3A3A3A; color: #EEE; padding: 10px; border: 1px solid #555; border-radius: 4px; font-size: 14px; } QPushButton:hover { background: #4A4A4A; }</string></property>
      </widget>
     </item>
     <item>
      <widget class="QPushButton" name="btnSend">
       <property name="text"><string>📤 发送到下位机</string></property>
       <property name="styleSheet"><string>QPushButton { background: #1A5A9A; color: #EEE; padding: 10px; border: 1px solid #2A6AAA; border-radius: 4px; font-size: 14px; } QPushButton:hover { background: #2A6ABA; }</string></property>
      </widget>
     </item>
    </layout>
   </item>
   <item>
    <spacer name="bottomSpacer">
     <property name="orientation"><enum>Qt::Vertical</enum></property>
     <property name="sizeHint" stdset="0">
      <size>
       <width>20</width>
       <height>40</height>
      </size>
     </property>
    </spacer>
   </item>
  </layout>
 </widget>
 <resources/>
 <connections/>
</ui>
```

> 目标值/限幅值没有滑块，只有 SpinBox——代码里它们不参与 bindSpinBoxSlider。

---

## 文件 13b：ui/parameterpanel.h

```cpp
#ifndef PARAMETERPANEL_H
#define PARAMETERPANEL_H

#include <QWidget>
#include <QDoubleSpinBox>
#include <QSlider>
#include "config/configmanager.h"

/// 每个 PID 参数组对应的控件（指针从 .ui 里取）
struct PidWidgets {
    QDoubleSpinBox *spinKp = nullptr;
    QSlider        *sliderKp = nullptr;
    QDoubleSpinBox *spinKi = nullptr;
    QSlider        *sliderKi = nullptr;
    QDoubleSpinBox *spinKd = nullptr;
    QSlider        *sliderKd = nullptr;
    QDoubleSpinBox *spinTarget = nullptr;
    QDoubleSpinBox *spinLimit  = nullptr;
};

namespace Ui {
class ParameterPanel;
}

/// 参数面板：3 个标签页（位置环/速度环/电流环），SpinBox + Slider 联动
/// 界面全部在 parameterpanel.ui 里拖好，本类只负责联动与数据读写
class ParameterPanel : public QWidget
{
    Q_OBJECT
public:
    explicit ParameterPanel(QWidget *parent = nullptr);
    ~ParameterPanel() override;

    /// 从配置加载到 UI
    void loadConfig(const RobotConfig &cfg);

    /// 从 UI 收集当前参数
    RobotConfig collectConfig() const;

signals:
    /// 用户点击了"保存到文件"按钮
    void saveRequested(const RobotConfig &cfg);

    /// 用户点击了"发送到下位机"按钮
    void sendRequested(const RobotConfig &cfg);

private:
    /// 将配置加载到一组控件
    void loadGroup(const PidWidgets &w, const PidParams &p);

    /// 从一组控件收集参数
    PidParams collectGroup(const PidWidgets &w) const;

    /// 创建一对 SpinBox + Slider 的联动（范围从 spin->maximum() 读）
    void bindSpinBoxSlider(QDoubleSpinBox *spin, QSlider *slider);

    Ui::ParameterPanel *ui;   // uic 从 .ui 生成的控件成员

    PidWidgets m_positionWidgets;
    PidWidgets m_velocityWidgets;
    PidWidgets m_currentWidgets;
};

#endif // PARAMETERPANEL_H
```

---

## 文件 13c：ui/parameterpanel.cpp

```cpp
#include "parameterpanel.h"
#include "ui_parameterpanel.h"

ParameterPanel::ParameterPanel(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::ParameterPanel)
{
    ui->setupUi(this);   // ← Designer 拖的所有控件都在这里创建

    // 把 .ui 里的控件指针收进 PidWidgets，load/collect 才好批量处理
    m_positionWidgets = { ui->posSpinKp,   ui->posSliderKp,
                          ui->posSpinKi,   ui->posSliderKi,
                          ui->posSpinKd,   ui->posSliderKd,
                          ui->posSpinTarget, ui->posSpinLimit };
    m_velocityWidgets = { ui->velSpinKp,   ui->velSliderKp,
                          ui->velSpinKi,   ui->velSliderKi,
                          ui->velSpinKd,   ui->velSliderKd,
                          ui->velSpinTarget, ui->velSpinLimit };
    m_currentWidgets  = { ui->curSpinKp,   ui->curSliderKp,
                          ui->curSpinKi,   ui->curSliderKi,
                          ui->curSpinKd,   ui->curSliderKd,
                          ui->curSpinTarget, ui->curSpinLimit };

    // 9 对 SpinBox + Slider 全部绑定联动（目标值/限幅值只有 SpinBox，不绑）
    bindSpinBoxSlider(ui->posSpinKp, ui->posSliderKp);
    bindSpinBoxSlider(ui->posSpinKi, ui->posSliderKi);
    bindSpinBoxSlider(ui->posSpinKd, ui->posSliderKd);
    bindSpinBoxSlider(ui->velSpinKp, ui->velSliderKp);
    bindSpinBoxSlider(ui->velSpinKi, ui->velSliderKi);
    bindSpinBoxSlider(ui->velSpinKd, ui->velSliderKd);
    bindSpinBoxSlider(ui->curSpinKp, ui->curSliderKp);
    bindSpinBoxSlider(ui->curSpinKi, ui->curSliderKi);
    bindSpinBoxSlider(ui->curSpinKd, ui->curSliderKd);

    // 按钮信号：触发时收集 UI 当前数据并发出
    connect(ui->btnSave, &QPushButton::clicked, this, [this]() {
        emit saveRequested(collectConfig());
    });
    connect(ui->btnSend, &QPushButton::clicked, this, [this]() {
        emit sendRequested(collectConfig());
    });
}

ParameterPanel::~ParameterPanel()
{
    delete ui;
}

void ParameterPanel::bindSpinBoxSlider(QDoubleSpinBox *spin, QSlider *slider)
{
    const double maxVal = spin->maximum();   // 范围在 .ui 属性里设置

    // Slider 值变化 → 更新 SpinBox
    connect(slider, &QSlider::valueChanged, this, [spin, maxVal](int v) {
        spin->blockSignals(true);            // 阻断回传
        spin->setValue(v / 10000.0 * maxVal);
        spin->blockSignals(false);
    });

    // SpinBox 值变化 → 更新 Slider
    connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [slider, maxVal](double v) {
        slider->blockSignals(true);
        slider->setValue(static_cast<int>(v / maxVal * 10000));
        slider->blockSignals(false);
    });
}

void ParameterPanel::loadConfig(const RobotConfig &cfg)
{
    loadGroup(m_positionWidgets, cfg.position);
    loadGroup(m_velocityWidgets, cfg.velocity);
    loadGroup(m_currentWidgets,  cfg.current);
}

void ParameterPanel::loadGroup(const PidWidgets &w, const PidParams &p)
{
    w.spinKp->setValue(p.kp);
    w.spinKi->setValue(p.ki);
    w.spinKd->setValue(p.kd);
    w.spinTarget->setValue(p.target);
    w.spinLimit->setValue(p.limit);
}

RobotConfig ParameterPanel::collectConfig() const
{
    RobotConfig cfg;
    cfg.position = collectGroup(m_positionWidgets);
    cfg.velocity = collectGroup(m_velocityWidgets);
    cfg.current  = collectGroup(m_currentWidgets);
    return cfg;
}

PidParams ParameterPanel::collectGroup(const PidWidgets &w) const
{
    PidParams p;
    p.kp     = static_cast<float>(w.spinKp->value());
    p.ki     = static_cast<float>(w.spinKi->value());
    p.kd     = static_cast<float>(w.spinKd->value());
    p.target = static_cast<float>(w.spinTarget->value());
    p.limit  = static_cast<float>(w.spinLimit->value());
    return p;
}
```

---

## 文件 14a：mainwindow.h

> **说明**：布局由 `mainwindow.ui` 在 Qt Designer 中搭建。工具栏、状态栏、QSplitter、以及三个自定义控件（WaveformView / ParameterPanel / LogPanel）都在 .ui 文件中定义。`.h` 中只保留需要代码操作的成员指针。

```cpp
#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QTimer>

#include "ui/waveformview.h"
#include "ui/parameterpanel.h"
#include "ui/logpanel.h"
#include "communication/communicationmanager.h"
#include "config/configmanager.h"
#include "data/databuffer.h"

namespace Ui {
class MainWindow;
}

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

private slots:
    // === 数据通路 ===
    void onDataFrame(quint8 cmd, QVector<float> channels);

    // === 配置操作 ===
    void onSaveConfig(const RobotConfig &cfg);
    void onSendConfig(const RobotConfig &cfg);

    // === 工具栏操作 ===
    void onOpenSerial();
    void onCloseSerial();
    void onStartTcp();
    void onStopTcp();
    void onToggleDemo();

    // === 演示数据 ===
    void onDemoTick();

    // === 帧率统计 ===
    void onFpsTimer();

private:
    /// 连接所有信号槽（非 UI 自动生成的连接）
    void setupConnections();

    Ui::MainWindow *ui;

    // 自定义控件（从 .ui 提升而来，由 ui-> 取得；状态栏标签同理用 ui->statusXxx）
    WaveformView          *m_waveform   = nullptr;
    ParameterPanel        *m_paramPanel = nullptr;
    LogPanel              *m_logPanel   = nullptr;

    // 非 UI 组件（纯代码创建）
    CommunicationManager  *m_commMgr    = nullptr;
    ConfigManager         *m_configMgr  = nullptr;
    DataBuffer            *m_dataBuffer = nullptr;

    // 演示模式
    QTimer *m_demoTimer = nullptr;
    double  m_demoPhase = 0.0;

    // 帧率统计
    QTimer *m_fpsTimer = nullptr;
    int     m_fpsCounter = 0;
    int     m_fpsCurrent = 0;
};

#endif // MAINWINDOW_H
```

---

## 文件 14b：mainwindow.cpp

> **关键点**：`ui->setupUi(this)` 会自动创建 `.ui` 文件中定义的全部控件——包括提升后的三个自定义类。
> uic 在 `ui_mainwindow.h` 里自动生成了 `waveformView` / `parameterPanel` / `logPanel` 成员，
> **直接用 `ui->xxx` 即可**，不需要 findChild。状态栏三个标签也在 .ui 里定义（`ui->statusSerial` 等），
> 运行中改文字用 `ui->statusXxx->setText(...)`。

```cpp
#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QAction>
#include <QInputDialog>
#include <QtMath>
#include <QDateTime>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    // ===== 1. 加载 .ui 布局（自动创建所有控件） =====
    ui->setupUi(this);

    // ===== 2. 获取 .ui 中提升的自定义控件（uic 已生成成员，直接取） =====
    m_waveform   = ui->waveformView;
    m_paramPanel = ui->parameterPanel;
    m_logPanel   = ui->logPanel;

    // ===== 3. 创建非 UI 组件（纯代码） =====
    m_commMgr    = new CommunicationManager(this);
    m_configMgr  = new ConfigManager(this);
    m_dataBuffer = new DataBuffer(5000, this);

    // ===== 4. 状态栏标签（标签本体和默认文字都在 .ui 里，不用代码创建） =====
    //     运行中更新文字：ui->statusSerial->setText(...)，见 setupConnections()

    // ===== 5. 初始禁用"关闭/停止"按钮 =====
    ui->actSerialClose->setEnabled(false);
    ui->actTcpStop->setEnabled(false);

    // ===== 6. 连接信号槽 =====
    setupConnections();

    // ===== 7. 加载配置文件 =====
    m_configMgr->loadFromFile("config.json");

    // ===== 8. 演示模式定时器 =====
    m_demoTimer = new QTimer(this);
    connect(m_demoTimer, &QTimer::timeout, this, &MainWindow::onDemoTick);

    // ===== 9. 帧率统计定时器 =====
    m_fpsTimer = new QTimer(this);
    connect(m_fpsTimer, &QTimer::timeout, this, &MainWindow::onFpsTimer);
    m_fpsTimer->start(1000);  // 每秒统计一次

    m_logPanel->appendLog("程序启动完成", LogPanel::INFO);
}

MainWindow::~MainWindow()
{
    if (m_demoTimer->isActive()) {
        m_demoTimer->stop();
    }
    delete ui;
}

// ============================
//  信号槽连接
// ============================

void MainWindow::setupConnections()
{
    // --- CommunicationManager → MainWindow ---
    connect(m_commMgr, &CommunicationManager::dataFrameReady,
            this, &MainWindow::onDataFrame);
    connect(m_commMgr, &CommunicationManager::logMessage,
            this, [this](const QString &msg, const QString &level) {
                m_logPanel->appendLog(msg, level);
            });

    // 串口状态变化 → 更新 UI
    connect(m_commMgr, &CommunicationManager::serialOpened,
            this, [this](const QString &port) {
                ui->actSerialOpen->setEnabled(false);
                ui->actSerialClose->setEnabled(true);
                ui->statusSerial->setText("串口: " + port + " 已连接");
                m_logPanel->appendLog("串口已打开: " + port, LogPanel::INFO);
            });
    connect(m_commMgr, &CommunicationManager::serialClosed,
            this, [this]() {
                ui->actSerialOpen->setEnabled(true);
                ui->actSerialClose->setEnabled(false);
                ui->statusSerial->setText("串口: 未连接");
            });

    // TCP 状态变化 → 更新 UI
    connect(m_commMgr, &CommunicationManager::tcpClientConnected,
            this, [this](const QString &addr) {
                ui->actTcpStart->setEnabled(false);
                ui->actTcpStop->setEnabled(true);
                ui->statusTcp->setText("TCP: " + addr);
            });
    connect(m_commMgr, &CommunicationManager::tcpClientDisconnected,
            this, [this]() {
                ui->actTcpStart->setEnabled(true);
                ui->actTcpStop->setEnabled(false);
                ui->statusTcp->setText("TCP: 监听中（无客户端）");
            });
    connect(m_commMgr, &CommunicationManager::statusChanged,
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
    if (m_configMgr->saveToFile("config.json")) {
        m_logPanel->appendLog("配置已保存到 config.json", LogPanel::INFO);
    } else {
        m_logPanel->appendLog("配置保存失败！", LogPanel::ERROR);
    }
}

void MainWindow::onSendConfig(const RobotConfig &cfg)
{
    m_configMgr->setConfig(cfg);
    QByteArray cmd = m_configMgr->configToCommand();
    m_commMgr->sendCommand(cmd);
    m_logPanel->appendLog("已发送参数命令到下位机（60字节）", LogPanel::INFO);
}

// ============================
//  工具栏操作
// ============================

void MainWindow::onOpenSerial()
{
    QString port = QInputDialog::getText(this, "打开串口", "串口名称（如 COM3）:");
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
    m_logPanel->appendLog("串口已关闭", LogPanel::INFO);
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
    m_logPanel->appendLog("TCP 服务器已停止", LogPanel::INFO);
}

void MainWindow::onToggleDemo()
{
    if (m_demoTimer->isActive()) {
        m_demoTimer->stop();
        ui->actDemo->setChecked(false);
        m_logPanel->appendLog("🎬 演示模式已停止", LogPanel::INFO);
    } else {
        m_demoTimer->start(20);  // 20ms = 50fps
        ui->actDemo->setChecked(true);
        m_logPanel->appendLog("🎬 演示模式已启动（50fps，生成模拟正弦波数据）", LogPanel::INFO);
    }
}

void MainWindow::onDemoTick()
{
    m_demoPhase += 0.1;
    QVector<float> data(8);
    for (int i = 0; i < 8; ++i) {
        data[i] = static_cast<float>(
            qSin(m_demoPhase + i * 0.5) * (i + 1) * 0.5
            + (qrand() % 100) / 500.0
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
}
```

---

## 文件 15：main.cpp（程序入口）

```cpp
#include <QApplication>
#include "mainwindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    // 全局深色风格
    app.setStyleSheet(
        "QMainWindow { background-color: #1E1E1E; }"
        "QWidget { color: #DDD; }"
    );

    MainWindow w;
    w.show();

    return app.exec();
}
```

---

## 附录：文件创建清单

按顺序创建以下文件，每完成一个可单独编译测试：

| # | 文件路径 | 行数 | 所属周 |
|---|---------|------|--------|
| 1 | `RobotDebug.pro` | ~40 | 第1周 |
| 2 | `config.json` | ~22 | 第1周 |
| 3 | `mainwindow.ui` | ~150 | 第1周 |
| 4 | `protocol/protocolparser.h` | ~35 | 第1周 |
| 5 | `protocol/protocolparser.cpp` | ~105 | 第1周 |
| 6 | `data/databuffer.h` | ~40 | 第1周 |
| 7 | `data/databuffer.cpp` | ~60 | 第1周 |
| 8 | `communication/serialworker.h` | ~40 | 第1周 |
| 9 | `communication/serialworker.cpp` | ~70 | 第1周 |
| 10 | `communication/tcpworker.h` | ~50 | 第1周 |
| 11 | `communication/tcpworker.cpp` | ~95 | 第1周 |
| 12 | `communication/communicationmanager.h` | ~50 | 第1周 |
| 13 | `communication/communicationmanager.cpp` | ~125 | 第1周 |
| 14 | `ui/waveformview.ui` | ~30 | 第2周 |
| 15 | `ui/waveformview.h` | ~40 | 第2周 |
| 16 | `ui/waveformview.cpp` | ~115 | 第2周 |
| 17 | `ui/logpanel.ui` | ~30 | 第2周 |
| 18 | `ui/logpanel.h` | ~40 | 第2周 |
| 19 | `ui/logpanel.cpp` | ~80 | 第2周 |
| 20 | `config/configmanager.h` | ~45 | 第3周 |
| 21 | `config/configmanager.cpp` | ~120 | 第3周 |
| 22 | `ui/parameterpanel.ui` | ~430 | 第3周 |
| 23 | `ui/parameterpanel.h` | ~55 | 第3周 |
| 24 | `ui/parameterpanel.cpp` | ~130 | 第3周 |
| 25 | `mainwindow.h` | ~55 | 第4周 |
| 26 | `mainwindow.cpp` | ~220 | 第4周 |
| 27 | `main.cpp` | ~15 | 第4周 |
| - | `qcustomplot.h/cpp` | (下载) | 第1周 |

> 所有 `.ui` 文件**不用手写**：在 Qt Creator 设计模式里拖出来（步骤见《02_逐个文件详解》12.1 和附录C），
> 上面的 XML 只是"拖出来的结果"供对照。`.pro` 的 FORMS 里记得每做完一个就加一行。

> **QCustomPlot 下载地址**：https://www.qcustomplot.com/index.php/download
> 下载后把 `qcustomplot.h` 和 `qcustomplot.cpp` 放到项目根目录即可。
