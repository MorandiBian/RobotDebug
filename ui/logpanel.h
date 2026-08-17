#ifndef LOGPANEL_H
#define LOGPANEL_H

#include <QWidget>
#include<QPlainTextEdit>
#include<QDateTime>

namespace Ui {
class LogPanel;
}

// 日志面板：带颜色、时间戳的滚动日志
// 文本框本体在 logpanel.ui 里拖好（只读/最大行数/样式都是属性）
class LogPanel : public QWidget
{
    Q_OBJECT

public:
    //日志级别
    enum Level{
        INFO,
        WARN,
        ERROR,
        DATA,
        DEBUG
    };

    explicit LogPanel(QWidget *parent = nullptr);
    ~LogPanel() override;

    //增加一条日志（枚举）
    void appendLog(const QString &msg,Level level = INFO);
    //追加一条日志（通用模板）
    void appendLog(const QString &msg,const QString &levelStr);

    //清除日志
    void clear();

    //导出为纯文本文件
    bool saveToFile(const QString &Path);

    //设置最大行数
    void setMaxLines(int n);

private:
    Ui::LogPanel *ui;

    QPlainTextEdit *m_textEdit;
    int m_maxLines = 10000;
};

#endif // LOGPANEL_H














