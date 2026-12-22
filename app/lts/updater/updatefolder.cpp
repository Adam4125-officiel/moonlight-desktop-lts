#include "updatefolder.h"
#include "updateversion.h"

#include <QFileInfo>
#include <QRandomGenerator>
#include <QRegularExpression>

namespace {

const QString k_FolderPrefix = QStringLiteral("MoonlightDesktopLTS-Update-");

bool isInstallerName(const QString& name)
{
    static const QRegularExpression k_Pattern(QStringLiteral("\\AMoonlightDesktopLTS-Setup-(.+)\\.exe\\z"));
    const QRegularExpressionMatch match = k_Pattern.match(name);
    return match.hasMatch() && UpdateVersion::parse(match.captured(1));
}

bool isUpdateFolder(const QFileInfo& info)
{
    static const QRegularExpression k_Pattern(QStringLiteral("\\A") + k_FolderPrefix + QStringLiteral("[0-9a-f]{16}\\z"));
    return k_Pattern.match(info.fileName()).hasMatch() && info.isDir() && !info.isSymLink() && !info.isJunction();
}

}

QString createUpdateFolder(const QString& tempPath)
{
    const QString name = k_FolderPrefix +
        QStringLiteral("%1").arg(QRandomGenerator::system()->generate64(), 16, 16, QLatin1Char('0'));

    // Fails if it exists
    QDir temp(tempPath);
    return temp.mkdir(name) ? temp.absoluteFilePath(name) : QString();
}

void removeUpdateFolder(const QString& path)
{
    const QFileInfo info(path);
    if (!isUpdateFolder(info)) {
        return;
    }

    QDir folder(info.absoluteFilePath());
    const QStringList files = folder.entryList(QDir::Files | QDir::Hidden | QDir::System);
    for (const QString& file : files) {
        if (isInstallerName(file) || file == k_RestarterName) {
            folder.remove(file);
        }
    }

    // Not recursive: fails if there is anything left
    info.absoluteDir().rmdir(info.fileName());
}

void removeOldUpdateFolders(const QString& tempPath)
{
    const QFileInfoList folders = QDir(tempPath).entryInfoList({ k_FolderPrefix + QLatin1Char('*') },
                                                               QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo& folder : folders) {
        removeUpdateFolder(folder.absoluteFilePath());
    }
}

bool isInsideFolder(const QString& filePath, const QString& folderPath)
{
    // A relative path would depend on the current directory
    if (!QDir::isAbsolutePath(filePath) || !QDir::isAbsolutePath(folderPath)) {
        return false;
    }

    // Empty if it doesn't exist
    const QString file = QFileInfo(filePath).canonicalFilePath();
    QString folder = QFileInfo(folderPath).canonicalFilePath();
    if (file.isEmpty() || folder.isEmpty()) {
        return false;
    }
    if (!folder.endsWith(QLatin1Char('/'))) {
        folder += QLatin1Char('/');
    }
    return file.startsWith(folder, Qt::CaseInsensitive);
}
