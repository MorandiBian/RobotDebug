// ============================================================
//  ESP32 测试固件 v3.1 —— 单IO任务架构（修复 connect 阻塞）
//  ------------------------------------------------------------
//  架构（修复 Stack smashing 内存破坏）：
//    appTask   ：只生成 50Hz 数据帧 → 通过 FreeRTOS 队列交给 commTask
//    commTask  ：唯一碰 Serial 和 WiFiClient 的任务
//                （WiFi 连接 + TCP 管理 + 串口/TCP 收发）
//
//  v3.1 改动（相对 v3）：
//    tcpClient.connect() 加 100ms 超时，避免阻塞 commTask 导致 fps 周期归零
//
//  数据内容：8 通道正弦波（模拟传感器数据）
//  PID 参数仅存储不参与计算（如需闭环演示请用 v4 固件）
//
//  帧格式（与上位机 protocolparser.cpp 一致）：
//    0xAA 0x55 | CMD(1) | LEN(2,小端) | DATA(LEN字节) | CHKSUM(1)
//    CMD 0x01 = 数据上报    CMD 0x02 = 参数设置/应答
// ============================================================

#include <Arduino.h>
#include <math.h>
#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>

// 复制 wifi_config.example.h 为 wifi_config.h 并填写本机信息。
// wifi_config.h 已被 .gitignore 排除，避免把真实网络凭据提交到仓库。
#if __has_include("wifi_config.h")
#include "wifi_config.h"
#else
#define WIFI_SSID       ""
#define WIFI_PASSWORD   ""
#define TCP_SERVER_IP   "192.168.1.100"
#define TCP_SERVER_PORT 9527
#endif

#define UART_BAUD     115200
#define SEND_INTERVAL 20          // 上报周期 ms（50Hz）
#define CH_COUNT      8           // 通道数
#define FRAME_MAX     5 + 4 * CH_COUNT + 1   // 最大帧长 38（帧头2+CMD1+LEN2+数据32+校验1）

// --- 待发送帧（队列元素） ---
struct TxFrame {
    byte data[FRAME_MAX];
    byte len;
};
QueueHandle_t txQueue;   // appTask → commTask

// --- 帧解析状态机 ---
enum RxState {
    RX_WAIT_HEAD1, RX_WAIT_HEAD2, RX_WAIT_CMD,
    RX_WAIT_LEN, RX_WAIT_LEN_H, RX_WAIT_DATA, RX_WAIT_CHK
};
static byte rxBuf[128];
static int  rxLen = 0;
static int  rxNeed = 0;
static byte rxCmd = 0;
static uint16_t rxDataLen = 0;
static RxState rxState = RX_WAIT_HEAD1;
static float pidParams[15];   // 收到的 PID 参数（仅存储，不参与数据生成）

WiFiClient tcpClient;
unsigned long lastTcpAttempt = 0;

// ------------------------------------------------------------
//  纯组帧（不发送）—— appTask 用它生成帧
// ------------------------------------------------------------
int makeFrame(byte cmd, const float *data, int count, byte *out)
{
    int pos = 0;
    out[pos++] = 0xAA;
    out[pos++] = 0x55;
    out[pos++] = cmd;

    uint16_t len = count * 4;
    out[pos++] = len & 0xFF;
    out[pos++] = (len >> 8) & 0xFF;

    byte chk = cmd ^ (len & 0xFF) ^ ((len >> 8) & 0xFF);
    for (int i = 0; i < count; i++) {
        memcpy(&out[pos], &data[i], 4);
        for (int b = 0; b < 4; b++) chk ^= out[pos + b];
        pos += 4;
    }
    out[pos++] = chk;
    return pos;
}

// ------------------------------------------------------------
//  直接发送一帧（只在 commTask 内调用——应答帧用）
// ------------------------------------------------------------
void sendFrameNow(byte cmd, const float *data, int count)
{
    byte frame[FRAME_MAX];
    int len = makeFrame(cmd, data, count, frame);

    if (tcpClient.connected()) {
        tcpClient.write(frame, len);
    } else {
        Serial.write(frame, len);
    }
}

