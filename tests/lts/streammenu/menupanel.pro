# Tests of how the stream menu is drawn: the layout, the pixels, and what the overlay manager passes to a renderer. Needs
# SDL and SDL_ttf. Build and run:
#   qmake tests/lts/streammenu/menupanel.pro && make && ./menupaneltests
# With LTS_MENU_IMAGES set to a folder, it also saves the panels as images there.
QT = core gui testlib
CONFIG += c++17 console testcase warn_on
CONFIG -= app_bundle
TEMPLATE = app
TARGET = menupaneltests

APP = $$PWD/../../../app
INCLUDEPATH += $$APP $$PWD/../../../moonlight-common-c/moonlight-common-c/src
win32 {
    INCLUDEPATH += $$PWD/../../../libs/windows/include/x64/SDL2 $$PWD/../../../libs/windows/include
    LIBS += -L$$PWD/../../../libs/windows/lib/x64 -lSDL2 -lSDL2_ttf
}
unix {
    QMAKE_CXXFLAGS += $$system(pkg-config --cflags sdl2 SDL2_ttf)
    LIBS += $$system(pkg-config --libs sdl2 SDL2_ttf)
}
DEFINES += SDL_MAIN_HANDLED

# The font of the plain text, as in the app
font.files = $$APP/ModeSeven.ttf
font.base = $$APP
font.prefix = /data
RESOURCES += font

HEADERS += \
    $$APP/lts/streammenu/hostkeys.h \
    $$APP/lts/streammenu/menulabel.h \
    $$APP/lts/streammenu/menupanel.h \
    $$APP/lts/streammenu/menusurface.h \
    $$APP/lts/streammenu/menuview.h \
    $$APP/lts/streammenu/streammenumodel.h \
    $$APP/path.h \
    $$APP/streaming/video/overlaymanager.h
SOURCES += \
    $$APP/lts/streammenu/hostkeys.cpp \
    $$APP/lts/streammenu/menulabel.cpp \
    $$APP/lts/streammenu/menupanel.cpp \
    $$APP/lts/streammenu/menusurface.cpp \
    $$APP/lts/streammenu/streammenumodel.cpp \
    $$APP/path.cpp \
    $$APP/streaming/video/overlaymanager.cpp \
    tst_menupanel.cpp
