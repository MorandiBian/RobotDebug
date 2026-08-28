QT += core testlib

CONFIG += c++17 console testcase
CONFIG -= app_bundle

TEMPLATE = app
TARGET = RobotDebugTests

INCLUDEPATH += ..

SOURCES += \
    coretests.cpp \
    ../protocol/protocolparser.cpp \
    ../data/DataBuffer.cpp \
    ../config/configmanager.cpp

HEADERS += \
    ../protocol/protocolparser.h \
    ../data/dataBuffer.h \
    ../config/configmanager.h
