# MoonlightRestart.exe, see main.cpp. Without Qt and with a static C runtime: it runs from a folder without any DLL.
TEMPLATE = app
TARGET = MoonlightRestart

include(../../../../globaldefs.pri)

CONFIG -= qt embed_manifest_exe
CONFIG += c++17 windows static_runtime warn_on
LIBS += advapi32.lib user32.lib userenv.lib

# Load DLLs from the system folder only
QMAKE_LFLAGS += /DEPENDENTLOADFLAG:0x800

# asInvoker: never asks for administrator rights
QMAKE_LFLAGS += /MANIFEST:embed /MANIFESTINPUT:$$PWD/../../../Moonlight.exe.manifest

RC_ICONS = ../../../moonlight.ico
QMAKE_TARGET_COMPANY = Moonlight Desktop LTS
QMAKE_TARGET_DESCRIPTION = Starts Moonlight Desktop LTS after an update
QMAKE_TARGET_PRODUCT = Moonlight Desktop LTS
VERSION = $$system(powershell -NoProfile -ExecutionPolicy Bypass -File $$shell_quote($$shell_path($$PWD/../../../../scripts/lts/msi-version.ps1)), lines, LTS_VERSION_STATUS)
!equals(LTS_VERSION_STATUS, 0): error("app/version.txt has no valid Windows version, see scripts/lts/msi-version.ps1")

HEADERS += restartplan.h
SOURCES += main.cpp
