# Unit tests of ServerCommandMenu in app/lts/servercommands. It needs SDL's headers, but doesn't link to SDL. Build and run:
#   qmake tests/lts/servercommands/servercommands.pro && make && ./servercommandstests
QT = core testlib
CONFIG += c++17 console testcase warn_on
CONFIG -= app_bundle
TEMPLATE = app
TARGET = servercommandstests

APP = $$PWD/../../../app
INCLUDEPATH += $$APP
unix: QMAKE_CXXFLAGS += $$system(pkg-config --cflags sdl2)
DEFINES += SDL_MAIN_HANDLED

HEADERS += $$APP/lts/servercommands/servercommandmenu.h
SOURCES += $$APP/lts/servercommands/servercommandmenu.cpp tst_servercommands.cpp
