#include "updateversion.h"

#include <QStringList>

namespace {

constexpr int k_StableRank = 99;

// Decimal ASCII digits without leading zeros, or -1
int parseNumber(const QString& text)
{
    // The length limit only keeps the conversion from overflowing
    if (text.isEmpty() || text.size() > 5 || (text.size() > 1 && text[0] == u'0')) {
        return -1;
    }

    int value = 0;
    for (QChar c : text) {
        if (c < u'0' || c > u'9') {
            return -1;
        }
        value = value * 10 + (c.unicode() - u'0');
    }
    return value;
}

}

std::optional<UpdateVersion> UpdateVersion::parse(const QString& text)
{
    QString numbers = text;
    int rc = k_StableRank;

    const QString rcMarker = QStringLiteral("-rc.");
    const auto rcStart = text.indexOf(rcMarker);
    if (rcStart >= 0) {
        numbers = text.left(rcStart);
        rc = parseNumber(text.mid(rcStart + rcMarker.size()));
        if (rc < 1 || rc >= k_StableRank) {
            return std::nullopt;
        }
    }

    const QStringList parts = numbers.split(u'.');
    if (parts.size() != 3) {
        return std::nullopt;
    }

    const int major = parseNumber(parts[0]);
    const int minor = parseNumber(parts[1]);
    const int patch = parseNumber(parts[2]);

    // Windows Installer limits. The MSI version is major.minor.(patch * 100 + rc).
    if (major < 0 || major > 255 || minor < 0 || minor > 255 || patch < 0 || patch * 100 + rc > 65535) {
        return std::nullopt;
    }

    return UpdateVersion({ major, minor, patch, rc });
}

std::optional<UpdateVersion> UpdateVersion::parseTag(const QString& tag)
{
    if (!tag.startsWith(u'v')) {
        return std::nullopt;
    }
    return parse(tag.mid(1));
}

bool UpdateVersion::isRc() const
{
    return m_Parts[3] != k_StableRank;
}

QString UpdateVersion::channel() const
{
    return isRc() ? QStringLiteral("rc") : QStringLiteral("stable");
}

QString UpdateVersion::toString() const
{
    QString text = QStringLiteral("%1.%2.%3").arg(m_Parts[0]).arg(m_Parts[1]).arg(m_Parts[2]);
    if (isRc()) {
        text += QStringLiteral("-rc.%1").arg(m_Parts[3]);
    }
    return text;
}

QString UpdateVersion::tag() const
{
    return u'v' + toString();
}
