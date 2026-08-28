#include "ui/waveformview.h"
#include "ui_waveformview.h"

WaveformView::WaveformView(QWidget *parent)
    :QWidget(parent)
    ,ui(new Ui::WaveformView)
{
    ui->setupUi(this);//当前窗口创建ui的QCustomPlot
    m_plot = ui->plot;//取指针
    if (!m_plot) {
        // .ui 中未正确提升 QCustomPlot 时这里会是 nullptr，
        // 后续 setUpPlot/onRefresh 都会段错误，提前告警并直接返回。
        qWarning("WaveformView: ui->plot is null — 检查 waveformview.ui 是否正确提升 QCustomPlot");
        return;
    }
    setUpPlot();

    //每 100ms 刷新一次（10fps 对人眼足够，比 30ms 减少 70% replot 开销）
    m_refreshTimer = new QTimer(this);
    connect(m_refreshTimer,&QTimer::timeout,
            this,&WaveformView::onRefresh);
    m_refreshTimer->start(100);
}

WaveformView::~WaveformView()
{
    delete ui;
}

void WaveformView::appendData(const QVector<float> &channels)
{
    if (!m_plot || m_graphs.isEmpty()) return;

    // 直接把数据增量写入 QCPGraph 内部容器，
    // 避免 m_dataX/m_dataY 的 O(n) removeFirst 和 onRefresh 的 setData 全量拷贝。
    for(int i = 0;i<channels.size()&&i<8;i++){
        m_graphs[i]->addData(m_pointCount, static_cast<double>(channels[i]));
        // 淘汰超出 maxPoints 的旧数据（O(log n) 二分查找 + 批量删除，远快于 removeFirst）
        if(m_graphs[i]->data()->size() > m_maxPoints){
            m_graphs[i]->data()->removeBefore(m_pointCount - m_maxPoints + 1);
        }
    }
    m_pointCount++;
}

void WaveformView::clear()
{
    if (!m_plot) return;

    for(int i = 0;i < 8;i++){
        m_graphs[i]->data()->clear();
    }
    m_pointCount = 0;
    m_plot->replot();
}

void WaveformView::setChannelVisible(int channel, bool visible)
{
    if(channel <m_graphs.size() && channel >= 0){
        m_graphs[channel]->setVisible(visible);
        m_plot->replot();
    }
}

void WaveformView::setMaxPoints(int n)
{
    m_maxPoints = qMax(1, n);
}

void WaveformView::onRefresh()
{
    // 兜底：m_plot 在构造期判空失败时为 nullptr，避免段错误
    if (!m_plot || m_graphs.size() < 8) return;

    // 实时模式下让 X 轴跟随最新数据；用户拖拽/缩放后暂停跟随，双击恢复。
    if (m_autoFollow && m_pointCount > m_visiblePoints) {
        const double latest = m_pointCount - 1;
        m_plot->xAxis->setRange(latest - m_visiblePoints, latest);
    }

    // 数据已由 appendData 增量写入 QCPGraph，这里只做重绘。
    m_plot->replot();
}



void WaveformView::setUpPlot()
{
    m_plot->setBackground(QBrush(Qt::white));
    m_plot->axisRect()->setBackground(QBrush(QColor(250, 250, 250)));

    // X 轴
    m_plot->xAxis->setBasePen(QPen(Qt::black));
    m_plot->xAxis->setTickPen(QPen(QColor(120, 120, 120)));
    m_plot->xAxis->setSubTickPen(QPen(QColor(180, 180, 180)));
    m_plot->xAxis->setTickLabelColor(Qt::black);
    m_plot->xAxis->setLabel("采样点");
    m_plot->xAxis->setLabelColor(Qt::black);

    // Y 轴
    m_plot->yAxis->setBasePen(QPen(Qt::black));
    m_plot->yAxis->setTickPen(QPen(QColor(120, 120, 120)));
    m_plot->yAxis->setSubTickPen(QPen(QColor(180, 180, 180)));
    m_plot->yAxis->setTickLabelColor(Qt::black);
    m_plot->yAxis->setLabel("数值");
    m_plot->yAxis->setLabelColor(Qt::black);

    // === 交互：水平拖拽 + 水平缩放 ===
    m_plot->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom);
    m_plot->axisRect()->setRangeDrag(Qt::Horizontal);
    m_plot->axisRect()->setRangeZoom(Qt::Horizontal);
    m_plot->setToolTip("拖拽或滚轮缩放可暂停自动跟随，双击恢复实时跟随");
    connect(m_plot, &QCustomPlot::mousePress, this, [this](QMouseEvent *) {
        m_autoFollow = false;
    });
    connect(m_plot, &QCustomPlot::mouseWheel, this, [this](QWheelEvent *) {
        m_autoFollow = false;
    });
    connect(m_plot, &QCustomPlot::mouseDoubleClick, this, [this](QMouseEvent *) {
        m_autoFollow = true;
    });

    // === 图例 ===
    m_plot->legend->setVisible(true);
    m_plot->legend->setTextColor(Qt::black);
    m_plot->legend->setBrush(QBrush(QColor(245, 245, 245, 220)));
    m_plot->legend->setBorderPen(QPen(QColor(160, 160, 160)));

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
    }
    // === 初始范围 ===
    m_plot->xAxis->setRange(0, 500);
    m_plot->yAxis->setRange(-5, 5);
}

























