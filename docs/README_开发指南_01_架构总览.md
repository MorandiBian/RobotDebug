# 机器人数据监控与参数调节一体机 — 架构总览

> **文档定位**：介绍项目的分层结构、线程模型、数据流和实现顺序。当前接口和行为以仓库源代码及根目录 README 为准。
> **开发方式**：项目使用 AI 辅助需求梳理、代码审查和测试补充，架构实现、设备联调与结果验证由作者完成。

---

## 第 0 章：在你写任何代码之前

### 0.1 这个项目到底在做什么？

想象一个场景：你有一台机器人（或者一个电机控制板），它通过串口 / 网线连接到你的电脑，
每秒发送 50 次传感器数据（位置、速度、电流等）。你的程序：

1. **接收**这些数据 → 左半边屏幕画成实时波形
2. **右边**显示 PID 参数 → 你修改参数 → 点保存 → 程序把新参数发回机器人

面试时只需要在电脑上跑演示模式（程序自己生成假数据画波形），不需要真机器人。

### 0.2 你需要掌握的 Qt 知识（最少集合）

| 知识点 | 一句话 | 本项目哪里用 |
|--------|--------|-------------|
| **信号与槽** | A 发信号，B 收到后自动执行。用 `connect(A, &A::signal, B, &B::slot)` | 串口收到数据 → 通知主窗口 |
| **QThread + moveToThread** | 把某个 QObject 放到子线程里跑，不卡 UI | 串口/TCP 通信 |
| **布局 QSplitter** | 可拖动分隔条的布局 | 左波形 / 右参数 / 下日志 |
| **QCustomPlot** | 第三方绘图库，比 Qt 自带的 QChart 快 | 左半边波形 |
| **Qt Designer / 提升(Promote)** | 拖拽控件搭界面；自定义控件用"提升为"嵌入 .ui | 所有界面（.ui 文件，全程拖拽，不写布局代码） |
| **JSON (QJsonDocument)** | 结构化文本格式 | config.json 读写 |

### 0.3 架构图——先把这张图印在脑子里

```
┌─ MainWindow（主线程，只管 UI）─────────────────────────────────┐
│                                                               │
│  ┌─ 工具栏 ───────────────────────────────────────────────┐   │
│  │ [串口设置] [TCP设置] [开始/停止] [演示模式] [保存配置]    │   │
│  └────────────────────────────────────────────────────────┘   │
│                                                               │
│  ┌── QSplitter(H) ────────────────────────────────────────┐   │
│  │  ┌─ WaveformView ────┐  ┌─ ParameterPanel ──────────┐  │   │
│  │  │   QCustomPlot     │  │  位置环│速度环│电流环      │  │   │
│  │  │   8条曲线         │  │  Kp: [=====] 1.00        │  │   │
│  │  │   浅色背景         │  │  Ki: [=====] 0.10        │  │   │
│  │  │   缩放/拖拽        │  │  Kd: [=====] 0.01        │  │   │
│  │  │                   │  │  [保存] [发送]            │  │   │
│  │  └───────────────────┘  └────────────────────────────┘  │   │
│  └─────────────────────────────────────────────────────────┘   │
│                                                               │
│  ┌─ LogPanel ──────────────────────────────────────────────┐   │
│  │ [10:30:01] [INFO ] 串口已打开                            │   │
│  │ [10:30:01] [DATA ] CH1=1.23 CH2=4.56                    │   │
│  └─────────────────────────────────────────────────────────┘   │
│                                                               │
│  状态栏: COM3:115200 | TCP:监听中 | 帧率:50fps                │
└───────────────────────────────────────────────────────────────┘

> **💡 UI 怎么搭**：上面整个窗口（工具栏、左右/上下分割条、波形/参数/日志面板）全部用
> **Qt Designer 拖拽完成**，不写一行布局代码。波形图和三个自定义面板通过"提升为 (Promote)"
> 功能放进 .ui 文件。只有"曲线怎么画、滑块怎么联动、信号怎么连"需要写代码。

                    ↑ 信号槽连接 ↑
                    │
┌─ 后台线程层 ──────────────────────────────────────────────────┐
│                                                               │
│  ConnectionManager（总管，也在主线程，负责协调）                │
│       │                                                       │
│       ├── SerialThread ── SerialWorker  ── QSerialPort       │
│       │     (子线程)        (活在子线程)    (串口读写)         │
│       │                                                       │
│       ├── TcpThread ────── TcpWorker ────── QTcpServer       │
│       │     (子线程)        (活在子线程)    (TCP监听/收发)     │
│       │                                                       │
│       ├── ProtocolParser（串口实例，主线程）                    │
│       └── ProtocolParser（TCP实例，主线程）                     │
│             ↑ 两条链路分别维护自己的字节流拼帧状态               │
│             ↓ dataFrameReady 信号 → MainWindow → WaveformView │
│                                                               │
└───────────────────────────────────────────────────────────────┘
```

### 0.4 数据怎么流动？（关键时刻的调用链）

**数据接收路径**（下位机 → 串口 → 波形）：
```
硬件发数据 → QSerialPort::readyRead
  → SerialWorker::onReadyRead()           [子线程]
  → emit dataReceived(QByteArray)
  → ConnectionManager 转交给串口解析器      [主线程]
  → 串口 ProtocolParser 实例的 feedData(data)
  → ProtocolParser 内部拼帧、校验
  → emit dataFrameReady(cmd, channels)
  → MainWindow::onDataFrame(cmd, channels)  [主线程]
  → DataBuffer::append(channels)
  → WaveformView::appendData(channels)      [主线程，可以直接操作UI]
```

