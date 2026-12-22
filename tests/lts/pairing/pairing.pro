# Unit tests of app/lts/pairing. Build and run:
#   qmake tests/lts/pairing/pairing.pro && make && ./pairingtests
QT = core testlib
CONFIG += c++17 console testcase warn_on
CONFIG -= app_bundle
TEMPLATE = app
TARGET = pairingtests

PAIRING = $$PWD/../../../app/lts/pairing
INCLUDEPATH += $$PAIRING

HEADERS += $$PAIRING/otpauth.h
SOURCES += \
    $$PAIRING/otpauth.cpp \
    tst_otpauth.cpp
