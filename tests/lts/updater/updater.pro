# Unit tests of app/lts/updater. Build and run:
#   qmake tests/lts/updater/updater.pro && make && make check
TEMPLATE = subdirs
SUBDIRS = updatertests
updatertests.file = updatertests.pro

win32 {
    SUBDIRS += fakesetup
    updatertests.depends = fakesetup
}
