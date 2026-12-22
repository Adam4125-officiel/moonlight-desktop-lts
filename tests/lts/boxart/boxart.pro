# Unit tests of app/lts/boxart. Build and run:
#   qmake tests/lts/boxart/boxart.pro && make && QT_QPA_PLATFORM=offscreen ./boxarttests
QT = core gui testlib
CONFIG += c++17 console testcase warn_on
CONFIG -= app_bundle
TEMPLATE = app
TARGET = boxarttests

INCLUDEPATH += $$PWD/../../../app/lts/boxart

HEADERS += \
    $$PWD/../../../app/lts/boxart/boxartfolder.h \
    $$PWD/../../../app/lts/boxart/boxartimage.h
SOURCES += tst_boxart.cpp
