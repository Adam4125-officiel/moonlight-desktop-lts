# A harmless stand-in for the installer, for tst_updatelauncher.cpp. Without Qt and with a static C runtime, so that it
# runs without any DLL next to it.
TEMPLATE = app
TARGET = fakesetup
CONFIG -= qt debug_and_release embed_manifest_exe
CONFIG += c++17 windows static_runtime warn_on
LIBS += user32.lib
SOURCES += fakesetup.cpp
