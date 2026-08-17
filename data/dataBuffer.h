#ifndef DATABUFFER_H
#define DATABUFFER_H

#include<QObject>
#include<QVector>
#include<QMutex>
#include<QDateTime>

//单采样点
struct DataPoint{
    qint64 timestamp; //毫秒时间戳
    QVector<float> channels; //各通道值
};

//线程安全-->环形数据缓冲区
//用 head 索引实现的真正环形缓冲区，append/getRecent 都是 O(1) 入队淘汰，
//不再用 QVector::removeFirst（O(n) 每帧移动全部元素）。
class DataBuffer : public QObject
{
    Q_OBJECT
public:
    explicit DataBuffer(int maxPoints = 5000,QObject *parent = nullptr);

    //全部线程安全
    //追加一个数据
    void append(const QVector<float> &channels);

    //取最近n个点
    QVector<DataPoint> getRecent(int n) const;

    //取全部数据点
    QVector<DataPoint> getAll() const;

    //当前缓冲的点数
    int count() const;

    //清空缓冲区
    void clear();

    //设置最大容量
    void setMaxPoints(int n);

private:
    QVector<DataPoint> m_buffer;   // 固定大小，预分配 maxPoints 个槽
    int m_head = 0;                // 下一个写入位置（环形指针）
    int m_count = 0;               // 当前有效元素数（0 ~ m_maxPoints）
    int m_maxPoints;
    mutable QMutex m_mutex;

    // 把逻辑索引 i（0=最旧）转换为物理索引
    inline int physicalIndex(int i) const { return (m_head + i) % m_maxPoints; }
};

#endif // DATABUFFER_H
