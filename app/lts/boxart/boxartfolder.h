#pragma once

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QString>

// The folder that holds one host's cached box art. The host chooses its ID, so only
// an ID of the usual form is used as a folder name.
namespace BoxArtFolder
{

// Hex digits and dashes are used unchanged, so existing caches stay valid.
// Anything else is hashed.
inline QString name(const QString& hostId)
{
    bool usual = hostId.size() <= 64;
    bool hasDigit = false;

    for (const QChar c : hostId) {
        const char16_t u = c.unicode();
        if ((u >= u'0' && u <= u'9') || (u >= u'a' && u <= u'f') || (u >= u'A' && u <= u'F')) {
            hasDigit = true;
        }
        else if (u != u'-') {
            usual = false;
        }
    }

    if (usual && hasDigit) {
        return hostId;
    }

    return QStringLiteral("id-") +
           QString::fromLatin1(QCryptographicHash::hash(hostId.toUtf8(), QCryptographicHash::Sha256).toHex());
}

// Deletes a host's folder. Does nothing unless it is a real folder, not a link,
// directly inside root.
inline void remove(const QString& root, const QString& hostId)
{
    const QFileInfo folder(QDir(root).filePath(name(hostId)));

#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    const bool isLink = folder.isSymbolicLink() || folder.isJunction();
#else
    const bool isLink = folder.isSymLink();
#endif

    const QString path = folder.canonicalFilePath();
    if (isLink || !folder.isDir() || path.isEmpty() ||
            QFileInfo(path).path() != QFileInfo(root).canonicalFilePath()) {
        return;
    }

    QDir(folder.filePath()).removeRecursively();
}

}