// ------------------------------------------------------------
//  处理收到的完整帧（commTask 内）
// ------------------------------------------------------------
void handleFrame(byte cmd, const byte *data, uint16_t dataLen)
{
    if (cmd == 0x02) {
        int n = dataLen / 4;
        if (n > 15) n = 15;
        for (int i = 0; i < n; i++) {
            memcpy(&pidParams[i], &data[i * 4], 4);
        }
        Serial.printf("\r\n[ESP32] 收到参数设置帧 (%d 个 float):\r\n", n);
        static const char *names[] = {
            "pos.kp", "pos.ki", "pos.kd", "pos.target", "pos.limit",
            "vel.kp", "vel.ki", "vel.kd", "vel.target", "vel.limit",
            "cur.kp", "cur.ki", "cur.kd", "cur.target", "cur.limit"
        };
        for (int i = 0; i < n; i++) {
            Serial.printf("  %-10s = %.4f\r\n", names[i], pidParams[i]);
        }
        sendFrameNow(0x02, nullptr, 0);
        Serial.println("[ESP32] 已应答上位机");
    }
}

// ------------------------------------------------------------
//  接收状态机（commTask 内逐字节解析）
// ------------------------------------------------------------
void onRxByte(byte b)
{
    switch (rxState) {
    case RX_WAIT_HEAD1:
        if (b == 0xAA) rxState = RX_WAIT_HEAD2;
        break;
    case RX_WAIT_HEAD2:
        if (b == 0x55) rxState = RX_WAIT_CMD;
        else if (b != 0xAA) rxState = RX_WAIT_HEAD1;
        break;
    case RX_WAIT_CMD:
        rxCmd = b;
        rxState = RX_WAIT_LEN;
        break;
    case RX_WAIT_LEN:
        rxDataLen = b;
        rxState = RX_WAIT_LEN_H;
        break;
    case RX_WAIT_LEN_H:
        rxDataLen |= ((uint16_t)b) << 8;
        if (rxDataLen > 64) {
            rxState = RX_WAIT_HEAD1;
        } else {
            rxLen = 0;
            rxNeed = rxDataLen;
            rxState = RX_WAIT_DATA;
        }
        break;
    case RX_WAIT_DATA:
        if (rxNeed > 0) {
            rxBuf[rxLen++] = b;
            rxNeed--;
            if (rxNeed == 0) rxState = RX_WAIT_CHK;
        }
        break;
    case RX_WAIT_CHK:
    {
        byte chk = rxCmd ^ (rxDataLen & 0xFF) ^ ((rxDataLen >> 8) & 0xFF);
        for (int i = 0; i < rxLen; i++) chk ^= rxBuf[i];
        if (chk == b) {
            handleFrame(rxCmd, rxBuf, rxLen);
        }
        rxState = RX_WAIT_HEAD1;
        break;
    }
    }
}

