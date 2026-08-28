#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QTimer>
#include <QString>

#include "ui/waveformview.h"
#include "ui/parameterpanel.h"
#include "ui/logpanel.h"
#include "communication/ConnectionManager.h"
#include "config/configmanager.h"
#include "data/dataBuffer.h"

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

public:
    // 供调试钩子查询配置加载结果（--screenshot 模式）
    ConfigManager *configManager() const { return m_configMgr; }

private:
    // 连接所有信号槽（非 UI 自动生成的连接）
    void setupConnections();

    Ui::MainWindow *ui;

    // 自定义控件（从 .ui 提升而来，由 ui-> 取得；状态栏标签同理用 ui->statusXxx）
    WaveformView          *m_waveform   = nullptr;
    ParameterPanel        *m_paramPanel = nullptr;
    LogPanel              *m_logPanel   = nullptr;

    // 非 UI 组件（纯代码创建）
    ConnectionManager     *m_commMgr    = nullptr;
    ConfigManager         *m_configMgr  = nullptr;
    DataBuffer            *m_dataBuffer = nullptr;
    QString                m_configPath;

    // 演示模式
    QTimer *m_demoTimer = nullptr;
    double  m_demoPhase = 0.0;

    // 帧率统计
    QTimer *m_fpsTimer = nullptr;
    int     m_fpsCounter = 0;
    int     m_fpsCurrent = 0;

    // === 诊断：定位 fps 波动是"下位机没发"还是"Qt 处理慢" ===
    qint64  m_lastFrameMs = 0;      // 上一帧到达的毫秒时间戳
    int     m_rxBytesThisSec = 0;   // 本秒收到的原始字节数（由 onRawData 累加）
    bool    m_diagEnabled = false;  // 是否启用诊断日志（避免演示模式刷屏）
    bool    m_serialDiagActive = false;
    bool    m_tcpDiagActive = false;
};

#endif // MAINWINDOW_H
