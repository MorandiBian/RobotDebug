#include "config/configmanager.h"
#include "protocol/protocolparser.h"   // 引用 MAX_DATA_LEN 做编译期一致性检查
#include <QFile>
#include <QSaveFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDebug>
#include <QtEndian>
#include <cassert>
#include <cmath>
#include <cstring>
#include <limits>

// --- 辅助：严格读取一组 PID 参数，避免损坏配置被静默当成 0 ---
static bool parsePidGroup(const QJsonObject &obj, const QString &groupName,
                          PidParams *result, QString *error)
{
    PidParams p;
    auto readNumber = [&](const char *key, float *target) {
        const QJsonValue value = obj.value(QLatin1String(key));
        if (!value.isDouble()) {
            *error = QString("配置项 %1.%2 缺失或不是数字").arg(groupName, key);
            return false;
        }
        const double number = value.toDouble();
        if (!std::isfinite(number)
            || std::abs(number) > std::numeric_limits<float>::max()) {
            *error = QString("配置项 %1.%2 不是有效有限数值").arg(groupName, key);
            return false;
        }
        *target = static_cast<float>(number);
        return true;
    };

    if (!readNumber("kp", &p.kp)
        || !readNumber("ki", &p.ki)
        || !readNumber("kd", &p.kd)
        || !readNumber("target", &p.target)
        || !readNumber("limit", &p.limit)) {
        return false;
    }
    *result = p;
    return true;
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
    // 即使发布包缺少外部 JSON，也有与仓库 config.json 一致的安全默认值。
    m_config.position = {1.0f, 0.1f, 0.01f, 0.0f, 100.0f};
    m_config.velocity = {0.5f, 0.05f, 0.0f, 0.0f, 200.0f};
    m_config.current  = {2.0f, 0.2f, 0.02f, 0.0f, 10.0f};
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

    if (!doc.isObject()) {
        emit errorOccurred("配置文件根节点必须是 JSON 对象: " + path);
        return false;
    }

    const QJsonObject root = doc.object();
    const QJsonValue positionValue = root.value("position");
    const QJsonValue velocityValue = root.value("velocity");
    const QJsonValue currentValue = root.value("current");
    if (!positionValue.isObject() || !velocityValue.isObject() || !currentValue.isObject()) {
        emit errorOccurred("配置文件缺少 position/velocity/current 参数组: " + path);
        return false;
    }

    RobotConfig parsed;
    QString error;
    if (!parsePidGroup(positionValue.toObject(), "position", &parsed.position, &error)
        || !parsePidGroup(velocityValue.toObject(), "velocity", &parsed.velocity, &error)
        || !parsePidGroup(currentValue.toObject(), "current", &parsed.current, &error)) {
        emit errorOccurred(error + ": " + path);
        return false;
    }

    m_config = parsed;
    emit configLoaded(m_config);
    return true;
}

bool ConfigManager::saveToFile(const QString &path)
{
    QJsonObject root;
    root["position"] = pidGroupToJson(m_config.position);
    root["velocity"] = pidGroupToJson(m_config.velocity);
    root["current"]  = pidGroupToJson(m_config.current);

    QJsonDocument doc(root);

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        emit errorOccurred("无法写入配置文件: " + path + "（" + file.errorString() + "）");
        return false;
    }

    const QByteArray json = doc.toJson(QJsonDocument::Indented);
    if (file.write(json) != json.size()) {
        emit errorOccurred("配置文件写入不完整: " + path + "（" + file.errorString() + "）");
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        emit errorOccurred("配置文件提交失败: " + path + "（" + file.errorString() + "）");
        return false;
    }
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
        static_assert(sizeof(float) == sizeof(quint32), "协议要求 32 位 IEEE-754 float");
        quint32 bits = 0;
        std::memcpy(&bits, &v, sizeof(bits));
        bits = qToLittleEndian(bits);
        cmd.append(reinterpret_cast<const char*>(&bits), sizeof(bits));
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
