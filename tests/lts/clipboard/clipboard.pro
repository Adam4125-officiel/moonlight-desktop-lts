# Unit tests of app/lts/clipboard. Build and run:
#   qmake tests/lts/clipboard/clipboard.pro && make && ./clipboardtests
QT = core testlib
CONFIG += c++17 console testcase warn_on
CONFIG -= app_bundle
TEMPLATE = app
TARGET = clipboardtests

CLIPBOARD = $$PWD/../../../app/lts/clipboard
INCLUDEPATH += $$CLIPBOARD

HEADERS += $$CLIPBOARD/clipboardprivacy.h $$CLIPBOARD/clipboardsync.h
SOURCES += $$CLIPBOARD/clipboardsync.cpp tst_clipboardsync.cpp

# Only compiled. The tests use a fake clipboard.
win32 {
    HEADERS += $$CLIPBOARD/winclipboard.h
    SOURCES += $$CLIPBOARD/winclipboard.cpp
    LIBS += user32.lib
}
