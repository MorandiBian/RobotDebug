// ============================================================
//  纯串口诊断版 —— 隔离 WiFi/TCP 栈问题用
//  ------------------------------------------------------------
//  与正式版相同的数据上报/参数接收逻辑，但**完全不含 WiFi/TCP**。
//  用途：如果这个版本稳定运行（无 Stack smashing），说明崩溃
//  根源在 WiFi/网络栈；如果它也崩，说明代码本身有内存问题。
//
//  帧格式与正式版完全一致（0xAA 0x55 | CMD | LEN | DATA | CHKSUM）
// ============================================================

#include <Arduino.h>
#include <math.h>

#define UART_BAUD     115200
#define SEND_INTERVAL 20
#define CH_COUNT      8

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
static float pidParams[15];

void sendFrame(byte cmd, const float *data, int count)
{
    byte frame[5 + 4 * CH_COUNT + 1];   // 帧头2+CMD1+LEN2+数据32+校验1 = 38
    int pos = 0;

    frame[pos++] = 0xAA;
    frame[pos++] = 0x55;
    frame[pos++] = cmd;

    uint16_t len = count * 4;
    frame[pos++] = len & 0xFF;
    frame[pos++] = (len >> 8) & 0xFF;

    byte chk = cmd ^ (len & 0xFF) ^ ((len >> 8) & 0xFF);
    for (int i = 0; i < count; i++) {
        memcpy(&frame[pos], &data[i], 4);
        for (int b = 0; b < 4; b++) chk ^= frame[pos + b];
        pos += 4;
    }

    frame[pos++] = chk;
    Serial.write(frame, pos);
}

void handleFrame(byte cmd, const byte *data, uint16_t dataLen)
{
    if (cmd == 0x02) {
        int n = dataLen / 4;
        if (n > 15) n = 15;
        for (int i = 0; i < n; i++) {
            memcpy(&pidParams[i], &data[i * 4], 4);
        }
        Serial.printf("\r\n[ESP32] 收到参数设置帧 (%d 个 float)\r\n", n);
        sendFrame(0x02, nullptr, 0);
        Serial.println("[ESP32] 已应答");
    }
}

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

void setup()
{
    Serial.begin(UART_BAUD);
    delay(200);
    Serial.println("\r\n===== 纯串口诊断版 =====");
    Serial.println("无 WiFi/TCP，50Hz 上报 8 通道数据");
}

void loop()
{
    static unsigned long lastSend = 0;
    static float phase = 0.0f;

    if (millis() - lastSend >= SEND_INTERVAL) {
        phase += 0.1f;
        float ch[CH_COUNT];
        for (int i = 0; i < CH_COUNT; i++) {
            ch[i] = sinf(phase + i * 0.5f) * (i + 1) * 0.5f;
        }
        sendFrame(0x01, ch, CH_COUNT);
        lastSend = millis();
    }

    while (Serial.available() > 0) {
        onRxByte((byte)Serial.read());
    }
}
