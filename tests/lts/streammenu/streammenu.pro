# Unit tests of the parts of app/lts/streammenu that need no stream. They need the headers of SDL and
# moonlight-common-c, but don't link to them. Build and run:
#   qmake tests/lts/streammenu/streammenu.pro && make && ./streammenutests
QT = core testlib
CONFIG += c++17 console testcase warn_on
CONFIG -= app_bundle
TEMPLATE = app
TARGET = streammenutests

APP = $$PWD/../../../app
INCLUDEPATH += $$APP $$PWD/../../../moonlight-common-c/moonlight-common-c/src
win32: INCLUDEPATH += $$PWD/../../../libs/windows/include/x64/SDL2 $$PWD/../../../libs/windows/include
unix: QMAKE_CXXFLAGS += $$system(pkg-config --cflags sdl2)
DEFINES += SDL_MAIN_HANDLED

HEADERS += \
    $$APP/lts/streammenu/appafterstream.h \
    $$APP/lts/streammenu/cursormove.h \
    $$APP/lts/streammenu/hostkeys.h \
    $$APP/lts/streammenu/inputgate.h \
    $$APP/lts/streammenu/menulabel.h \
    $$APP/lts/streammenu/monitorlist.h \
    $$APP/lts/streammenu/streammenumodel.h
SOURCES += \
    $$APP/lts/streammenu/cursormove.cpp \
    $$APP/lts/streammenu/hostkeys.cpp \
    $$APP/lts/streammenu/inputgate.cpp \
    $$APP/lts/streammenu/menulabel.cpp \
    $$APP/lts/streammenu/monitorlist.cpp \
    $$APP/lts/streammenu/streammenumodel.cpp \
    tst_streammenu.cpp
