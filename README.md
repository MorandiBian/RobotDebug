# RobotDebug — 机器人数据监控与参数调节一体机

> 基于 Qt 6 的上位机软件，通过串口/TCP 实时采集下位机（ESP32/STM32/PLC）的传感器数据并绘制 8 通道波形，同时支持在线调节 PID 参数。配套 ESP32 测试固件，无需真实机器人即可完整演示。

![RobotDebug 演示](docs/assets/robotdebug-demo.gif)

---

## 功能特性

### 实时数据采集与可视化
- **8 通道实时波形**：基于 QCustomPlot，支持拖拽缩放；演示/测试数据以 50Hz 生成，绘图区以 10fps 重绘
- **串口/TCP 双链路**：分别使用独立协议解析器；发送时优先串口，串口不可用时使用已连接的 TCP 客户端
- **帧率统计**：状态栏实时显示接收帧率（fps）和活跃连接

### PID 参数在线调节
- **三环串级 PID**：位置环 / 速度环 / 电流环，每环 5 个参数（Kp/Ki/Kd/target/limit）
- **SpinBox + Slider 联动**：滑块拖动即时改变参数，数值精确可控
- **一键发送**：参数打包成二进制帧，并提交到当前活跃的串口或 TCP 链路
- **配置持久化**：参数保存到 `config.json`，下次启动自动加载

### 工程化设计
- **分层架构**：protocol / communication / config / data / ui 五层解耦
- **多线程**：串口和 TCP 各自运行在独立 QThread，主线程只管 UI
- **协议校验**：帧头 + 长度 + 异或校验和，抗噪声能力强
- **日志面板**：彩色分级日志（INFO/WARN/ERROR/DATA/DEBUG），带时间戳并限制最大显示行数

### 演示模式
- 无需下位机即可运行，内置 50Hz 正弦波模拟数据
- 面试/演示场景一键启动，完整展示软件功能

---

## 截图

| 初始化界面 | 演示模式 |
|:--:|:--:|
| ![初始化界面](docs/assets/robotdebug-main.png) | ![演示模式](docs/assets/robotdebug-demo.png) |

![ESP32 串口联调与诊断日志](docs/assets/robotdebug-device.png)

软件主界面分为三个区域：
- **上半部分左侧**：8 通道实时波形（QCustomPlot）
- **上半部分右侧**：PID 参数面板（三个标签页：位置环/速度环/电流环）
- **下半部分**：日志面板（彩色分级，自动滚动）
- **顶部工具栏**：串口设置 / TCP 设置 / 演示模式 / 开始停止
- **底部状态栏**：串口状态 / TCP 状态 / 帧率

---

## 系统架构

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

                    ↑ 信号槽连接 ↑
                    │
┌─ 后台线程层 ──────────────────────────────────────────────────┐
│                                                               │
│  ConnectionManager（总管，主线程，负责协调）                    │
│       │                                                       │
│       ├── SerialThread ── SerialWorker  ── QSerialPort       │
│       │     (子线程)        (活在子线程)    (串口读写)         │
│       │                                                       │
│       ├── TcpThread ────── TcpWorker ────── QTcpServer       │
│       │     (子线程)        (活在子线程)    (TCP监听/收发)     │
│       │                                                       │
│       ├── ProtocolParser（串口实例，主线程）                    │
│       └── ProtocolParser（TCP实例，主线程）                     │
│             ↑ 两个 Worker 分别维护自己的字节流拼帧状态          │
│             ↓ dataFrameReady 信号 → MainWindow → WaveformView │
│                                                               │
└───────────────────────────────────────────────────────────────┘
```

### 数据流

```
下位机发数据 → QSerialPort::readyRead / QTcpSocket::readyRead
  → SerialWorker / TcpWorker              [子线程]
  → emit dataReceived(QByteArray)
  → 对应链路的 ProtocolParser::feedData()  [主线程]
  → ProtocolParser 内部拼帧、校验
  → emit dataFrameReady(cmd, channels)
  → MainWindow::onDataFrame(cmd, channels) [主线程]
  → WaveformView::appendData(channels)     [主线程]
  → QCPGraph::addData() + replot()
