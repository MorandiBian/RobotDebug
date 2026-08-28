#ifndef WAVEFORMVIEW_H
#define WAVEFORMVIEW_H

#include <QWidget>
#include<QVector>
#include<QTimer>
#include"qcustomplot.h"

namespace Ui {
class WaveformView;
}

class WaveformView : public QWidget
{
    Q_OBJECT

public:
    explicit WaveformView(QWidget *parent = nullptr);
    ~WaveformView() override;

    //追加数据点
    void appendData(const QVector<float> &channels);

    //清空数据
    void clear();

    //设置曲线是否可见
    void setChannelVisible(int channel,bool visible);

    //设置最大显示点数
    void setMaxPoints(int n);

private slots:
    //定时刷新画面
    //m_refreshTimer触发
    void onRefresh();

private:
    void setUpPlot();

    Ui::WaveformView *ui;

    QCustomPlot *m_plot;
    QVector<QCPGraph*>m_graphs;//8条曲线
    // 数据直接由 QCPGraph 内部容器管理（addData/removeBefore 增量更新），
    // 不再自己维护 m_dataX/m_dataY，消除每次 setData 的全量拷贝和 removeFirst 的 O(n)。

    QTimer *m_refreshTimer;
    int m_pointCount = 0;//当前采样点数目，以X轴为基准
    int m_maxPoints = 5000;//每条曲线最多保留点数
    int m_visiblePoints = 500; // 自动跟随时显示的采样点数
    bool m_autoFollow = true;  // 拖拽/缩放暂停，双击恢复

};

#endif // WAVEFORMVIEW_H














