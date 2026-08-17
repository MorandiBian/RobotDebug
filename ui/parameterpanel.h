#ifndef PARAMETERPANEL_H
#define PARAMETERPANEL_H

#include <QWidget>
#include<QDoubleSpinBox>
#include<QSlider>
#include"config/configmanager.h"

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

    Ui::ParameterPanel *ui;

    PidWidgets m_positionWidgets;
    PidWidgets m_velocityWidgets;
    PidWidgets m_currentWidgets;
};

#endif // PARAMETERPANEL_H