```

---

## 目录结构

```
RobotDebug/
│
├── RobotDebug.pro              # qmake 项目配置
├── main.cpp                    # 程序入口
├── mainwindow.h/cpp/ui         # 主窗口（所有组件的胶水）
├── config.json                 # 默认 PID 参数配置
│
├── protocol/                   # 协议层 — 数据打包/解包
│   └── protocolparser.h/cpp
│
├── communication/              # 通信层 — 数据收发
│   ├── serialworker.h/cpp          # 串口（子线程）
│   ├── tcpworker.h/cpp             # TCP 服务器（子线程）
│   └── ConnectionManager.h/cpp     # 通信总管
│
├── config/                     # 配置层 — JSON 读写
│   └── configmanager.h/cpp
│
├── data/                       # 数据层 — 环形缓冲区
│   └── dataBuffer.h/cpp
│
├── ui/                         # UI 层 — 屏幕显示
│   ├── waveformview.h/cpp/ui       # 波形图（提升 QCustomPlot）
│   ├── parameterpanel.h/cpp/ui     # 参数面板
│   └── logpanel.h/cpp/ui           # 日志面板
│
├── qcustomplot.h/cpp           # QCustomPlot 第三方绘图库
│
├── tests/                      # QtTest 核心测试
│
├── docs/                       # 开发指南与 README 素材
│   └── assets/                     # 截图和演示 GIF
│
└── esp32_test/                 # ESP32 下位机测试固件
    ├── robot_esp32_test/           # 完整版（串口+WiFi+TCP）
    └── serial_only_test/           # 纯串口版（无 WiFi/TCP）
```

---

## 快速开始

### 方式一：下载预编译版本（无需编译）

从 [Releases](https://github.com/MorandiBian/RobotDebug/releases) 下载最新发布包，解压后双击 `RobotDebug.exe` 即可运行，无需安装 Qt。点击工具栏「演示模式」按钮即可看到 8 通道正弦波波形。

### 方式二：从源码编译

#### 环境要求
- **Qt 6.10+**（推荐 6.11.1）含模块：`widgets serialport network printsupport`
- **编译器**：MinGW 64bit（推荐 GCC 13+）或 MSVC 2022
- **Qt Creator**（推荐）或命令行 qmake

#### 编译步骤

```bash
# 1. 克隆仓库
git clone https://github.com/MorandiBian/RobotDebug.git
cd RobotDebug

# 2. 用 Qt Creator 打开 RobotDebug.pro
#    选择 MinGW 64bit Kit，点击 Build

