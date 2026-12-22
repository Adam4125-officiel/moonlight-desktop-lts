#pragma once

#include "updateversion.h"

#include <QByteArray>
#include <QUrl>

// Size caps for the download client
constexpr qint64 k_MaxReleasesJsonSize = 4 * 1024 * 1024;
constexpr qint64 k_MaxUpdateSignatureSize = 1024;
constexpr qint64 k_MaxUpdateInstallerSize = 300 * 1024 * 1024;

struct UpdateRelease
{
    UpdateVersion version;
    QString installerName;
    QUrl installerUrl;
    qint64 installerSize; // As claimed by GitHub, only good for showing progress
    QUrl signatureUrl;
    QUrl pageUrl;
};

struct UpdateSelection
{
    std::optional<UpdateRelease> release;

    // Whether GitHub's answer was a list at all. An empty one is fine.
    bool validList = false;

    // For the log: why there is no release, and which newer releases were skipped because they are malformed
    QString details;
};

// The GitHub API request that returns the JSON for selectUpdate()
QUrl updateReleasesUrl();

// Picks the highest version that is newer than the running one and allowed on its channel: a stable version is only
// offered stable versions, an RC is offered both.
UpdateSelection selectUpdate(const QByteArray& releasesJson, const UpdateVersion& running);
