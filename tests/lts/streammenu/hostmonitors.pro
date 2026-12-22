# Tests of app/lts/streammenu/hostmonitors.* with the real NvHTTP and a local HTTPS server. Needs SDL, the
# moonlight-common-c submodule for its header, and the openssl tool. Build and run:
#   qmake tests/lts/streammenu/hostmonitors.pro && make && ./hostmonitorstests
QT = core gui network testlib
CONFIG += c++17 console testcase warn_on
CONFIG -= app_bundle
TEMPLATE = app
TARGET = hostmonitorstests

APP = $$PWD/../../../app
INCLUDEPATH += $$APP $$PWD/../../../moonlight-common-c/moonlight-common-c/src
win32 {
    INCLUDEPATH += $$PWD/../../../libs/windows/include/x64/SDL2 $$PWD/../../../libs/windows/include
    LIBS += -L$$PWD/../../../libs/windows/lib/x64 -lSDL2
}
unix {
    QMAKE_CXXFLAGS += $$system(pkg-config --cflags sdl2)
    LIBS += $$system(pkg-config --libs sdl2)
}
DEFINES += SDL_MAIN_HANDLED

HEADERS += \
    $$APP/backend/nvhttp.h \
    $$APP/lts/streammenu/hostmonitors.h \
    $$APP/lts/streammenu/monitorlist.h
SOURCES += \
    $$APP/backend/nvaddress.cpp \
    $$APP/backend/nvhttp.cpp \
    $$APP/lts/apollo/apollohost.cpp \
    $$APP/lts/streammenu/hostmonitors.cpp \
    $$APP/lts/streammenu/monitorlist.cpp \
    tst_hostmonitors.cpp
