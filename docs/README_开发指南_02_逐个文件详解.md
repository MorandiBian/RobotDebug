# 机器人数据监控一体机 — 逐个文件详解

> **文档定位**：按模块说明项目的设计思路、Qt 知识点和常见错误。本文保留了部分早期设计名称和示例代码；当前接口及实现以仓库源代码为准。
> **版本提示**：当前版本的通信总管类名为 `ConnectionManager`，串口与 TCP 分别使用独立的 `ProtocolParser`，避免两条字节流互相干扰。

---

## 用到的 Qt 类速查

写代码时如果忘了某个类的用法，在这张表里快速定位：

| 类 | 头文件 | 一句话 | 本项目哪里用 |
|----|--------|--------|-------------|
| `QSerialPort` | `<QSerialPort>` | 串口读写 | SerialWorker |
| `QTcpServer` | `<QTcpServer>` | 监听端口，接受客户端连接 | TcpWorker |
| `QTcpSocket` | `<QTcpSocket>` | TCP 连接，收发数据 | TcpWorker |
| `QThread` | `<QThread>` | 子线程 | CommunicationManager |
| `QByteArray` | `<QByteArray>` | 字节数组（相当于 `vector<uint8_t>`） | 协议解析、通信 |
| `QJsonDocument` | `<QJsonDocument>` | JSON 解析/生成 | ConfigManager |
| `QJsonObject` | `<QJsonObject>` | JSON 对象 `{}` | ConfigManager |
| `QFile` | `<QFile>` | 文件读写 | ConfigManager |
| `QMutex` / `QMutexLocker` | `<QMutex>` | 线程锁 | DataBuffer |
| `QCustomPlot` | `"qcustomplot.h"` | 绘图库 | WaveformView |
| `QCPGraph` | `"qcustomplot.h"` | 一条曲线 | WaveformView |
| `QSplitter` | `<QSplitter>` | 可拖动的分割布局 | MainWindow |
| `QTimer` | `<QTimer>` | 定时器 | WaveformView刷新 / 演示模式 |
| `QDoubleSpinBox` | `<QDoubleSpinBox>` | 浮点数输入框 | ParameterPanel |
| `QSlider` | `<QSlider>` | 滑动条 | ParameterPanel |
| `QTabWidget` | `<QTabWidget>` | 标签页 | ParameterPanel |
| `QPlainTextEdit` | `<QPlainTextEdit>` | 多行文本显示 | LogPanel |
| `QToolBar` | `<QToolBar>` | 工具栏 | MainWindow |
| `QLabel` | `<QLabel>` | 文本/状态显示 | 状态栏 |
| `QComboBox` | `<QComboBox>` | 下拉框 | 串口选择 |
| **Qt Designer（提升）** | (图形工具) | 拖控件搭界面；自定义控件"提升为" | 所有 .ui 文件（全程拖拽，不写布局代码） |

---

## 文件 1：RobotDebug.pro（修改已有文件）

**你要懂什么**：不需要懂 qmake 语法，照抄就行。

**修改什么**：
- 第一行 `QT += widgets` → `QT += widgets serialport network printsupport`
  - `serialport` = QSerialPort
  - `network` = QTcpServer / QTcpSocket
  - `printsupport` = QCustomPlot 依赖的打印模块
- SOURCES 和 HEADERS 中加入后面要创建的所有文件路径
- FORMS 中加入所有 .ui 文件（每搭好一个界面，就把它的 .ui 加进来）：
  ```qmake
  FORMS += \
      mainwindow.ui \
      ui/waveformview.ui \
      ui/parameterpanel.ui \
      ui/logpanel.ui
  ```

**写完后**：在 Qt Creator 中 File → Open File or Project → 选 RobotDebug.pro，能正常打开即可（文件还没创建完会标红，不管它）。

---

## 文件 2：config.json（纯手写）

**你要懂什么**：JSON 语法 — 双引号、逗号、不能有多余的逗号。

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

**说明**：
- `position` 位置环、`velocity` 速度环、`current` 电流环——电机控制常用的三环嵌套
- `kp` 比例系数、`ki` 积分系数、`kd` 微分系数——PID 三参
- `target` 目标值（比如目标位置/速度）
- `limit` 输出限幅（防止输出过大烧电机）

---

## 文件 3：protocol/protocolparser.h（新建）

**你要懂什么**：
- `QByteArray`：Qt 的字节数组，类似 `std::vector<uint8_t>` 但更灵活
- 信号声明：在 `signals:` 块里只写函数签名，**不用写实现**（Qt 的 moc 工具会自动生成）
- `quint8`、`quint16`：Qt 的无符号整数类型，等价于 `uint8_t`、`uint16_t`

**设计思路**：

下位机发来的数据是一串二进制字节流，你需要从中切出一帧一帧的完整数据。帧格式：

```
字节位置:  [0]   [1]   [2]    [3] [4]   [5 ~ 5+len-1]   [最后]
内容:     0xAA  0x55  CMD    LEN(小端)   float数组        CHKSUM
--------  ----- ----- ------ ----------  --------------   ------
长度:      1     1     1      2          len = N×4        1
```

- **CMD** = 命令字。`0x01` 表示数据上报（下位机发来的传感器数据），`0x02` 表示参数应答（下位机收到参数后回执）
- **LEN** = DATA 区的字节数。比如 8 个通道就是 8×4=32 字节，两字节小端存 = `0x20 0x00`
- **CHKSUM** = 从 CMD 到 DATA 末尾所有字节的 XOR（异或）结果。校验帧是否正确。
  - 计算方法：`chk = CMD ^ LEN_low ^ LEN_high ^ DATA[0] ^ DATA[1] ^ ... ^ DATA[N-1]`

**你的任务**：写 `protocolparser.h`，包含：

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

    // 核心方法：喂原始数据进来
    void feedData(const QByteArray &data);

    // 清空缓冲区（断开连接时调用）
    void reset();

signals:
    // 解析出一帧完整数据
    void dataFrameReady(quint8 cmd, QVector<float> channels);
    // 解析出错
    void parseError(const QString &errorMsg);

private:
    QByteArray m_buffer;  // 拼帧缓冲区

    static const quint8 FRAME_HEAD1 = 0xAA;
    static const quint8 FRAME_HEAD2 = 0x55;

    bool tryParseFrame();                         // 尝试从m_buffer解析一帧
    static quint8 calcChecksum(const QByteArray &data, int from, int to);
};

#endif
```

---

## 文件 4：protocol/protocolparser.cpp（实现）

**你要懂什么**：
- `QByteArray::append()` — 追加数据
- `QByteArray::remove(0, n)` — 从开头删除 n 个字节
- `memcpy` — 把原始字节拷贝成 float
- XOR 运算 — C++ 的 `^` 运算符

**核心逻辑 `tryParseFrame()` 的伪代码**：

```
1. 在 m_buffer 中搜索连续的 0xAA 0x55
   ├── 找不到 → 保留最后一个字节（可能是 0xAA 开头），return false
   └── 找到了，在 headIdx：

