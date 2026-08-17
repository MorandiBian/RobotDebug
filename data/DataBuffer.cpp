#include"data/DataBuffer.h"


DataBuffer::DataBuffer(int maxPoints, QObject *parent)
    :QObject(parent),
    m_maxPoints(qMax(1, maxPoints))
{
    // 预分配固定大小的槽位，后续 append 不再触发重分配
    m_buffer.reserve(m_maxPoints);
}

void DataBuffer::append(const QVector<float> &channels)
{
    QMutexLocker locker(&m_mutex);

    DataPoint point;
    point.timestamp = QDateTime::currentMSecsSinceEpoch();
    point.channels = channels;

    if (m_count < m_maxPoints) {
        // 缓冲区还没满，直接追加
        if (m_buffer.size() < m_maxPoints) {
            m_buffer.append(point);
        } else {
            m_buffer[m_count] = point;
        }
        m_count++;
    } else {
        // 缓冲区已满，覆盖最旧元素（head 指向最旧）
        m_buffer[m_head] = point;
        m_head = (m_head + 1) % m_maxPoints;
    }
    // 全程 O(1)，不再有 removeFirst 的 O(n) 移动
}

QVector<DataPoint> DataBuffer::getRecent(int n) const
{
    QMutexLocker locker(&m_mutex);

    QVector<DataPoint> result;
    int take = qMin(n, m_count);
    result.reserve(take);
    // 最旧元素在 head，最近 take 个从 head + (m_count - take) 开始
    int start = (m_head + m_count - take) % m_maxPoints;
    for (int i = 0; i < take; ++i) {
        result.append(m_buffer[(start + i) % m_maxPoints]);
    }
    return result;
}

QVector<DataPoint> DataBuffer::getAll() const
{
    QMutexLocker locker(&m_mutex);

    QVector<DataPoint> result;
    result.reserve(m_count);
    for (int i = 0; i < m_count; ++i) {
        result.append(m_buffer[physicalIndex(i)]);
    }
    return result;
}

int DataBuffer::count() const
{
    QMutexLocker locker(&m_mutex);
    return m_count;
}

void DataBuffer::clear()
{
    QMutexLocker locker(&m_mutex);
    m_buffer.clear();
    m_head = 0;
    m_count = 0;
    m_buffer.reserve(m_maxPoints);
}

void DataBuffer::setMaxPoints(int n)
{
    QMutexLocker locker(&m_mutex);
    m_maxPoints = qMax(1, n);

    // 容量变化时简化处理：清空重建（setMaxPoints 不是热路径，通常只在初始化时调用）
    // 保留旧数据需要按旧容量重映射索引，复杂度不值得；清空最安全。
    m_buffer.clear();
    m_buffer.reserve(m_maxPoints);
    m_head = 0;
    m_count = 0;
}