# 或命令行编译
qmake RobotDebug.pro
mingw32-make -j4
```

核心协议、配置和环形缓冲测试位于 `tests/`，可在该目录运行：

```bash
qmake RobotDebugTests.pro
mingw32-make -j4
RobotDebugTests.exe
```

#### 运行

```bash
# 编译产物位于 Qt Creator 的构建目录，或命令行构建目录的 debug/release 子目录
# config.json 会被 QMAKE_POST_LINK 自动复制到构建目录
./release/RobotDebug.exe
```

### 方式三：配合 ESP32 下位机联调

1. 用 Arduino IDE 烧录 `esp32_test/robot_esp32_test/robot_esp32_test.ino` 到 ESP32
2. 复制 `wifi_config.example.h` 为 `wifi_config.h`，填写 SSID、密码和上位机 IP
3. 上位机打开串口（选择 ESP32 对应的 COM 口）
4. 即可看到 50Hz 实时数据波形

---

## 通信协议

### 帧格式

```
┌──────────┬───────────┬───────────────┬─────────────────┬──────────┐
│ 帧头(2)  │  CMD(1)   │   LEN(2)     │   DATA(LEN)     │ CHKSUM(1)│
│ 0xAA 0x55│           │ 小端低字节在前 │                 │  XOR     │
└──────────┴───────────┴───────────────┴─────────────────┴──────────┘
```

### 命令字

| CMD | 方向 | 含义 | DATA 内容 |
|-----|------|------|----------|
| `0x01` | 下位机 → 上位机 | 数据上报 | N 个 float（各通道值） |
| `0x02` | 上位机 → 下位机 | 参数设置 | 15 个 float（3 环 × 5 参数） |
| `0x02` | 下位机 → 上位机 | 参数应答 | 空（LEN=0） |

### 校验和算法

从 CMD 字节到 DATA 末尾的所有字节逐个异或：

```cpp
byte chksum = 0;
chksum ^= cmd;
chksum ^= (len & 0xFF);
chksum ^= ((len >> 8) & 0xFF);
for (byte b : data) chksum ^= b;
```

### 参数帧结构（CMD=0x02）

```
位置环：kp | ki | kd | target | limit    (5 个 float, 20 字节)
速度环：kp | ki | kd | target | limit    (5 个 float, 20 字节)
电流环：kp | ki | kd | target | limit    (5 个 float, 20 字节)
共 15 个 float = 60 字节
```

---

## 配置文件

`config.json` 存储默认 PID 参数，程序启动时自动加载：

```json
{
    "position": {
        "kp": 1.0, "ki": 0.1, "kd": 0.01,
        "target": 0.0, "limit": 100.0
    },
    "velocity": {
        "kp": 0.5, "ki": 0.05, "kd": 0.0,
        "target": 0.0, "limit": 200.0
    },
    "current": {
        "kp": 2.0, "ki": 0.2, "kd": 0.02,
        "target": 0.0, "limit": 10.0
    }
}
```

仓库根目录的 `config.json` 是开发/便携运行的初始配置。程序会优先加载用户上次保存的配置；
点击「保存」后，配置会原子写入系统的用户配置目录，避免发布目录只读造成保存失败。
如果外部配置缺失或损坏，程序会使用与上面一致的内置默认值。

---

## ESP32 下位机固件

### robot_esp32_test.ino（完整版）

- 双任务架构：`appTask`（数据生成）+ `commTask`（串口/TCP 收发）
- WiFi 自动连接，TCP 客户端模式
- 串口和 TCP 双通道，TCP 优先
- 收到参数帧后回送应答帧

### serial_only_test.ino（纯串口版）

- 无 WiFi/TCP 依赖，适合快速验证通信
- 单 `loop()` 函数，50Hz 数据上报

### 烧录方法

1. 安装 [Arduino IDE](https://www.arduino.cc/en/software) 并添加 ESP32 开发板支持
2. 打开 `.ino` 文件
3. 选择开发板型号（如 ESP32 Dev Module）
4. 选择对应 COM 口，点击上传

---

## 技术栈

| 组件 | 技术 | 版本 |
|------|------|------|
| 上位机框架 | Qt | 6.10+ |
| 编译器 | MinGW-w64 / GCC | 13+ |
| 绘图库 | QCustomPlot | 2.1+ |
| 构建系统 | qmake | - |
| 下位机 | ESP32 (Arduino Core) | 2.0+ |
| 通信协议 | 自定义二进制帧 | - |
| 配置格式 | JSON (QJsonDocument) | - |

---

## AI 辅助开发说明

本项目在需求梳理、代码审查、边界条件分析和测试用例补充过程中使用了 AI 辅助；系统架构、核心实现、设备联调、测试验证和结果确认由作者完成。

---

## 开发指南

详细开发文档见：
- [架构总览](docs/README_开发指南_01_架构总览.md) — 架构与设计思路
- [逐个文件详解](docs/README_开发指南_02_逐个文件详解.md) — 各模块的实现说明
- [完整代码参考](docs/README_开发指南_03_完整代码参考.md) — 开发过程中的代码参考；当前实现以仓库源代码为准

### 多线程铁律

```
允许：子线程中操作 QSerialPort / QTcpSocket
允许：主线程中操作 QWidget / QCustomPlot
禁止：子线程中操作任何 QWidget 子类
禁止：子线程中调用 m_plot->replot()
正确做法：子线程 emit 信号 → 主线程槽函数操作 UI
```

### 编码规范

- 类名：大驼峰（`ProtocolParser`）
- 成员变量：`m_` 前缀（`m_serialPort`）
- 函数名：小驼峰（`feedData`）
- 信号名：描述发生了什么（`dataFrameReady`）

---

## 发布说明

预编译发布包包含：
- `RobotDebug.exe` — 主程序
- `Qt6Core.dll` / `Qt6Widgets.dll` / `Qt6Gui.dll` / `Qt6SerialPort.dll` / `Qt6Network.dll` / `Qt6PrintSupport.dll` / `Qt6Svg.dll` — Qt 运行时
- `platforms/` / `imageformats/` / `styles/` / `iconengines/` — Qt 插件
- `config.json` — 默认配置

将整个文件夹复制到任意位置，双击 exe 即可运行，无需安装 Qt。最新发布版本见 [Releases](https://github.com/MorandiBian/RobotDebug/releases)。

---

## License

本项目使用 **GPL v3** 许可证（因 QCustomPlot 库为 GPL）。

详见 [LICENSE](LICENSE)。

---

## 作者

**MorandiBian**

如有问题，欢迎在 GitHub Issues 中讨论。
