# Unit tests of app/lts/updater. Build and run:
#   qmake tests/lts/updater/updater.pro && make && ./updatertests
QT = core network testlib
CONFIG += c++17 console testcase warn_on
CONFIG -= app_bundle
TEMPLATE = app
TARGET = updatertests

UPDATER = $$PWD/../../../app/lts/updater
INCLUDEPATH += $$UPDATER

win32 {
    # The same OpenSSL as the app, see app/app.pro
    LIBS_DIR = $$PWD/../../../libs/windows
    INCLUDEPATH += $$LIBS_DIR/include
    contains(QT_ARCH, x86_64) {
        INCLUDEPATH += $$LIBS_DIR/include/x64
        LIBS += -L$$LIBS_DIR/lib/x64
    }
    contains(QT_ARCH, arm64) {
        INCLUDEPATH += $$LIBS_DIR/include/arm64
        LIBS += -L$$LIBS_DIR/lib/arm64
    }
    LIBS += -llibssl -llibcrypto
}
unix {
    CONFIG += link_pkgconfig
    PKGCONFIG += openssl
}

HEADERS += \
    $$UPDATER/updatedownloader.h \
    $$UPDATER/updatepubkeys.h \
    $$UPDATER/updaterelease.h \
    $$UPDATER/updatesignature.h \
    $$UPDATER/updateversion.h \
    tst_updatecore.h \
    tst_updatedownloader.h

SOURCES += \
    $$UPDATER/updatedownloader.cpp \
    $$UPDATER/updaterelease.cpp \
    $$UPDATER/updatesignature.cpp \
    $$UPDATER/updateversion.cpp \
    main.cpp \
    tst_updatecore.cpp \
    tst_updatedownloader.cpp