// ------------------------------------------------------------
//  commTask：唯一的 IO 任务（WiFi + TCP + 串口/TCP 收发）
// ------------------------------------------------------------
void commTask(void *param)
{
    (void)param;

    // ---- WiFi 连接 ----
    if (strlen(WIFI_SSID) > 0) {
        Serial.printf("[ESP32] 正在连接 WiFi %s ...\r\n", WIFI_SSID);
        WiFi.mode(WIFI_STA);
        WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

        unsigned long t0 = millis();
        while (WiFi.status() != WL_CONNECTED && millis() - t0 < 10000) {
            vTaskDelay(pdMS_TO_TICKS(500));
            Serial.print(".");
        }

        if (WiFi.status() == WL_CONNECTED) {
            Serial.printf("\r\n[ESP32] WiFi 已连接，本机 IP: %s\r\n",
                          WiFi.localIP().toString().c_str());
            vTaskDelay(pdMS_TO_TICKS(2000));   // 等网络栈稳定
            lastTcpAttempt = millis();
        } else {
            Serial.printf("\r\n[ESP32] WiFi 连接失败，仅使用串口模式\r\n");
        }
    } else {
        Serial.println("[ESP32] 未配置 wifi_config.h，仅使用串口模式");
    }

    // ---- 主循环：TCP 管理 + 收发（全任务唯一 IO） ----
    for (;;) {
        // 1) TCP 连接管理：未连接时每 5 秒重试
        //    ⚠ 原来用默认超时（~3秒），connect() 阻塞期间 commTask 无法发送串口数据，
        //    导致上位机 fps 周期性归零。改为 100ms 超时，最多阻塞 100ms 不影响串口发送。
        if (WiFi.status() == WL_CONNECTED && !tcpClient.connected()
            && millis() - lastTcpAttempt >= 5000) {
            lastTcpAttempt = millis();
            if (tcpClient.connect(TCP_SERVER_IP, TCP_SERVER_PORT, 100)) {
                Serial.printf("[ESP32] TCP 已连接 %s:%d\r\n", TCP_SERVER_IP, TCP_SERVER_PORT);
            } else {
                Serial.println("[ESP32] TCP 连接失败，5秒后重试");
            }
        }

        // 2) 接收：串口 + TCP → 状态机
        while (Serial.available() > 0) {
            onRxByte((byte)Serial.read());
        }
        if (tcpClient.connected()) {
            while (tcpClient.available() > 0) {
                onRxByte((byte)tcpClient.read());
            }
        }

        // 3) 发送：从队列取帧（appTask 生成），TCP 优先否则串口
        TxFrame f;
        while (xQueueReceive(txQueue, &f, 0) == pdTRUE) {
            if (tcpClient.connected()) {
                tcpClient.write(f.data, f.len);
            } else {
                Serial.write(f.data, f.len);
            }
        }

        vTaskDelay(pdMS_TO_TICKS(1));
    }
}

// ------------------------------------------------------------
//  appTask：只生成数据帧（不碰任何 IO）
//  8 通道正弦波（模拟传感器数据），与 PID 参数无关
// ------------------------------------------------------------
void appTask(void *param)
{
    (void)param;
    unsigned long lastSend = 0;
    float phase = 0.0f;

    for (;;) {
        if (millis() - lastSend >= SEND_INTERVAL) {
            phase += 0.1f;

            float ch[CH_COUNT];
            for (int i = 0; i < CH_COUNT; i++) {
                ch[i] = sinf(phase + i * 0.5f) * (i + 1) * 0.5f;
            }

            TxFrame f;
            f.len = (byte)makeFrame(0x01, ch, CH_COUNT, f.data);
            xQueueSend(txQueue, &f, 0);   // 交给 commTask，满了丢帧不阻塞

            lastSend = millis();
        }
        vTaskDelay(pdMS_TO_TICKS(2));
    }
}

// ------------------------------------------------------------
//  setup / loop
// ------------------------------------------------------------
void setup()
{
    Serial.begin(UART_BAUD);
    delay(200);
    Serial.println("\r\n===== ESP32 测试固件 v3.1 (单IO任务, connect 100ms 超时) =====");
    Serial.printf("串口 %d，50Hz 上报 8 通道正弦波；TCP %s:%d\r\n\r\n",
                  UART_BAUD, TCP_SERVER_IP, TCP_SERVER_PORT);

    txQueue = xQueueCreate(8, sizeof(TxFrame));   // 8 帧缓冲

    // usStackDepth 单位是"字"(4字节)，4096 = 16KB 栈
    xTaskCreatePinnedToCore(commTask, "commTask", 4096, NULL, 1, NULL, 1);
    xTaskCreatePinnedToCore(appTask, "appTask", 4096, NULL, 1, NULL, 1);
}

void loop()
{
    vTaskDelay(pdMS_TO_TICKS(1000));   // 空闲
}