2. 丢弃 headIdx 之前的垃圾数据

3. 检查长度：m_buffer 至少要有 5 字节（帧头2 + CMD1 + LEN2）
   └── 不够 → return false，等更多数据

4. 读 CMD = m_buffer[2]
   读 LEN = m_buffer[3] | (m_buffer[4] << 8)   // 小端合并

5. 校验 LEN：不能超过 32（8通道×4字节）
   └── 超过 → 发 parseError 信号，跳过帧头，return true 继续找

6. 检查是否收到完整帧：m_buffer.size() >= 2+1+2+LEN+1
   └── 不够 → return false，等更多数据

7. 验证校验和：
   expected = calcChecksum(m_buffer, 2, 2+1+2+LEN-1)
   received = m_buffer[2+1+2+LEN]
   不相等 → 发 parseError，丢弃整帧，return true

8. 解析 DATA 区：
   channelCount = LEN / 4
   循环 channelCount 次，每次 memcpy 4 字节 → float

9. 发 dataFrameReady(cmd, channels) 信号
10. 从 m_buffer 删除本帧，return true
```

**`feedData()` 的逻辑非常简单**：
```cpp
void ProtocolParser::feedData(const QByteArray &data)
{
    m_buffer.append(data);          // 追加到缓冲区
    while (tryParseFrame()) { }     // 一直解析到不够一帧为止
}
```

**`calcChecksum()` 实现**：
```cpp
quint8 ProtocolParser::calcChecksum(const QByteArray &data, int from, int to)
{
    quint8 chk = 0;
    for (int i = from; i <= to && i < data.size(); ++i) {
        chk ^= (quint8)data[i];     // 逐个字节异或
    }
    return chk;
}
```

**自己写的时候注意**：
- 取 `m_buffer[i]` 时强转 `(quint8)`，否则 char 可能是负数
- `memcpy(&floatVar, ptr, 4)` — 确保你的 `float` 是 4 字节（在 MinGW 上是的）
- 帧头搜不到时要保留最后 1 个字节（可能恰好是 0xAA）
- 校验失败后要继续往后找帧头，不要丢掉后面的数据

---

## 文件 5：data/databuffer.h + .cpp（数据缓冲区）

**你要懂什么**：
- `QMutex` — 互斥锁，同一时刻只允许一个线程访问
- `QMutexLocker` — RAII 自动加锁/解锁（构造函数加锁，析构函数解锁）
- `QDateTime::currentMSecsSinceEpoch()` — 获取当前时间戳（毫秒）

**为什么需要这个类？**

数据到来的速度（50fps）和 UI 刷新速度（33fps）不一致。DataBuffer 居中缓冲，波形刷新时从缓冲区取最近的数据。

**你需要定义的 struct**：
```cpp
struct DataPoint {
    qint64 timestamp;          // 毫秒时间戳
    QVector<float> channels;   // 各通道值
};
```

**DataBuffer 类的方法**：
| 方法 | 作用 | 线程安全 |
|------|------|---------|
| `append(DataPoint)` | 追加一个点 | ✅ mutex保护 |
| `getRecent(n)` | 取最近 n 个点 | ✅ mutex保护 |
| `getAll()` | 取全部 | ✅ mutex保护 |
| `count()` | 当前点数 | ✅ mutex保护 |
| `clear()` | 清空 | ✅ mutex保护 |
| `setMaxPoints(n)` | 设最大容量 | ✅ mutex保护 |

**环形缓冲区逻辑**：`append()` 时如果 `m_buffer.size() > m_maxPoints`，就 `removeFirst()` 删最旧的。

**所有公共方法的第一行都写** `QMutexLocker locker(&m_mutex);`，这就是线程安全。

---

## 文件 6：communication/serialworker.h + .cpp（串口线程）

**你要懂什么**：
- `QSerialPort` — 串口操作
- `moveToThread` 模式 — 这是本项目的**最大难点**

### 6.1 moveToThread 模式（务必理解）

Qt 多线程的正确做法不是继承 QThread（那是老式做法，容易出错），而是：

```
1. new 一个 QObject 子类（不带 parent）
2. new 一个 QThread
3. worker->moveToThread(thread)
4. connect(thread, &QThread::finished, worker, &QObject::deleteLater)
5. thread->start()
```

这样 worker 的所有槽函数都在子线程里执行。你在**主线程**中对 worker 发信号，槽函数在**子线程**中运行。

### 6.2 SerialWorker 设计

```
SerialWorker (QObject, 不带 parent)
├── public slots（从主线程通过信号调用）：
│   ├── openPort(portName, baudRate)    → 创建 QSerialPort，打开
│   ├── closePort()                     → 关闭并释放
│   └── sendData(QByteArray)            → 写串口
│
├── signals（发回主线程）：
│   ├── dataReceived(QByteArray)         → 收到原始数据
│   ├── statusChanged(QString)           → 状态变了
│   ├── errorOccurred(QString)           → 出错了
│   ├── portOpened()                     → 成功打开
│   └── portClosed()                     → 已关闭
│
└── private slots：
    └── onReadyRead()                    → 连 QSerialPort::readyRead
```

### 6.3 openPort 的实现要点

```cpp
void SerialWorker::openPort(const QString &portName, int baudRate)
{
    // 如果已经打开了，先关
    if (m_serialPort) {
        m_serialPort->close();
        delete m_serialPort;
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
        emit statusChanged("串口 " + portName + " 已打开");
    } else {
        emit errorOccurred("无法打开串口: " + m_serialPort->errorString());
        delete m_serialPort;
        m_serialPort = nullptr;
    }
}
```

### 6.4 onReadyRead 实现

```cpp
void SerialWorker::onReadyRead()
{
    QByteArray data = m_serialPort->readAll();
    emit dataReceived(data);
}
```

就这么简单。关键是这个函数跑在子线程，所以 `readAll()` 不阻塞 UI。

---

## 文件 7：communication/tcpworker.h + .cpp（TCP 线程）

**你要懂什么**：
- `QTcpServer` — 监听端口，有新连接时发 `newConnection()` 信号
- `QTcpSocket` — 一个 TCP 连接，收发数据

### 7.1 设计

我们采用 **TCP Server 模式**：程序监听一个端口，下位机作为客户端连过来。
这是机器人领域常见的模式——程序是"地面站"，机器人主动连接。

```
TcpWorker (QObject, 不带 parent)
├── public slots：
│   ├── startServer(port)           → 创建 QTcpServer，listen
│   ├── stopServer()                → 断连，释放
│   └── sendToClient(QByteArray)    → 发给已连接的下位机
│
├── signals：
│   ├── dataReceived(QByteArray)
│   ├── clientConnected(QString addr)
│   ├── clientDisconnected()
│   ├── statusChanged(QString)
│   └── errorOccurred(QString)
│
└── private slots：
    ├── onNewConnection()            → 接受新连接
    ├── onReadyRead()                → 读数据
    └── onClientDisconnected()       → 客户端断开
