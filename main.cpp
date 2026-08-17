#include <windows.h>
#include <shellapi.h>

// windows.h 定义 #define ERROR 0，会破坏 logpanel.h 里枚举的 ERROR 项
#ifdef ERROR
#undef ERROR
#endif

// Qt 6.11 的 libQt6EntryPoint.a 与本工具链 CRT 的 __imp___argc 桩初始化时机冲突，
// 会在进入 main 前段错误。RobotDebug.pro 已通过 QMAKE_LIBS_QT_ENTRYPOINT 去掉该库，
// 这里也取消对应的 QT_NEEDS_QMAIN 宏（否则 main 会被改名为 qMain），
// 然后自备 WinMain 调用标准 main（Qt 5 风格）。

#ifdef QT_NEEDS_QMAIN
#undef QT_NEEDS_QMAIN
#endif

#include "mainwindow.h"

#include <QApplication>
#include <QTimer>
#include <QScreen>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);

    MainWindow w;

    // 窗口自适应屏幕：设计尺寸 1400x900 在高 DPI 缩放的屏幕上会超出物理屏幕，
    // 导致窗口被压缩、文字变形重叠。启动时把窗口物理尺寸限制在屏幕可用区内。
    if (QScreen *scr = QApplication::primaryScreen()) {
        const QRect avail = scr->availableGeometry();
        // Qt 6.10+ Windows 原生 DPI 感知下，QScreen 几何返回物理像素（dpr=1.5 时
        // avail=1707x1019）。以窗口物理尺寸 = 逻辑尺寸 × dpr 与屏幕物理尺寸比较。
        const double dpr = scr->devicePixelRatio();
        const int physW = qRound(w.width() * dpr);
        const int physH = qRound(w.height() * dpr);
        if (physW > avail.width() || physH > avail.height()) {
            w.resize(qMin(w.width(), qRound(avail.width() / dpr)),
                     qMin(w.height(), qRound(avail.height() / dpr)));
        }
    }
    w.show();

    // 调试钩子：--screenshot <文件> 启动 3 秒后保存窗口自身渲染的截图（不依赖屏幕/前台）
    if (argc >= 3 && QString::compare(argv[1], "--screenshot", Qt::CaseInsensitive) == 0) {
        const QString path = QString::fromUtf8(argv[2]);
        QTimer::singleShot(3000, [&w, path]() {
            w.grab().save(path);
            // 打印状态栏三个标签的几何，排查布局问题
            QFile diag(path + ".txt");
            if (diag.open(QIODevice::WriteOnly | QIODevice::Text)) {
                QTextStream ts(&diag);
                ts << "statusbar: " << w.statusBar()->geometry().width() << "x"
                   << w.statusBar()->geometry().height() << "\n";
                const auto labels = w.statusBar()->findChildren<QLabel *>();
                for (QLabel *lb : labels) {
                    ts << lb->objectName() << ": geom=" << lb->geometry().x() << ","
                       << lb->geometry().y() << " " << lb->geometry().width() << "x"
                       << lb->geometry().height()
                       << " sizeHint=" << lb->sizeHint().width() << "x" << lb->sizeHint().height()
                       << " minHint=" << lb->minimumSizeHint().width() << "\n";
                }
                ts << "statusBar sizeHint=" << w.statusBar()->sizeHint().width() << "\n";
                // config 加载结果：成功时位置环 kp=1.0（config.json 的默认值）
                ts << "configLoaded posKp=" << w.configManager()->config().position.kp
                   << " velKp=" << w.configManager()->config().velocity.kp
                   << " curKp=" << w.configManager()->config().current.kp << "\n";
            }
            QApplication::quit();
        });
    }

    return QApplication::exec();
}

// 把 Windows 命令行转成 UTF-8 的 char**（与 Qt 官方 entrypoint 的做法一致）
static void parseCommandLine(int *argc, char ***argv)
{
    int n = 0;
    wchar_t **wargv = CommandLineToArgvW(GetCommandLineW(), &n);
    if (!wargv) {
        *argc = 0;
        *argv = nullptr;
        return;
    }
    *argv = new char*[n + 1];
    for (int i = 0; i < n; ++i) {
        int len = WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, nullptr, 0, nullptr, nullptr);
        (*argv)[i] = new char[len];
        WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, (*argv)[i], len, nullptr, nullptr);
    }
    (*argv)[n] = nullptr;
    *argc = n;
    LocalFree(wargv);
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int)
{
    int argc;
    char **argv;
    parseCommandLine(&argc, &argv);
    return main(argc, argv);
}
