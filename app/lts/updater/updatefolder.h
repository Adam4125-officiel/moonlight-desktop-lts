#pragma once

#include <QDir>
#include <QString>

// The temporary folders that updates are downloaded to: <temp>/MoonlightDesktopLTS-Update-<random>/

// Creates a new one and returns its path, or an empty string on failure
QString createUpdateFolder(const QString& tempPath = QDir::tempPath());

// Deletes an update folder, but nothing that we didn't put there: only the installer is deleted, and the folder only if
// it is empty then. Does nothing if the path doesn't look like an update folder.
void removeUpdateFolder(const QString& path);

// For leftovers. The installer still runs when we quit, so an update folder can only be deleted at the next start.
void removeOldUpdateFolders(const QString& tempPath = QDir::tempPath());

// Whether the file exists inside the folder, or a folder below it, with links resolved
bool isInsideFolder(const QString& filePath, const QString& folderPath);
