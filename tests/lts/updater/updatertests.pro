# See updater.pro
QT = core network testlib
CONFIG += c++17 console testcase warn_on
CONFIG -= app_bundle debug_and_release
TEMPLATE = app
TARGET = updatertests

UPDATER = $$PWD/../../../app/lts/updater
INCLUDEPATH += $$UPDATER $$UPDATER/restart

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
    LIBS += -llibssl -llibcrypto advapi32.lib shell32.lib user32.lib

    HEADERS += tst_updatelauncher.h
    SOURCES += $$UPDATER/updatelauncher_win.cpp tst_updatelauncher.cpp
}
unix {
    CONFIG += link_pkgconfig
    PKGCONFIG += openssl
}

HEADERS += \
    $$UPDATER/ltsupdater.h \
    $$UPDATER/updatedownloader.h \
    $$UPDATER/updatefolder.h \
    $$UPDATER/updatelauncher.h \
    $$UPDATER/updatepubkeys.h \
    $$UPDATER/updaterelease.h \
    $$UPDATER/updatesignature.h \
    $$UPDATER/updateversion.h \
    $$UPDATER/restart/restartplan.h \
    testkey.h \
    testserver.h \
    tst_ltsupdater.h \
    tst_restartplan.h \
    tst_updatecore.h \
    tst_updatedownloader.h \
    tst_updatefolder.h

SOURCES += \
    $$UPDATER/ltsupdater.cpp \
    $$UPDATER/updatedownloader.cpp \
    $$UPDATER/updatefolder.cpp \
    $$UPDATER/updaterelease.cpp \
    $$UPDATER/updatesignature.cpp \
    $$UPDATER/updateversion.cpp \
    main.cpp \
    tst_ltsupdater.cpp \
    tst_restartplan.cpp \
    tst_updatecore.cpp \
    tst_updatedownloader.cpp \
    tst_updatefolder.cpp
