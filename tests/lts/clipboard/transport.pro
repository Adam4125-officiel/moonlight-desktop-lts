# Tests of app/lts/clipboard/httpclipboardtransport.* with the real NvHTTP and a local HTTPS server.
# Needs the moonlight-common-c submodule for its header, and the openssl tool. Build and run:
#   qmake tests/lts/clipboard/transport.pro && make && ./transporttests
QT = core gui network testlib
CONFIG += c++17 console testcase warn_on
CONFIG -= app_bundle
TEMPLATE = app
TARGET = transporttests

APP = $$PWD/../../../app
isEmpty(COMMON_C): COMMON_C = $$PWD/../../../moonlight-common-c/moonlight-common-c/src
INCLUDEPATH += $$APP $$APP/lts/clipboard $$COMMON_C

HEADERS += \
    $$APP/backend/nvhttp.h \
    $$APP/lts/clipboard/clipboardstart.h \
    $$APP/lts/clipboard/clipboardsync.h \
    $$APP/lts/clipboard/httpclipboardtransport.h

SOURCES += \
    $$APP/backend/nvaddress.cpp \
    $$APP/backend/nvhttp.cpp \
    $$APP/lts/apollo/apollohost.cpp \
    $$APP/lts/clipboard/clipboardsync.cpp \
    $$APP/lts/clipboard/httpclipboardtransport.cpp \
    tst_transport.cpp