```

### 7.2 startServer 要点

```cpp
void TcpWorker::startServer(int port)
{
    m_server = new QTcpServer();
    connect(m_server, &QTcpServer::newConnection,
            this, &TcpWorker::onNewConnection);

    if (m_server->listen(QHostAddress::Any, port)) {
        emit statusChanged("TCP 服务器已在端口 " + QString::number(port) + " 监听");
    } else {
        emit errorOccurred("TCP 监听失败: " + m_server->errorString());
    }
}
```

### 7.3 onNewConnection 要点

```cpp
void TcpWorker::onNewConnection()
{
    if (m_clientSocket) {
        // 单连接模式：拒绝新连接
        QTcpSocket *rejected = m_server->nextPendingConnection();
        rejected->disconnectFromHost();
        rejected->deleteLater();
        return;
    }

    m_clientSocket = m_server->nextPendingConnection();
    connect(m_clientSocket, &QTcpSocket::readyRead,
            this, &TcpWorker::onReadyRead);
    connect(m_clientSocket, &QTcpSocket::disconnected,
            this, &TcpWorker::onClientDisconnected);

    emit clientConnected(m_clientSocket->peerAddress().toString());
    emit statusChanged("客户端已连接: " + m_clientSocket->peerAddress().toString());
}
```

### 7.4 sendToClient 要点

```cpp
void TcpWorker::sendToClient(const QByteArray &data)
{
    if (m_clientSocket && m_clientSocket->state() == QAbstractSocket::ConnectedState) {
        m_clientSocket->write(data);
        m_clientSocket->flush();
    } else {
        emit errorOccurred("无客户端连接，发送失败");
    }
}
```

---

## 文件 8：communication/communicationmanager.h + .cpp（通信总管）

**你要懂什么**：你需要把前面两个 Worker 的创建、moveToThread、信号连接全部在这里完成。

### 8.1 设计

```
CommunicationManager (QObject, 在主线程)
├── 拥有 SerialThread + SerialWorker
├── 拥有 TcpThread + TcpWorker
├── 拥有 ProtocolParser（主线程）
│
├── 对外接口：
│   ├── startSerial(port, baud) / stopSerial()
│   ├── startTcpServer(port) / stopTcpServer()
│   └── sendCommand(QByteArray)
│
└── 内部连接：
    SerialWorker::dataReceived  ──→ ProtocolParser::feedData
    TcpWorker::dataReceived     ──→ ProtocolParser::feedData
    ProtocolParser::dataFrameReady ──→ 转发出去
```

### 8.2 构造函数模板（重点！）

```cpp
CommunicationManager::CommunicationManager(QObject *parent)
    : QObject(parent)
{
    // --- 创建协议解析器（在主线程） ---
    m_parser = new ProtocolParser(this);

    // --- 创建串口线程 ---
    m_serialThread = new QThread(this);
    m_serialWorker = new SerialWorker;   // ⚠️ 不要传 parent！
    m_serialWorker->moveToThread(m_serialThread);

    connect(m_serialThread, &QThread::finished,
            m_serialWorker, &QObject::deleteLater);
    connect(m_serialWorker, &SerialWorker::dataReceived,
            m_parser, &ProtocolParser::feedData);
    // ... 状态/错误信号也要连接转发

    m_serialThread->start();

    // --- 创建 TCP 线程（同理） ---
    m_tcpThread = new QThread(this);
    m_tcpWorker = new TcpWorker;         // ⚠️ 不要传 parent！
    m_tcpWorker->moveToThread(m_tcpThread);

    connect(m_tcpThread, &QThread::finished,
            m_tcpWorker, &QObject::deleteLater);
    connect(m_tcpWorker, &TcpWorker::dataReceived,
            m_parser, &ProtocolParser::feedData);

    m_tcpThread->start();

    // --- 转发解析结果 ---
    connect(m_parser, &ProtocolParser::dataFrameReady,
            this, &CommunicationManager::dataFrameReady);
    connect(m_parser, &ProtocolParser::parseError,
            this, [this](const QString &msg) {
                emit logMessage(msg, "WARN");
            });
}
```

### 8.3 startSerial / sendCommand 怎么实现

因为 worker 在子线程，你不能直接调它的方法。你需要**发信号**让它执行。

Qt 的 `connect` + `emit` 搭配 `AutoConnection`（默认连接类型），会自动把信号调用**排队**到 worker 所在的线程：

```cpp
// 错误的做法 ❌ ：
void CommunicationManager::startSerial(const QString &port, int baud)
{
    m_serialWorker->openPort(port, baud);  // 这在主线程执行！串口操作会卡UI！
}

// 正确做法 ✅ ：用信号槽机制触发
// 在 .h 文件中声明一个信号：
signals:
    void requestSerialOpen(const QString &port, int baud);

// 在构造函数中连接：
connect(this, &CommunicationManager::requestSerialOpen,
        m_serialWorker, &SerialWorker::openPort);

// 在 startSerial 中 emit：
void CommunicationManager::startSerial(const QString &port, int baud)
{
    emit requestSerialOpen(port, baud);  // 槽在子线程执行
}
```

**但是有个简化方案**：`QMetaObject::invokeMethod`，可以不声明额外的信号：

```cpp
void CommunicationManager::startSerial(const QString &port, int baud)
{
    QMetaObject::invokeMethod(m_serialWorker, "openPort",
                              Qt::QueuedConnection,
                              Q_ARG(QString, port),
                              Q_ARG(int, baud));
}
```

两种方式都可以，前者类型安全（编译期检查），后者简短。建议用**前者**（多写一个信号，但不会因为拼错方法名翻车）。

---

## 文件 9：ui/waveformview.h + .cpp + .ui（波形显示）

**你要懂什么**：
- QCustomPlot 基本用法
- QTimer 定时刷新
- Qt Designer 的"提升为"（把第三方控件放进 .ui）

> **套路**：界面（.ui）用 Designer 拖，代码只负责"画"。QCustomPlot 是第三方控件，
> Designer 控件箱里没有它——先拖一个空白 QWidget，再右键"提升为 QCustomPlot"。

### 9.1 整体设计

```
WaveformView : QWidget
├── .ui 文件 waveformview.ui        ← Designer 拖出来
│   └── QCustomPlot *plot           ← 空白 QWidget 提升为 QCustomPlot
│
├── QVector<QCPGraph*> m_graphs  // 8条曲线
├── QVector<QVector<double>> m_dataX[8], m_dataY[8]  // 每条曲线的数据
├── QTimer *m_refreshTimer       // 30ms 定时刷新
│
├── appendData(QVector<float>)   // 主窗口调这个追加数据
├── clear()
├── setChannelVisible(ch, bool)
│
└── private slots:
    └── onRefresh()              // 定时器触发：setData + replot
