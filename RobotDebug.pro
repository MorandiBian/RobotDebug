QT += widgets serialport network printsupport

CONFIG += c++17
VERSION = 1.0.3

# Qt 6.11 的 libQt6EntryPoint.a（GCC 13 编译）以 dllimport 方式读 __imp___argc 桩，
# 与本工具链 CRT 的桩初始化时机冲突，程序在进入 main 前就段错误。
# 解决办法：禁用 Qt 的 entrypoint 模块（CONFIG feature），
# 在 main.cpp 里自己提供 WinMain（Qt 5 风格）。
CONFIG -= entrypoint

# qcustomplot.cpp is a huge single-file library (~30k lines).
# Full debug symbols (-g) exceed the COFF object file section limit (32768).
# Solution: qcustomplot.cpp is NOT in SOURCES; it is precompiled without
# debug symbols (-g0) by the custom target below, and the .o is linked via
# LIBS. Your own source files keep full -g debug info.

SOURCES += \
    communication/ConnectionManager.cpp \
    communication/serialworker.cpp \
    communication/tcpworker.cpp \
    config/configmanager.cpp \
    data/DataBuffer.cpp \
    protocol/protocolparser.cpp \
    ui/logpanel.cpp \
    ui/parameterpanel.cpp \
    ui/waveformview.cpp \
    main.cpp \
    mainwindow.cpp

HEADERS += \
    communication/ConnectionManager.h \
    communication/serialworker.h \
    communication/tcpworker.h \
    config/configmanager.h \
    data/dataBuffer.h \
    protocol/protocolparser.h \
    ui/logpanel.h \
    ui/parameterpanel.h \
    ui/waveformview.h \
    mainwindow.h \
    qcustomplot.h

FORMS += \
    ui/logpanel.ui \
    ui/parameterpanel.ui \
    ui/waveformview.ui \
    mainwindow.ui

# --- Precompile qcustomplot.cpp without debug symbols ---
# The .o file is named with full path to match the LIBS entry below.
QCUSTOMPLOT_SRC = $$PWD/qcustomplot.cpp
QCUSTOMPLOT_OBJ = $$OUT_PWD/qcustomplot_nodbg.o

LIBS += $$QCUSTOMPLOT_OBJ

# Custom target named after the .o file so make knows how to build it.
qcustomplot_nodbg_o.target = $$QCUSTOMPLOT_OBJ
qcustomplot_nodbg_o.commands = \
    $(CXX) -c $(CXXFLAGS) -g0 $(INCPATH) -o $$QCUSTOMPLOT_OBJ $$QCUSTOMPLOT_SRC
qcustomplot_nodbg_o.depends = $$QCUSTOMPLOT_SRC $$PWD/qcustomplot.h

QMAKE_EXTRA_TARGETS += qcustomplot_nodbg_o
PRE_TARGETDEPS += $$QCUSTOMPLOT_OBJ

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target

# 构建后把 config.json 复制到构建输出目录。
# Qt Creator 运行程序时工作目录是构建目录，不复制的话会报"无法打开配置文件"。
QMAKE_POST_LINK += $$QMAKE_COPY $$shell_path($$PWD/config.json) $$shell_path($$OUT_PWD) $$escape_expand(\\n\\t)

DISTFILES += \
    config.json
