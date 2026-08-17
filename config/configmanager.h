#ifndef CONFIGMANAGER_H
#define CONFIGMANAGER_H

#include<QObject>
#include<QString>
#include<QByteArray>

struct PidParams{
    float kp = 0.0f;
    float ki = 0.0f;
    float kd = 0.0f;
    float target = 0.0f;
    float limit = 100.0f;
};

//机器人位置、速度、电流环
struct RobotConfig{
    PidParams position;
    PidParams velocity;
    PidParams current;
};

//配置管理器
class ConfigManager : public QObject
{
    Q_OBJECT
public:
    explicit ConfigManager(QObject *parent = nullptr);

    //获取当前内存配置
    RobotConfig config() const;

    //设置当前配置
    void setConfig(const RobotConfig &cfg);

    //从JSON文件中加载配置
    bool loadFromFile(const QString &path);

    //保存配置到JSON文件
    bool saveToFile(const QString &path) const;

    //将当前配置指令化为下位机指令帧
    QByteArray configToCommand() const;


signals:
    //配置i加载完成
    void configLoaded(const RobotConfig &cfg);

    //错误信息
    void errorOccurred(const QString &msg);

private:
    RobotConfig m_config;

};

#endif // CONFIGMANAGER_H















