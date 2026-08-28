#include "protocolparser.h"
#include <cstring>

ProtocolParser::ProtocolParser(QObject *parent)
    :QObject(parent)
{
}

void ProtocolParser::feedData(const QByteArray &data)
{
    m_buffer.append(data);
    // 一直解析到不够一帧为止
    // feedData 已在主线程执行（SerialWorker::dataReceived 跨线程 QueuedConnection 到主线程），
    // 这里直接同步 emit dataFrameReady（DirectConnection），onDataFrame 立即执行。
    // 改造 1+2 后 onDataFrame 已是 O(log n)，同步处理 N 帧不再是瓶颈。
    while(tryParseFrame())
    {
    }
}

void ProtocolParser::reset()
{
    m_buffer.clear();
}

bool ProtocolParser::tryParseFrame()
{
    int headIdx = -1;
    for(int i =0;i<m_buffer.size()-1;++i){
        if((quint8)m_buffer[i] == FRAME_HEAD1&&(quint8)m_buffer[i+1]==FRAME_HEAD2){
            headIdx = i;
            break;
        }

    }

    //如果找不到帧头，考虑可能末尾是 0xAA（下一帧的帧头首字节），
    //只在这种情况下保留它，避免把无关字节留在 buffer 里反复扫描。
    if(headIdx == -1){
        if(!m_buffer.isEmpty() && (quint8)m_buffer.back() == FRAME_HEAD1){
            quint8 last = (quint8)m_buffer.back();
            m_buffer.clear();
            m_buffer.append((char)last);
        } else {
            m_buffer.clear();
        }
        return false;
    }

    //找到帧头，丢弃帧头headIdx之前数据
    m_buffer.remove(0,headIdx);

    //检查最小长度-->包括至少 帧头：2 | CMD：1 | LEN：2  2+1+2=5
    if(m_buffer.size()<5){
        return false;
    }

    //没有问题则为CMD和LEN初始化
    quint8 CMD = (quint8)m_buffer[2];
    //小端合并
    const quint16 LEN = static_cast<quint16>(static_cast<quint8>(m_buffer[3]))
                        | (static_cast<quint16>(static_cast<quint8>(m_buffer[4])) << 8);

    //校验LEN上限（MAX_DATA_LEN 在 .h 中定义，ConfigManager 与解析端共用）；
    //且必须是4的倍数（否则float解析会截断）
    if(LEN > MAX_DATA_LEN || LEN % 4 != 0){
        emit parseError("数据长度非法（超出上限或不是4的倍数）");
        //跳过当前帧头，寻找下一帧
        m_buffer.remove(0,2);
        return true;
    }

    //判断是否收到完整帧 -->2+1+2+LEN +1
    int totalFrameLen = 2+1+2+LEN+1;
    if(m_buffer.size()<totalFrameLen){
        return false;
    }

    //校验和验证
    quint8 expectedChk =calcChecksum(m_buffer,2,2+2+1+LEN-1);
    quint8 recvChk = (quint8)m_buffer[2+1+2+LEN];
    if(expectedChk != recvChk){
        emit parseError("校验和错误");
        //只跳过帧头 2 字节重新搜索下一帧头。
        m_buffer.remove(0,2);
        return true;
    }

    //解析DATA区float
    QVector<float>channels;
    int channelCount = LEN/4;
    int dataStart = 2+1+2;
    channels.reserve(channelCount);
    for(int ch =0;ch<channelCount;++ch){
        float val;
        memcpy(&val,m_buffer.constData()+dataStart+ch*4,4);
        channels.push_back(val);
    }

    //向上发送信号（直接 emit，同线程 DirectConnection，onDataFrame 立即执行）
    emit dataFrameReady(CMD,channels);

    //删除已经处理完毕的整帧
    m_buffer.remove(0,totalFrameLen);
    return true;
}

quint8 ProtocolParser::calcChecksum(const QByteArray &data, int from, int to)
{
    quint8 chk = 0;
    //逐个字节异或
    for(int i =from;i<=to;++i){
        chk ^=(quint8)data[i];
    }
    return chk;
}
