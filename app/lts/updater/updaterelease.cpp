#include "updaterelease.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>

#include <cmath>

namespace {

const QString k_ReleasesUrl = QStringLiteral("https://github.com/Adam4125-officiel/moonlight-desktop-lts/releases/");

// Finds the only asset with this name and checks its size and URL. Returns an error, or an empty string if it is fine.
QString checkAsset(const QJsonArray& assets, const QString& name, const QString& expectedUrl, qint64 maxSize,
                   qint64* size)
{
    int count = 0;
    QJsonObject asset;
    for (const QJsonValue& value : assets) {
        const QJsonObject candidate = value.toObject();
        if (candidate.value(QStringLiteral("name")).toString() == name) {
            asset = candidate;
            count++;
        }
    }

    if (count != 1) {
        return QStringLiteral("%1 assets named %2").arg(count).arg(name);
    }

    // Comparing the whole string leaves no room for other hosts, paths, queries or encodings
    if (asset.value(QStringLiteral("browser_download_url")).toString() != expectedUrl) {
        return QStringLiteral("unexpected URL for %1").arg(name);
    }

    const double claimedSize = asset.value(QStringLiteral("size")).toDouble(-1);
    if (claimedSize < 1 || claimedSize > static_cast<double>(maxSize) || claimedSize != std::floor(claimedSize)) {
        return QStringLiteral("unexpected size of %1").arg(name);
    }

    *size = static_cast<qint64>(claimedSize);
    return QString();
}

}

QUrl updateReleasesUrl()
{
    return QUrl(QStringLiteral("https://api.github.com/repos/Adam4125-officiel/moonlight-desktop-lts/releases?per_page=100"));
}

UpdateSelection selectUpdate(const QByteArray& releasesJson, const UpdateVersion& running)
{
    if (releasesJson.size() > k_MaxReleasesJsonSize) {
        return { std::nullopt, false, QStringLiteral("the release list is too large") };
    }

    const QJsonDocument document = QJsonDocument::fromJson(releasesJson);
    if (!document.isArray()) {
        return { std::nullopt, false, QStringLiteral("the release list is not a JSON array") };
    }

    std::optional<UpdateRelease> best;
    QStringList skipped;

    const QJsonArray releases = document.array();
    for (const QJsonValue& value : releases) {
        const QJsonObject object = value.toObject();

        // A release that doesn't say whether it is a draft counts as one
        if (object.value(QStringLiteral("draft")).toBool(true)) {
            continue;
        }

        // GitHub's pre-release flag is deliberately not used
        const std::optional<UpdateVersion> version = UpdateVersion::parseTag(object.value(QStringLiteral("tag_name")).toString());
        if (!version || !(running < *version) || (version->isRc() && !running.isRc())) {
            continue;
        }

        const QString installerName = QStringLiteral("MoonlightDesktopLTS-Setup-%1.exe").arg(version->toString());
        const QString signatureName = installerName + QStringLiteral(".sig");
        const QString downloadUrl = k_ReleasesUrl + QStringLiteral("download/") + version->tag() + u'/';
        const QJsonArray assets = object.value(QStringLiteral("assets")).toArray();
        qint64 installerSize = 0;
        qint64 signatureSize = 0;

        QString error = checkAsset(assets, installerName, downloadUrl + installerName,
                                   k_MaxUpdateInstallerSize, &installerSize);
        if (error.isEmpty()) {
            error = checkAsset(assets, signatureName, downloadUrl + signatureName,
                               k_MaxUpdateSignatureSize, &signatureSize);
        }
        if (!error.isEmpty()) {
            skipped += QStringLiteral("skipped %1: %2").arg(version->tag(), error);
            continue;
        }

        if (!best || best->version < *version) {
            best = UpdateRelease { *version,
                                   installerName,
                                   QUrl(downloadUrl + installerName),
                                   installerSize,
                                   QUrl(downloadUrl + signatureName),
                                   QUrl(k_ReleasesUrl + QStringLiteral("tag/") + version->tag()) };
        }
    }

    if (!best) {
        skipped.prepend(QStringLiteral("no newer release"));
    }
    return { best, true, skipped.join(QStringLiteral("; ")) };
}
