# Unit tests of app/lts/hosttext. Build and run:
#   qmake tests/lts/hosttext/hosttext.pro && make && QT_QPA_PLATFORM=offscreen ./hosttexttests
# gui is only needed by the test, for Qt::mightBeRichText.
QT = core gui testlib
CONFIG += c++17 console testcase warn_on
CONFIG -= app_bundle
TEMPLATE = app
TARGET = hosttexttests

INCLUDEPATH += $$PWD/../../../app/lts/hosttext

HEADERS += $$PWD/../../../app/lts/hosttext/hosttext.h
SOURCES += tst_hosttext.cpp
