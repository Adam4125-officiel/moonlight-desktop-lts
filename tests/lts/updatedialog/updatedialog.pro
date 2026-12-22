# Tests of app/gui/LtsUpdateDialog.qml with the keyboard, which is also what a gamepad sends. mocks/ stands in for the
# C++ types of the app. Build and run:
#   qmake tests/lts/updatedialog/updatedialog.pro && make && make check
QT = core qml quick quickcontrols2 qmltest
CONFIG += c++17 console qmltestcase warn_on
CONFIG -= app_bundle
TEMPLATE = app
TARGET = updatedialogtests

DEFINES += QUICK_TEST_SOURCE_DIR=\\\"$$PWD\\\"
SOURCES += main.cpp
OTHER_FILES += tst_updatedialog.qml
