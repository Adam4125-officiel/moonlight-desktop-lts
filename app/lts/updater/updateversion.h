#pragma once

#include <QString>

#include <array>
#include <optional>

// A release version: X.Y.Z or X.Y.Z-rc.N. Instances are always valid, because only parsing creates them.
// The limits are those of scripts/lts/msi-version.ps1.
class UpdateVersion
{
public:
    // "1.0.0-rc.1"
    static std::optional<UpdateVersion> parse(const QString& text);

    // "v1.0.0-rc.1"
    static std::optional<UpdateVersion> parseTag(const QString& tag);

    bool isRc() const;

    // "stable" or "rc"
    QString channel() const;

    QString toString() const;
    QString tag() const;

    bool operator==(const UpdateVersion& other) const { return m_Parts == other.m_Parts; }
    bool operator<(const UpdateVersion& other) const { return m_Parts < other.m_Parts; }

private:
    explicit UpdateVersion(const std::array<int, 4>& parts) : m_Parts(parts) {}

    // Major, minor, patch, RC number. A stable version has 99 as its RC number, so it sorts after its RCs.
    std::array<int, 4> m_Parts;
};
