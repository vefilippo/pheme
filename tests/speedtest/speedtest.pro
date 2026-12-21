TEMPLATE = app
TARGET = tst_speedtest
QT += testlib core network
QT -= gui
CONFIG += console c++17 testcase
CONFIG -= app_bundle

INCLUDEPATH += $$PWD/../../app/backend
SOURCES += tst_speedtest.cpp \
    $$PWD/../../app/backend/speedteststats.cpp \
    $$PWD/../../app/backend/speedtestclient.cpp
HEADERS += $$PWD/../../app/backend/speedteststats.h \
    $$PWD/../../app/backend/speedtestclient.h
