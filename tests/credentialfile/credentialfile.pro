TEMPLATE = app
TARGET = tst_credentialfile
QT += testlib core
QT -= gui
CONFIG += console c++17 testcase
CONFIG -= app_bundle

INCLUDEPATH += $$PWD/../../app/backend
SOURCES += tst_credentialfile.cpp \
    $$PWD/../../app/backend/credentialfile.cpp
HEADERS += $$PWD/../../app/backend/credentialfile.h

win32 {
    INCLUDEPATH += $$PWD/../../libs/windows/include/x64
    LIBS += -L$$PWD/../../libs/windows/lib/x64 -llibcrypto
}
unix {
    CONFIG += link_pkgconfig
    PKGCONFIG += openssl
}