```

### 9.2 第一步：用 Designer 搭界面（2 分钟）

1. **文件 → 新建文件或项目 → Qt → Qt Designer Form**，模板选 **Widget**（不是 Main Window），
   保存到 `ui/waveformview.ui`（文件名必须与类名一致）。
   ⚠️ **大坑**：这个模板生成的类名默认是 `Form`（生成 `ui_Form.h`，不是你想要的）。
   新建后切到**文本模式**，把第一行 `<class>Form</class>` 和根控件的 `name="Form"`
   都改成你的类名（如 `WaveformView`），再切回设计模式继续拖。否则 `#include "ui_waveformview.h"` 编译失败。
2. 从控件箱"容器"组拖一个 **Widget** 到画布。
3. 右键它 → **提升为…** → 类名 `QCustomPlot`，头文件 `qcustomplot.h` → 确定。
   （画布上显示红框占位符是正常的——Designer 设计时渲染不了第三方控件，运行时就出来了。）
4. 按 **F2** 把对象名改成 `plot`。
5. 右键画布空白 → **布局 → 栅格布局**，让 plot 撑满整个窗口。
6. 保存。界面搭完，一共拖了 1 个控件。

> 编辑模式的切换：双击 `.ui` 文件进入设计模式（拖拽），点左侧的"编辑"图标回到代码编辑。

### 9.3 setupPlot() — 初始化 QCustomPlot（纯代码部分）

控件从 .ui 来，构造函数先 `ui->setupUi(this)` 再取指针；setupPlot() 只留"画"的部分：

```cpp
WaveformView::WaveformView(QWidget *parent)
    : QWidget(parent)
{
    ui->setupUi(this);        // ← 创建 .ui 里拖好的控件
    m_plot = ui->plot;        // ← 拿 QCustomPlot 指针（uic 自动生成这个成员）
    setupPlot();              // ← 下面的外观、曲线、交互设置

    m_refreshTimer = new QTimer(this);
    connect(m_refreshTimer, &QTimer::timeout, this, &WaveformView::onRefresh);
    m_refreshTimer->start(30);
}

void WaveformView::setupPlot()
{
    // === 外观：深色主题 ===
    m_plot->setBackground(QBrush(QColor(30, 30, 30)));           // 全黑背景
    m_plot->axisRect()->setBackground(QBrush(QColor(40, 40, 40))); // 绘图区深灰

    // X轴
    m_plot->xAxis->setBasePen(QPen(Qt::white));
    m_plot->xAxis->setTickPen(QPen(Qt::gray));
    m_plot->xAxis->setTickLabelColor(Qt::lightGray);
    m_plot->xAxis->setLabel("采样点");

    // Y轴
    m_plot->yAxis->setBasePen(QPen(Qt::white));
    m_plot->yAxis->setTickPen(QPen(Qt::gray));
    m_plot->yAxis->setTickLabelColor(Qt::lightGray);
    m_plot->yAxis->setLabel("数值");

    // === 交互 ===
    m_plot->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom);
    m_plot->axisRect()->setRangeDrag(Qt::Horizontal);   // 只水平拖
    m_plot->axisRect()->setRangeZoom(Qt::Horizontal);    // 只水平缩放

    // === 图例 ===
    m_plot->legend->setVisible(true);
    m_plot->legend->setTextColor(Qt::lightGray);
    m_plot->legend->setBrush(QBrush(QColor(50, 50, 50, 200)));

    // === 8条曲线 ===
    QColor colors[] = {
        QColor(255, 80, 80),    // 红
        QColor(80, 160, 255),   // 蓝
        QColor(80, 255, 80),    // 绿
        QColor(255, 180, 50),   // 橙
        QColor(200, 80, 255),   // 紫
        QColor(50, 255, 255),   // 青
        QColor(255, 130, 180),  // 粉
        QColor(255, 255, 80),   // 黄
    };
    QString names[] = {"CH1","CH2","CH3","CH4","CH5","CH6","CH7","CH8"};

    for (int i = 0; i < 8; ++i) {
        QCPGraph *graph = m_plot->addGraph();
        graph->setPen(QPen(colors[i], 1.2));
        graph->setName(names[i]);
        m_graphs.append(graph);
        m_dataX.append(QVector<double>());
        m_dataY.append(QVector<double>());
    }

    // === 初始范围 ===
    m_plot->xAxis->setRange(0, 500);  // 显示最近500个点
    m_plot->yAxis->setRange(-5, 5);
}
```

> **`.h` 里要照 mainwindow.h 的模式加两行**（否则编译报错）：
> `namespace Ui { class WaveformView; }` 和成员 `Ui::WaveformView *ui;`
> （构造函数里写 `ui(new Ui::WaveformView)`，析构函数里写 `delete ui;`）
> `m_plot` 不再是 `new` 出来的，其余代码一行不用改。

### 9.4 appendData — 追加数据点

```cpp
void WaveformView::appendData(const QVector<float> &channels)
{
    for (int i = 0; i < channels.size() && i < 8; ++i) {
        m_dataX[i].append(m_pointCount);
        m_dataY[i].append(channels[i]);

        // 限制数据量（否则内存无限增长）
        if (m_dataX[i].size() > m_maxPoints) {
            m_dataX[i].removeFirst();
            m_dataY[i].removeFirst();
        }
    }
    m_pointCount++;

    // 注意：这里不调用 replot！由定时器统一刷新
}
```

### 9.5 onRefresh — 定时刷新

```cpp
void WaveformView::onRefresh()
{
    for (int i = 0; i < 8; ++i) {
        m_graphs[i]->setData(m_dataX[i], m_dataY[i], true);
        // 第三个参数 true = 数据已经被排序（X轴递增，因是采样序号）
    }
    m_plot->replot();
}
```

**为什么不每来一个点就 replot？** 数据可能每秒来 50 次，每次 `replot()` 约 5-20ms，
一秒会消耗 250-1000ms 在绘图上，UI 就卡了。用定时器 30ms 刷一次，每次批处理多个新数据点。

---

## 文件 10：ui/logpanel.h + .cpp + .ui（日志面板）

**你要懂什么**：
- `QPlainTextEdit` 多行文本
- HTML 颜色标签 `<font color="...">`

### 10.1 用 Designer 搭界面（1 分钟）

1. 新建 Qt Designer Form → **Widget** → 保存为 `ui/logpanel.ui`。
2. 从控件箱"输入部件"组拖一个 **QPlainTextEdit** 到画布，按 F2 改名 `textEdit`。
3. 属性编辑器设置：
   - `readOnly` → 勾选（日志只读，不能编辑）
   - `maximumBlockCount` → 10000（最多保留 1 万行，旧的自动删，不用写代码）
   - `styleSheet` → 深色样式：
     ```
     QPlainTextEdit { background-color: rgb(30,30,30); color: rgb(200,200,200);
                      font-family: 'Consolas','Courier New',monospace; font-size: 12px; }
     ```
