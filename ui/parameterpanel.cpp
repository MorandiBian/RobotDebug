#include "ui/parameterpanel.h"
#include "ui_parameterpanel.h"
#include <QVBoxLayout>

ParameterPanel::ParameterPanel(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::ParameterPanel)
{
    ui->setupUi(this);   // Designer 拖的所有控件都在这里创建

    // Designer 中三个表单容器原本采用固定 geometry，窗口缩放后会被标签页裁剪。
    // 把它们纳入各自页面的布局，让五行参数始终随可用空间伸缩。
    auto installPageLayout = [](QWidget *page, QWidget *form) {
        auto *layout = new QVBoxLayout(page);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(form);
    };
    installPageLayout(ui->tab,   ui->formLayoutWidget);
    installPageLayout(ui->tab_2, ui->formLayoutWidget_2);
    installPageLayout(ui->tab_3, ui->formLayoutWidget_3);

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
