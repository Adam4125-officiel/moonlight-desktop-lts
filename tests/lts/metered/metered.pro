# Unit tests of app/lts/metered. Build and run:
#   qmake tests/lts/metered/metered.pro && make && ./meteredtests
QT = core testlib
CONFIG += c++17 console testcase warn_on
CONFIG -= app_bundle
TEMPLATE = app
TARGET = meteredtests

INCLUDEPATH += $$PWD/../../../app/lts/metered

HEADERS += $$PWD/../../../app/lts/metered/meteredbitrate.h
SOURCES += tst_metered.cpp