4. 右键画布空白 → **布局 → 栅格布局**。
5. 构造函数里 `ui->setupUi(this);` 之后写 `m_textEdit = ui->textEdit;`。

```
LogPanel : QWidget
├── .ui 文件 logpanel.ui
│   └── QPlainTextEdit *textEdit  // 只读 + 最多10000行（属性里设好）
├── int m_maxLines = 10000
│
├── appendLog(msg, level)        // 追加一条日志
├── appendLog(msg, "INFO")       // 字符串版重载
├── clear()
└── saveToFile(path)             // 导出为纯文本（去掉HTML标签）
```

> **简化**：全代码版里"行数超了手动删最旧行"那段可以删掉——`maximumBlockCount` 属性自动干这件事。

### 10.2 appendLog 实现思路

```cpp
void LogPanel::appendLog(const QString &msg, Level level)
{
    // 1. 生成时间戳
    QString timestamp = QDateTime::currentDateTime().toString("hh:mm:ss.zzz");

    // 2. 根据级别选颜色和标签
    QString color, tag;
    switch (level) {
    case INFO:  color = "#00FF00"; tag = "INFO "; break;
    case WARN:  color = "#FFAA00"; tag = "WARN "; break;
    case ERROR: color = "#FF4444"; tag = "ERROR"; break;
    case DATA:  color = "#00CCFF"; tag = "DATA "; break;
    case DEBUG: color = "#888888"; tag = "DEBUG"; break;
    }

    // 3. 拼接 HTML
    QString html = QString("<font color='%1'>[%2] [%3] %4</font><br>")
                       .arg(color, timestamp, tag, msg.toHtmlEscaped());
    // toHtmlEscaped() 把 < > & 转义，防止日志内容当成 HTML 解析

    // 4. 追加
    m_textEdit->moveCursor(QTextCursor::End);
    m_textEdit->insertHtml(html);

    // 5. 行数限制
    if (m_textEdit->document()->lineCount() > m_maxLines) {
        QTextCursor cursor = m_textEdit->textCursor();
        cursor.movePosition(QTextCursor::Start);
        cursor.movePosition(QTextCursor::Down, QTextCursor::KeepAnchor,
                            m_textEdit->document()->lineCount() - m_maxLines);
        cursor.removeSelectedText();
    }
}
```

> **可删**：上面第 5 步的"行数限制"整段可以删掉——`.ui` 里已经设置了
> `maximumBlockCount = 10000`，QPlainTextEdit 自己会控制行数，效果完全一样。

### 10.3 appendLog 字符串重载

方便调用方直接传字符串：

```cpp
void LogPanel::appendLog(const QString &msg, const QString &levelStr)
{
    Level lv = INFO;
    if (levelStr == "WARN")  lv = WARN;
    if (levelStr == "ERROR") lv = ERROR;
    if (levelStr == "DATA")  lv = DATA;
    if (levelStr == "DEBUG") lv = DEBUG;
    appendLog(msg, lv);
}
```

---

## 文件 11：config/configmanager.h + .cpp（配置管理）

**你要懂什么**：
- `QJsonDocument`、`QJsonObject` 读写
- `QFile` 文件操作
- float 转 `QByteArray`（二进制序列化）

### 11.1 数据结构

```cpp
struct PidParams {
    float kp = 0.0f;
    float ki = 0.0f;
    float kd = 0.0f;
    float target = 0.0f;
    float limit = 100.0f;
};

struct RobotConfig {
    PidParams position;
    PidParams velocity;
    PidParams current;
};
```

### 11.2 读 JSON

核心 API：
```cpp
QFile file(path);
file.open(QIODevice::ReadOnly);
QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
QJsonObject root = doc.object();
QJsonObject posObj = root["position"].toObject();
float kp = posObj["kp"].toDouble();   // JSON 里只有 double，转成 float
```

### 11.3 写 JSON

核心 API：
```cpp
QJsonObject group;
group["kp"] = params.kp;
group["ki"] = params.ki;
// ...

QJsonObject root;
root["position"] = groupPos;
root["velocity"] = groupVel;
root["current"]  = groupCur;

QJsonDocument doc(root);
QFile file(path);
file.open(QIODevice::WriteOnly);
file.write(doc.toJson(QJsonDocument::Indented));
```

### 11.4 序列化为下位机命令（configToCommand）

把 3 组 × 5 参数 × 4 字节 = 60 字节打包成二进制帧：

```
帧格式: 0xAA 0x55 0x02 0x3C [60字节float数据] [CHKSUM]
参数顺序: pos.kp, pos.ki, pos.kd, pos.target, pos.limit,
          vel.kp, vel.ki, vel.kd, vel.target, vel.limit,
          cur.kp, cur.ki, cur.kd, cur.target, cur.limit
```

实现技巧：
```cpp
QByteArray ConfigManager::configToCommand()
{
    QByteArray cmd;
    cmd.append((char)0xAA);
    cmd.append((char)0x55);
    cmd.append((char)0x02);  // CMD=参数设置
    quint16 len = 60;  // 15个float × 4字节
    cmd.append((char)(len & 0xFF));
    cmd.append((char)(len >> 8));

    // 辅助 lambda
    auto appendFloat = [&](float v) {
        cmd.append((const char*)&v, 4);
    };

    const auto &c = m_config;
    appendFloat(c.position.kp); appendFloat(c.position.ki);
    appendFloat(c.position.kd); appendFloat(c.position.target);
    appendFloat(c.position.limit);
    // ... velocity 和 current 同理

    // 校验和
    quint8 chk = 0;
    for (int i = 2; i < cmd.size(); ++i) chk ^= (quint8)cmd[i];
    cmd.append((char)chk);

    return cmd;
}
```

---

## 文件 12：ui/parameterpanel.h + .cpp + .ui（参数面板）

**你要懂什么**：
- `QTabWidget` 标签页
- `QDoubleSpinBox` 浮点输入框
- `QSlider` 滑动条
- **SpinBox + Slider 联动**（小心死循环！）
- Qt Designer 的表单布局、标签页加页

> 这个面板最复杂，但**90% 的工作是拖拽**。代码只剩：滑块联动绑定 + 取数据/填数据。

### 12.1 用 Designer 拖出来（照着做，约 20 分钟）

新建 Qt Designer Form → **Widget** → 保存为 `ui/parameterpanel.ui`。然后：

**第 1 步：搭整体骨架**
1. 从"显示部件"拖一个 QLabel，文字 `PID 参数配置`，对象名 `lblTitle`，
   属性 styleSheet 填：`font-size: 16px; font-weight: bold; color: #DDD; padding: 5px;`
2. 再拖一个 QLabel，文字 `拖动滑块或直接输入数值修改参数`（text 属性里按回车换行成两行），
   对象名 `lblHint`，勾选 `wordWrap`，styleSheet 填：`color: #888; padding: 5px;`
