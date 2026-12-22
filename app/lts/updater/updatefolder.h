#pragma once

#include <QDir>
#include <QString>

// Waits for the installer and starts Moonlight again, see restart/main.cpp. It is in the install folder.
inline const QString k_RestarterName = QStringLiteral("MoonlightRestart.exe");

// The temporary folders that updates are downloaded to, or that the restarter runs from:
// <temp>/MoonlightDesktopLTS-Update-<random>/

// Creates a new one and returns its path, or an empty string on failure
QString createUpdateFolder(const QString& tempPath = QDir::tempPath());

// Deletes an update folder, but nothing that we didn't put there: only the installer and the restarter are
// deleted, and the folder only if it is empty then. Does nothing if the path doesn't look like an update folder.
void removeUpdateFolder(const QString& path);

// For leftovers. The installer and the restarter still run when we quit, so only a later start can delete their folders.
void removeOldUpdateFolders(const QString& tempPath = QDir::tempPath());

// Whether the file exists inside the folder, or a folder below it, with links resolved
bool isInsideFolder(const QString& filePath, const QString& folderPath);
