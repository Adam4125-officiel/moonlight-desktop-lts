# Unit tests of app/lts/apollo. Build and run:
#   qmake tests/lts/apollo/apollo.pro && make && ./apollotests
QT = core testlib
CONFIG += c++17 console testcase warn_on
CONFIG -= app_bundle
TEMPLATE = app
TARGET = apollotests

APOLLO = $$PWD/../../../app/lts/apollo
INCLUDEPATH += $$APOLLO

HEADERS += $$APOLLO/apollohost.h $$APOLLO/apollolaunch.h
SOURCES += $$APOLLO/apollohost.cpp $$APOLLO/apollolaunch.cpp tst_apollo.cpp