3. 从"容器"组拖一个 **QTabWidget**，对象名 `tabWidget`。
4. 从"按钮"组拖两个 QPushButton：`btnSave`（文字 `💾 保存到文件`）、`btnSend`（文字 `📤 发送到下位机`）。
5. 框选所有控件 → 工具栏点"**垂直布局**"（变成一列）；再从控件箱"纵向弹簧"组拖一个
   **Vertical Spacer** 放到最底部（把按钮顶到上面、多余空间留给弹簧）。
6. 右键画布空白 → **布局 → 栅格布局**，把整个表单锁进布局。

**第 2 步：QTabWidget 加 3 页**
- 点 tabWidget 标签栏右侧的 **+** 号，加到 3 页。
- 双击每页的标签文字，改成：`位置环` / `速度环` / `电流环`。
  （当前编辑哪一页，画布上该页会出现虚线框。）

**第 3 步：在"位置环"页拖一行参数（Kp 为例）**
1. 点"位置环"标签，选中这一页。
2. 依次拖 3 个控件到页面上：QLabel（文字 `Kp:`）、QDoubleSpinBox、QSlider。
3. 框选 QDoubleSpinBox 和 QSlider → 工具栏"**水平布局**" → 它俩变成一行（spin 在左，slider 在右）。
4. 再框选 QLabel 和这一行 → 右键 → **布局 → 表单布局** → 变成表单的一行：`Kp: [spin] [slider]`。
5. 按 F2 依次改对象名：`posSpinKp`、`posSliderKp`。
6. 属性设置（选中控件，在属性编辑器里改）：
   - `posSpinKp`：`decimals`=4，`maximum`=10，`singleStep`=0.01
   - `posSliderKp`：`maximum`=10000　← **默认只有 99，必须改！**
7. 同样方法加 Ki、Kd（对象名 `posSpinKi`/`posSliderKi`、`posSpinKd`/`posSliderKd`），
   再加两行没有滑块的：目标值 `posSpinTarget`（范围 -10000~10000，2 位小数）、
   限幅值 `posSpinLimit`（范围 0~10000，2 位小数）。
   （新增的控件拖到表单上后，按住拖动就能放进对应的格子位置。）

**第 4 步：速度环、电流环页照抄**
- 速度环：`velSpinKp`/`velSliderKp`…（Kp 最大 5，Ki 最大 2，Kd 最大 0.5）
- 电流环：`curSpinKp`/`curSliderKp`…（Kp 最大 10，Ki 最大 5，Kd 最大 1）

> 三个环的取值范围（maximum）直接写在 Designer 属性里，代码不用管。
> **对象名规则** = 环缩写(pos/vel/cur) + Spin/Slider + 参数名(Kp/Ki/Kd/Target/Limit)：

| 环 | Kp | Ki | Kd | 目标值 | 限幅值 |
|----|----|----|----|--------|--------|
| 位置环 | posSpinKp / posSliderKp | posSpinKi / posSliderKi | posSpinKd / posSliderKd | posSpinTarget | posSpinLimit |
| 速度环 | velSpinKp / velSliderKp | velSpinKi / velSliderKi | velSpinKd / velSliderKd | velSpinTarget | velSpinLimit |
| 电流环 | curSpinKp / curSliderKp | curSpinKi / curSliderKi | curSpinKd / curSliderKd | curSpinTarget | curSpinLimit |

拖完保存，这一节就算完成了。运行预览（Ctrl+R）看看效果。

### 12.2 SpinBox + Slider 联动（重要！）

Slider 范围固定 0~10000；SpinBox 的范围（maximum）在 Designer 属性里设好了
（位置环 Kp 最大 10 等）。换算关系：`SpinBox值 = Slider值 / 10000 × 范围`。

构造函数里先把 .ui 的控件指针收进 PidWidgets，再把 9 对 spin+slider 全部绑定：

```cpp
ParameterPanel::ParameterPanel(QWidget *parent)
    : QWidget(parent), ui(new Ui::ParameterPanel)
{
    ui->setupUi(this);          // ← Designer 拖的所有控件都在这里创建

    // 把 .ui 里的控件指针收进 PidWidgets 结构，load/collect 才好批量处理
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

    // 9 对 SpinBox + Slider 全部绑定联动（目标值/限幅值只有 SpinBox，不用绑）
    bindSpinBoxSlider(ui->posSpinKp, ui->posSliderKp);
    bindSpinBoxSlider(ui->posSpinKi, ui->posSliderKi);
    bindSpinBoxSlider(ui->posSpinKd, ui->posSliderKd);
    // ... 速度环、电流环同理（vel* / cur*）

    // 按钮：点击时收集 UI 当前值并发出信号
    connect(ui->btnSave, &QPushButton::clicked, this,
            [this]() { emit saveRequested(collectConfig()); });
    connect(ui->btnSend, &QPushButton::clicked, this,
            [this]() { emit sendRequested(collectConfig()); });
}

// 绑定一对：两个方向都要连接，用 blockSignals 防止循环触发
void ParameterPanel::bindSpinBoxSlider(QDoubleSpinBox *spin, QSlider *slider)
{
    const double maxVal = spin->maximum();   // 范围从 Designer 属性里读，不用再传参

    // Slider → SpinBox
    connect(slider, &QSlider::valueChanged, this, [spin, maxVal](int v) {
        spin->blockSignals(true);            // 阻断回传
        spin->setValue(v / 10000.0 * maxVal);
        spin->blockSignals(false);
    });

    // SpinBox → Slider
    connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [slider, maxVal](double v) {
        slider->blockSignals(true);
        slider->setValue((int)(v / maxVal * 10000));
        slider->blockSignals(false);
    });
}
```

**为什么要 `QOverload<double>::of(...)`？**
QDoubleSpinBox 有两个 `valueChanged` 信号：`valueChanged(double)` 和 `valueChanged(QString)`。编译器分不清你要哪个，需要用 `QOverload` 明确指定。

> **`.h` 变化**：不再需要 setupUi() / createPidGroup() 这些"搭界面"的私有函数（界面在 .ui 里了），
> 但要加 `namespace Ui { class ParameterPanel; }` 和成员 `Ui::ParameterPanel *ui;`
> （构造函数 `ui(new Ui::ParameterPanel)`，析构 `delete ui;`）。
> `PidWidgets` 结构保留；`bindSpinBoxSlider` 不再传范围参数（从 `spin->maximum()` 读）。

### 12.3 loadConfig / collectConfig

```cpp
// 从配置加载到 UI
void ParameterPanel::loadConfig(const RobotConfig &cfg)
{
    loadGroup(m_positionWidgets, cfg.position);
    loadGroup(m_velocityWidgets, cfg.velocity);
    loadGroup(m_currentWidgets,  cfg.current);
}

// 从 UI 收集配置
RobotConfig ParameterPanel::collectConfig() const
{
    RobotConfig cfg;
    cfg.position = collectGroup(m_positionWidgets);
    cfg.velocity = collectGroup(m_velocityWidgets);
    cfg.current  = collectGroup(m_currentWidgets);
    return cfg;
}
```