**参数发送路径**（UI修改 → 保存 → 发送）：
```
用户在 ParameterPanel 修改 Kp 值
  → 点击 [发送] 按钮
  → ParameterPanel::emit sendRequested(config)
  → MainWindow::onSendConfig(config)
  → ConfigManager::setConfig(config)
  → ConfigManager::saveToFile("config.json")    // 保存到文件
  → ConfigManager::configToCommand()            // 生成二进制帧
  → ConnectionManager::sendCommand(frame)       // 优先串口，否则使用已连接的 TCP
```

---

## 第 1 章：项目文件结构（为什么这样分？）

```
RobotDebug/
│
├── RobotDebug.pro          # 项目配置（告诉 qmake 要编译哪些文件）
├── main.cpp                # 程序入口（5行，基本不改）
├── config.json             # 配置文件（手工创建，放默认PID值）
│
├── mainwindow.h/cpp/ui     # 主窗口（所有组件的胶水）
│
├── qcustomplot.h/cpp       # [下载] QCustomPlot 库
│
├── protocol/               # 协议层 — "数据怎么打包/解包"
│   └── protocolparser.h/cpp
│
├── communication/          # 通信层 — "数据怎么收发"
│   ├── serialworker.h/cpp      # 串口
│   ├── tcpworker.h/cpp         # TCP服务器
│   └── ConnectionManager.h/cpp     # 总管
│
├── config/                 # 配置层 — "JSON怎么读写"
│   └── configmanager.h/cpp
│
├── ui/                     # UI层 — "屏幕上显示什么"
│   ├── waveformview.h/cpp/ui   # 波形图（.ui 里提升 QCustomPlot）
│   ├── parameterpanel.h/cpp/ui # 参数面板（.ui 里全部拖出来）
│   └── logpanel.h/cpp/ui       # 日志面板
│
└── data/                   # 数据层 — "数据怎么存"
    └── databuffer.h/cpp        # 环形缓冲区
```

**为什么要分这么多目录？**

面试老师看到你的项目结构，第一印象就是"这个人有工程意识"。如果把 15 个文件全扔在根目录，
看起来就像大作业。分了目录就是"软件架构"。

还有一个实用原因：**每个文件只做一件事**。当你调试串口问题时，只看 `communication/`
目录就够了，不用翻几千行的 `mainwindow.cpp`。

---

## 第 2 章：开发顺序（跟着做，别跳步）

正确的开发顺序是**从底层到上层**，确保每一步都能单独测试：

| 周次 | 做什么 | 文件 |
|------|--------|------|
| **第1周** | 环境 + 数据层 + 通信层 | `.pro` / `config.json` / `protocolparser` / `serialworker` / `tcpworker` / `ConnectionManager` / `databuffer` |
| **第2周** | UI 组件（用 Designer 拖） | `waveformview` / `logpanel` |
| **第3周** | 配置 + 参数面板（用 Designer 拖） | `configmanager` / `parameterpanel` |
| **第4周** | 主窗口组装 + 联调（用 Designer 拖） | `mainwindow` / 整机测试 |

> 所有 `.ui` 文件都用 Qt Creator 的**设计模式**（双击 .ui 文件）拖拽完成，详见《02_逐个文件详解》附录C。

每个文件的具体写法，请看下一份文档：**《02_逐个文件详解》**。

---

## 第 3 章：编码规范（保持风格一致）

### 3.1 命名规则
```cpp
// 类名：大驼峰
class ProtocolParser { ... };
class SerialWorker { ... };

// 成员变量：m_ 前缀
int m_maxPoints;
QByteArray m_buffer;
QSerialPort *m_serialPort;

// 函数名：小驼峰
void feedData(const QByteArray &data);
bool tryParseFrame();

// 信号名：描述发生了什么
void dataFrameReady(quint8 cmd, QVector<float> channels);
void errorOccurred(const QString &msg);
```

### 3.2 头文件模板（每个 .h 都长这样）
```cpp
#ifndef CLASSNAME_H       // 防止重复包含
#define CLASSNAME_H

#include <必要的Qt头文件>

class MyClass : public QObject
{
    Q_OBJECT              // 用了信号槽就必须写这行！
public:
    explicit MyClass(QObject *parent = nullptr);
    ~MyClass() override;

signals:                  // 信号：只声明不实现
    void mySignal(int value);

public slots:             // 槽：可以被信号触发
    void doSomething();

private:
    int m_someData;
};

#endif // CLASSNAME_H
```

### 3.3 多线程铁律（违反必崩）
```
✅ 允许：子线程中操作 QSerialPort / QTcpSocket
✅ 允许：主线程中操作 QWidget / QCustomPlot
❌ 禁止：子线程中操作任何 QWidget 子类
❌ 禁止：子线程中调用 m_plot->replot()
✅ 正确做法：子线程 emit 信号 → 主线程槽函数操作 UI
```

---

## 第 4 章：下一步

准备好了就开始第 1 周的工作。先告诉我，我一步步指导你：

1. 下载 QCustomPlot
2. 修改 .pro 文件
3. 创建 config.json
4. 写 ProtocolParser
5. ...

每完成一个文件就给我看，我帮你审查。
