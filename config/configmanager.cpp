#include "config/configmanager.h"
#include "protocol/protocolparser.h"   // 引用 MAX_DATA_LEN 做编译期一致性检查
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDebug>
#include <cassert>

// --- 辅助：从 JSON 对象读取一组 PID 参数 ---
static PidParams parsePidGroup(const QJsonObject &obj)
{
    PidParams p;
    p.kp     = static_cast<float>(obj["kp"].toDouble(0.0));
    p.ki     = static_cast<float>(obj["ki"].toDouble(0.0));
    p.kd     = static_cast<float>(obj["kd"].toDouble(0.0));
    p.target = static_cast<float>(obj["target"].toDouble(0.0));
    p.limit  = static_cast<float>(obj["limit"].toDouble(100.0));
    return p;
}

// --- 辅助：将一组 PID 参数写入 JSON 对象 ---
static QJsonObject pidGroupToJson(const PidParams &p)
{
    QJsonObject obj;
    obj["kp"]     = static_cast<double>(p.kp);
    obj["ki"]     = static_cast<double>(p.ki);
    obj["kd"]     = static_cast<double>(p.kd);
    obj["target"] = static_cast<double>(p.target);
    obj["limit"]  = static_cast<double>(p.limit);
    return obj;
}

ConfigManager::ConfigManager(QObject *parent)
    : QObject(parent)
{
}

RobotConfig ConfigManager::config() const
{
    return m_config;
}

void ConfigManager::setConfig(const RobotConfig &cfg)
{
    m_config = cfg;
}

bool ConfigManager::loadFromFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        emit errorOccurred("无法打开配置文件: " + path);
        return false;
    }

    QByteArray data = file.readAll();
    file.close();

    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        emit errorOccurred("JSON 解析错误: " + parseError.errorString());
        return false;
    }

    QJsonObject root = doc.object();

    m_config.position = parsePidGroup(root["position"].toObject());
    m_config.velocity = parsePidGroup(root["velocity"].toObject());
    m_config.current  = parsePidGroup(root["current"].toObject());

    emit configLoaded(m_config);
    return true;
}

bool ConfigManager::saveToFile(const QString &path) const
{
    QJsonObject root;
    root["position"] = pidGroupToJson(m_config.position);
    root["velocity"] = pidGroupToJson(m_config.velocity);
    root["current"]  = pidGroupToJson(m_config.current);

    QJsonDocument doc(root);

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        // const 方法中不能 emit，用 qDebug 代替
        qDebug() << "无法写入配置文件:" << path;
        return false;
    }

    file.write(doc.toJson(QJsonDocument::Indented));
    file.close();
    return true;
}

QByteArray ConfigManager::configToCommand() const
{
    QByteArray cmd;

    // 帧头 + CMD
    cmd.append((char)0xAA);
    cmd.append((char)0x55);
    cmd.append((char)0x02);  // CMD = 参数设置

    // LEN = 15 个 float × 4 = 60
    constexpr quint16 len = 60;
    // 编译期一致性检查：发送端帧长不能超过解析端上限，否则下位机回传时会被丢弃
    static_assert(len <= ProtocolParser::MAX_DATA_LEN,
                  "ConfigManager 帧长超过 ProtocolParser::MAX_DATA_LEN，参数应答帧会被丢弃");
    cmd.append((char)(len & 0xFF));
    cmd.append((char)(len >> 8));

    // 辅助：追加一个 float 的 4 字节原始数据
    auto appendFloat = [&](float v) {
        cmd.append(reinterpret_cast<const char*>(&v), 4);
    };

    const auto &c = m_config;

    // 位置环: kp, ki, kd, target, limit
    appendFloat(c.position.kp);
    appendFloat(c.position.ki);
    appendFloat(c.position.kd);
    appendFloat(c.position.target);
    appendFloat(c.position.limit);

    // 速度环
    appendFloat(c.velocity.kp);
    appendFloat(c.velocity.ki);
    appendFloat(c.velocity.kd);
    appendFloat(c.velocity.target);
    appendFloat(c.velocity.limit);

    // 电流环
    appendFloat(c.current.kp);
    appendFloat(c.current.ki);
    appendFloat(c.current.kd);
    appendFloat(c.current.target);
    appendFloat(c.current.limit);

    // 校验和：从 CMD（索引2）到帧尾 XOR
    quint8 chk = 0;
    for (int i = 2; i < cmd.size(); ++i) {
        chk ^= static_cast<quint8>(cmd[i]);
    }
    cmd.append(static_cast<char>(chk));

    return cmd;
}