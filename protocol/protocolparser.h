#ifndef PROTOCOLPARSER_H
#define PROTOCOLPARSER_H

#include<QObject>
#include<QVector>
#include<QByteArray>

class ProtocolParser : public QObject
{
    Q_OBJECT
public:
    //外部传入数据
    explicit ProtocolParser(QObject *parent = nullptr);

    // 帧体 DATA 区最大字节数。ConfigManager 的参数帧为 60（3 环 × 5 float × 4），
    // 给未来扩展留余量取 128。两端共用同一常量，避免再次不一致。
    static constexpr int MAX_DATA_LEN = 128;

    void feedData(const QByteArray &data);
    //清空缓冲区
    void reset();

signals:
    //解析出一帧完整数据
    void dataFrameReady(quint8 cmd,QVector<float> channels);
    //解析数据出错
    void parseError(const QString &errorMsg);

private:
    QByteArray m_buffer;//拼接缓冲区

    static const quint8 FRAME_HEAD1 = 0xAA;
    static const quint8 FRAME_HEAD2 = 0x55;
    //尝试从buffer中取出一帧
    bool tryParseFrame();
    //静态校验函数
    static quint8 calcChecksum(const QByteArray &data,int from,int to);
};

#endif // PROTOCOLPARSER_H
