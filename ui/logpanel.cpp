#include "ui/logpanel.h"
#include "ui_logpanel.h"
#include <QFile>
#include <QTextStream>
#include <QTextCursor>
#include <QTextBlock>

LogPanel::LogPanel(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::LogPanel)
{
    ui->setupUi(this);
    // 只读 / 最大行数 / 深色样式都在 .ui 属性里设好了，这里只取指针
    m_textEdit = ui->textEdit;
}

LogPanel::~LogPanel()
{
    delete ui;
}

void LogPanel::appendLog(const QString &msg, Level level)
{
    // 1. 生成时间戳
    QString timestamp = QDateTime::currentDateTime().toString("hh:mm:ss.zzz");

    // 2. 根据级别选颜色和标签（深色系，保证在浅色背景上清晰）
    QString color, tag;
    switch (level) {
    case INFO:
        color = "#006600";
        tag = "INFO ";
        break;
    case WARN:
        color = "#996600";
        tag = "WARN ";
        break;
    case ERROR:
        color = "#CC0000";
        tag = "ERROR";
        break;
    case DATA:
        color = "#006699";
        tag = "DATA ";
        break;
    case DEBUG:
        color = "#666666";
        tag = "DEBUG";
        break;
    }

    // 3. 拼接 HTML，注意转义日志内容中的特殊字符
    QString html = QString("<font color='#666666'>[%1]</font> "
                           "<font color='%2'>[%3]</font> "
                           "%4")
                       .arg(timestamp, color, tag, msg.toHtmlEscaped());

    // 4. 追加到末尾（appendHtml 每次调用自带新段落）
    m_textEdit->appendHtml(html);

    // 5. 自动滚动到底部
    QTextCursor cursor = m_textEdit->textCursor();
    cursor.movePosition(QTextCursor::End);
    m_textEdit->setTextCursor(cursor);
}

void LogPanel::appendLog(const QString &msg, const QString &levelStr)
{
    Level lv = INFO;
    if (levelStr == "WARN")  lv = WARN;
    if (levelStr == "ERROR") lv = ERROR;
    if (levelStr == "DATA")  lv = DATA;
    if (levelStr == "DEBUG") lv = DEBUG;
    appendLog(msg, lv);
}

void LogPanel::clear()
{
    m_textEdit->clear();
}

bool LogPanel::saveToFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }

    QTextStream stream(&file);
    // 导出纯文本（去掉 HTML 标签）
    stream << m_textEdit->toPlainText();
    file.close();
    return true;
}

void LogPanel::setMaxLines(int n)
{
    m_maxLines = n;
    m_textEdit->setMaximumBlockCount(n);
}