---

## 文件 13：mainwindow.h + .cpp + .ui（主窗口，最后写）

**你要懂什么**：前面的所有类 + Designer 的"提升为"和 QSplitter（附录C）。

### 13.1 用 Designer 搭布局（不写一行布局代码）

双击 `mainwindow.ui` 进入设计模式，照着做：

**① 工具栏**
QMainWindow 模板自带一条工具栏占位。**双击工具栏空白处**输入按钮文字回车，
弹出"新建 Action"对话框（勾选"在工具栏上显示"）。依次建 5 个 Action，对象名：
`actSerialOpen`（🔌 打开串口）/ `actSerialClose`（⏹ 关闭串口）/
`actTcpStart`（🌐 启动TCP）/ `actTcpStop`（⏹ 停止TCP）/ `actDemo`（🎬 演示模式）。
Action 统一管理在右下角 **Action 编辑器**里（改名字、拖动排序、右键插入分隔符）。

**② 左右分割**
从控件箱"容器"组拖一个 **Splitter (Horizontal)** 到中央区域；
往里拖两个普通 **Widget**；右键各自 **提升为…**：
`WaveformView`（头文件 `ui/waveformview.h`）和 `ParameterPanel`（头文件 `ui/parameterpanel.h`）；
F2 改对象名 `waveformView`、`parameterPanel`。

**③ 上下分割**
再拖一个 **Splitter (Vertical)** 到中央区域，把刚才的水平 Splitter **拖进**垂直分割条的上格；
再往下一格拖一个 Widget，提升为 `LogPanel`（头文件 `ui/logpanel.h`），改名 `logPanel`。
最后把垂直 Splitter 整个拖进 centralWidget 并铺满（右键中央空白 → 栅格布局）。

**④ 初始比例 7:3 / 8:2**
分割条默认五五开。选中波形控件 → 属性编辑器 → `sizePolicy` → **Horizontal Stretch 填 7**；
参数面板填 3；日志面板 → **Vertical Stretch 填 2**。
（运行后分割条仍可手动拖动，这个数字只决定初始比例。）

**⑤ 状态栏**
点一下窗口底部的状态栏（选中变蓝），从控件箱拖 3 个 QLabel 进去：
`statusSerial`（串口: 未连接）、`statusTcp`（TCP: 未监听）、`statusFps`（帧率: 0 fps）。

**⑥ 窗口属性**
选中对象检视器顶部的 MainWindow 根节点 → `windowTitle` 填 `机器人数据监控与参数调节一体机 v1.0`，
`geometry` 宽 1400 高 900。

保存。**布局全部完成，代码里一个 QSplitter 都不写**。构造函数只剩"取控件 + 连信号"：

```cpp
MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), ui(new Ui::MainWindow)
{
    ui->setupUi(this);   // ← Designer 拖的工具栏/分割条/三个面板/状态栏标签全在这里创建

    // 提升的自定义控件：uic 自动生成了 ui->waveformView 等成员，直接取
    m_waveform   = ui->waveformView;
    m_paramPanel = ui->parameterPanel;
    m_logPanel   = ui->logPanel;

    // 非 UI 组件（纯代码创建）
    m_commMgr    = new CommunicationManager(this);
    m_configMgr  = new ConfigManager(this);
    m_dataBuffer = new DataBuffer(5000, this);

    // 状态栏标签文字（标签本身在 .ui 里拖好了，这里只改文字）
    ui->statusSerial->setText("串口: 未连接");
    ui->statusTcp->setText("TCP: 未监听");
    ui->statusFps->setText("帧率: 0 fps");

    setupConnections();   // 见 13.2 的信号槽清单
    m_configMgr->loadFromFile("config.json");
}
```

### 13.2 信号槽连接清单

| # | 信号 | → | 槽 | 说明 |
|---|------|---|-----|------|
| 1 | `m_commMgr::dataFrameReady` | → | `this::onDataFrame` | 收到完整一帧 → 推入缓冲+波形 |
| 2 | `m_commMgr::logMessage` | → | `m_logPanel::appendLog` | 通信层日志 |
| 3 | `m_paramPanel::saveRequested` | → | `this::onSaveConfig` | 保存按钮 |
| 4 | `m_paramPanel::sendRequested` | → | `this::onSendConfig` | 发送按钮 |
| 5 | `m_configMgr::configLoaded` | → | `m_paramPanel::loadConfig` | 配置加载完成 → UI |
| 6 | `m_configMgr::errorOccurred` | → | `m_logPanel::appendLog` | 配置错误 → 日志 |
| 7 | 工具栏按钮 | → | 对应槽函数 | 串口打开/TCP启动/停止/演示 |

### 13.3 几个关键槽

```cpp
// 收到数据帧
void MainWindow::onDataFrame(quint8 cmd, QVector<float> channels)
{
    if (cmd == 0x01) {  // 数据上报
        m_dataBuffer->append(channels);
        m_waveform->appendData(channels);
        m_fpsCounter++;  // 帧率统计
    }
    // cmd == 0x02 是参数应答，可以记日志
}

// 保存配置
void MainWindow::onSaveConfig(const RobotConfig &cfg)
{
    m_configMgr->setConfig(cfg);
    if (m_configMgr->saveToFile("config.json")) {
        m_logPanel->appendLog("配置已保存到 config.json", LogPanel::INFO);
    }
}

// 发送参数到下位机
void MainWindow::onSendConfig(const RobotConfig &cfg)
{
    m_configMgr->setConfig(cfg);
    QByteArray cmd = m_configMgr->configToCommand();
    m_commMgr->sendCommand(cmd);
    m_logPanel->appendLog("已发送参数命令到下位机", LogPanel::INFO);
}
```

### 13.4 演示模式

```cpp
// 构造函数中
m_demoTimer = new QTimer(this);
connect(m_demoTimer, &QTimer::timeout, this, &MainWindow::onDemoTick);

// 切换演示模式
void MainWindow::onToggleDemo()
{
    if (m_demoTimer->isActive()) {
        m_demoTimer->stop();
        m_logPanel->appendLog("演示模式已停止", LogPanel::INFO);
    } else {
        m_demoTimer->start(20);  // 20ms = 50fps
        m_logPanel->appendLog("演示模式已启动", LogPanel::INFO);
    }
}

// 生成假数据
void MainWindow::onDemoTick()
{
    m_demoPhase += 0.1;
    QVector<float> data(8);
    for (int i = 0; i < 8; ++i) {
        data[i] = sin(m_demoPhase + i * 0.5) * (i + 1) * 0.5
                + (qrand() % 100) / 500.0;
    }
    m_dataBuffer->append(data);
    m_waveform->appendData(data);
}
```

