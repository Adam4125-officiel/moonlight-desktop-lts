#pragma once

#include <QString>
#include <QStringView>

// Text that comes from a host is shown as plain text.
//
// QML items left on the default AutoText format decide from the content of a string
// whether it is markup. Cleaning host text where it enters the app covers every
// screen that shows it, including ones merged from upstream later.
namespace HostText
{

constexpr int MaxNameLength = 256;
constexpr int MaxMessageLength = 1024; // Network error strings include the URL

// Characters are replaced one for one and are never removed, so ordinary text comes
// back unchanged and calling this twice is the same as calling it once.
inline QString plain(const QString& text, int maxLength = MaxNameLength)
{
    // A copy keeps the difference between a null and an empty string
    QString result = text;

    if (result.size() > maxLength) {
        // Don't cut a surrogate pair in half
        result.truncate(result.at(maxLength - 1).isHighSurrogate() ? maxLength - 1 : maxLength);
    }

    for (qsizetype i = 0; i < result.size(); i++) {
        const QChar c = result.at(i);

        if (c == u'<') {
            result[i] = QChar(0x2039); // Single left-pointing angle quotation mark
        }
        else if (c == u'&' && QStringView(result).mid(i + 1, 3) == QStringView(u"lt;")) {
            // Qt also treats this entity as a sign of markup. Other ampersands stay.
            result[i] = QChar(0xFF06); // Fullwidth ampersand
        }
        else if (c.category() == QChar::Other_Control ||
                 c.category() == QChar::Separator_Line ||
                 c.category() == QChar::Separator_Paragraph ||
                 (c.unicode() >= 0x202A && c.unicode() <= 0x202E) || // Bidi embeddings and overrides
                 (c.unicode() >= 0x2066 && c.unicode() <= 0x2069)) { // Bidi isolates
            result[i] = u' ';
        }
    }

    return result;
}

}