---

## 附录A：常见编译错误与解决

| 错误信息 | 原因 | 解决 |
|---------|------|------|
| `undefined reference to vtable` | .h 里有 `Q_OBJECT` 但没被 moc 处理 | 确保 .h 在 .pro 的 HEADERS 中，重新 qmake |
| `unresolved external symbol QCustomPlot::...` | 没链接 qcustomplot.cpp | 确保 `qcustomplot.cpp` 在 SOURCES 中 |
| `QSerialPort: No such file` | 没加 serialport 模块 | .pro 第一行加 `serialport` |
| `QOverload not found` | Qt 版本问题 | `#include <QOverload>` 或用 `static_cast` |

## 附录B：调试技巧

1. **看日志**：所有错误通过 LogPanel 输出，先检查日志
2. **qDebug() 打印**：`qDebug() << "收到" << data.size() << "字节";` → 在 Qt Creator 的"应用程序输出"窗口查看
3. **用演示模式隔离问题**：如果串口连不上，先开演示模式确认波形/参数/日志都正常
4. **分模块测试**：写完 Parser 就写个简单 main 测试它，不要等全部写完再测

---

## 附录C：Qt Designer 必会操作手册（照做就行）

本文档所有界面都用 Designer 拖出来。以下操作贯穿全程，遇到不会的回来查。

### C.1 新建 .ui 文件
**文件 → 新建文件或项目 → 选择模板页选 Qt → Qt Designer Form** → 模板选 **Widget**。
文件名必须与类名一致（`waveformview.ui` 对应 class `WaveformView`），uic 靠文件名生成 `ui_xxx.h`。

> ⚠️ **必做**：该模板生成的类名默认是 `Form`。新建后立刻切到**文本模式**
> （点代码编辑图标，或在 .ui 上右键 → 打开方式 → 纯文本），把
> `<class>Form</class>` 和根控件 `name="Form"` 改成你的类名（如 `WaveformView`），
> 再切回设计模式继续拖。忘了改 → `ui_waveformview.h` 不存在 → 编译失败。

### C.2 认识设计模式界面
双击 .ui 文件进入设计模式，四个面板：
- **控件箱**（左侧）：所有可拖控件，按组分类：布局、按钮、容器（Splitter、TabWidget…）、输入部件、显示部件
- **画布**（中间）：拖拽目标，所见即所得
- **对象检视器**（右上）：控件树，点谁选谁
- **属性编辑器**（右下）：当前选中控件的所有属性
（下方还有"**Action 编辑器**"和"信号槽编辑器"两个页签）

### C.3 改对象名（F2）
选中控件按 **F2**（或属性编辑器里改 `objectName`）。对象名决定代码里的 `ui->对象名`。
本项目命名规则：`环缩写 + 控件类型 + 参数名`，如 `posSpinKp`、`velSliderKi`。

### C.4 布局三件套（Layout）
先选中控件（单点选一个；多选：按住 Ctrl 点，或画布上拖框框选），再点工具栏右侧的布局按钮：
- **水平布局**：一排（spin + slider 一行）
- **垂直布局**：一列（整个面板从上到下）
- **栅格布局**：填满画布（最常用，搭完界面最后一步锁整个表单）
- **表单布局**：label + 控件两列对齐（参数面板每行参数）

布局可以嵌套：先框选 spin 和 slider → 水平布局 → 再和 label 一起 → 表单布局。
**没套布局的控件在窗口拉伸时不会动**，这是新手最常见的问题。

### C.5 提升为（Promote）——自定义控件进 Designer
QCustomPlot（第三方）和 WaveformView 等（自己写的类）都不在控件箱里，方法：
1. 从控件箱拖一个普通 **Widget** 到画布
2. 右键 → **提升为…**
3. 类名填类名，头文件填相对路径（`qcustomplot.h` 或 `ui/waveformview.h`）
4. 确定后，对象检视器里就显示为你的类名

设计时显示**红框占位符是正常的**（Designer 不认识第三方控件），运行时就渲染出来了。
被提升的类必须能被 uic 编译（构造函数有 `QWidget *parent = nullptr` 默认参数）。

### C.6 QSplitter 分割条
控件箱"容器"组有 **Splitter (Horizontal)** 和 **Splitter (Vertical)**。
把控件拖进分割条（出现蓝色插入条时松手）。运行时可拖动分隔条。
初始比例：选中里面的控件 → 属性编辑器 `sizePolicy` → Horizontal/Vertical Stretch 填数字
（7:3 就填 7 和 3）。分割条可以嵌套（垂直里面放水平）。

### C.7 QTabWidget 加页
拖 QTabWidget 到画布 → 点标签栏右侧的 **+** 号加页 → 双击标签文字改标题。
编辑某一页时先点那一页的标签（画布上该页出现虚线框），再往里面拖控件。

### C.8 工具栏 Action
**双击工具栏空白处**输入文字回车 → 弹出"新建 Action"对话框（勾选"在工具栏上显示"）。
所有 Action 在右下角 Action 编辑器里统一管理：改名、拖动排序、右键插入分隔符。
代码里 `connect(ui->actSerialOpen, &QAction::triggered, ...)` 连接。

### C.9 状态栏放控件
点一下窗口底部的状态栏（选中后变蓝），再从控件箱拖 QLabel 进去即可。

### C.10 常用属性速查
| 属性 | 作用 | 本项目 |
|------|------|--------|
| objectName | 代码里的名字（ui->xxx） | posSpinKp 等 |
| text | 显示文字 | 💾 保存到文件 |
| maximum / minimum | 数值范围（SpinBox） | 位置环 Kp 最大 10 |
| decimals | 小数位数（SpinBox） | 4 |
| singleStep | 每次点箭头增减多少 | 0.01 |
| readOnly | 只读 | 日志框：勾选 |
| maximumBlockCount | 最多保留行数（QPlainTextEdit） | 10000 |
| wordWrap | 自动换行 | hint 标签：勾选 |
| styleSheet | 样式（深色主题） | 见各文件 |
| sizePolicy → Stretch | 分割条初始比例 | 7 / 3 / 2 |

### C.11 预览
按 **Ctrl+R** 在设计模式直接预览当前表单（不用编译）。窗口左上角还有"预览带样式"的按钮。

### C.12 常见"拖坏了"怎么救
- **控件重叠乱跑** → 多半是没套布局。选中它们 → 栅格布局重新锁一遍。
- **窗口拉伸控件不动** → 没套布局，同上。
- **编译报 `xxx.ui not found` 或 `ui_xxx.h not found`** → .pro 的 FORMS 里没加这个 .ui（见文件 1）。
- **改动不生效** → 保存 .ui 后 Qt Creator 自动重新生成 ui_xxx.h；没生效就重新构建一下。
- **提升的控件在 Designer 里显示红框** → 正常现象，别慌（C.5）。
