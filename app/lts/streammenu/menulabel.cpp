#include "menulabel.h"

#include <QList>
#include <QStringList>

QString menuLabel(const QString& text, const QString& placeholder, int maxLength)
{
    QString label;
    bool readable = false;

    // Decomposing turns an accented letter into the plain letter and a mark, which we leave out
    const QString decomposed = text.normalized(QString::NormalizationForm_KD);
    for (int i = 0; i < decomposed.size(); i++) {
        const QChar c = decomposed.at(i);
        const ushort u = c.unicode();

        if (u > ' ' && u <= '}') {
            label += c;
            readable = readable || c.isLetterOrNumber();
        }
        else if (c.isSpace() || c.category() == QChar::Other_Control) {
            // One line, without runs of spaces
            if (!label.isEmpty() && !label.endsWith(QLatin1Char(' '))) {
                label += QLatin1Char(' ');
            }
        }
        else if (u == 0x2018 || u == 0x2019) {
            label += QLatin1Char('\'');
        }
        else if (u == 0x2013 || u == 0x2014) {
            label += QLatin1Char('-');
        }
        else if (!c.isMark() && !c.isLowSurrogate() && c.category() != QChar::Other_Format) {
            label += QLatin1Char('?');
        }
    }

    if (!readable) {
        return placeholder;
    }

    label = label.trimmed();
    if (label.size() > maxLength) {
        label = label.left(maxLength - 3).trimmed() + QStringLiteral("...");
    }
    return label;
}

QString menuPlainText(const QString& message)
{
    // Fits into the width of the overlay
    constexpr int MAX_LINE_LENGTH = 56;

    QStringList lines = message.split(QLatin1Char('\n'));
    for (QString& line : lines) {
        line = menuLabel(line, QStringLiteral("?"), MAX_LINE_LENGTH);
    }
    return lines.join(QLatin1Char('\n'));
}

QString menuName(const QString& text, const QString& placeholder)
{
    // More marks than any language puts on one letter would run into the rows above and below
    constexpr int MAX_MARKS = 4;

    QString name;
    bool readable = false;
    int length = 0;
    int marks = 0;

    // Composing first keeps an accented letter in one piece. Lone surrogates become U+FFFD here.
    const auto codePoints = text.left(4 * MAX_MENU_NAME_LENGTH).normalized(QString::NormalizationForm_C).toUcs4();
    for (const auto c : codePoints) {
        const char32_t u = char32_t(c);
        const QChar::Category category = QChar::category(u);

        if (QChar::isSpace(u) || category == QChar::Other_Control) {
            // One line, without runs of spaces
            if (!name.isEmpty() && !name.endsWith(QLatin1Char(' '))) {
                name += QLatin1Char(' ');
                length++;
            }
            marks = 0;
            continue;
        }

        const bool isMark = QChar::isMark(u);
        marks = isMark ? marks + 1 : 0;

        // Joiners change the shape of letters in some scripts. The other format characters are invisible or change the
        // direction of the text. The fillers are letters without a shape.
        const bool isJoiner = u == 0x200C || u == 0x200D;
        const bool isFiller = u == 0x115F || u == 0x1160 || u == 0x3164 || u == 0xFFA0 || u == 0x2800;
        if ((category == QChar::Other_Format && !isJoiner) || isFiller ||
                (isMark && (marks > MAX_MARKS || name.isEmpty())) || (isJoiner && name.isEmpty())) {
            continue;
        }

        if (length == MAX_MENU_NAME_LENGTH - 1) {
            name = name.trimmed() + QChar(0x2026);
            break;
        }

        const bool hasShape = category != QChar::Other_PrivateUse && category != QChar::Other_NotAssigned &&
                category != QChar::Other_Surrogate;
        name += QString::fromUcs4(hasShape ? &u : U"\uFFFD", 1);
        length++;
        readable = readable || QChar::isLetterOrNumber(u) || category == QChar::Symbol_Other;
    }

    return readable && name != QString(QChar(0xFFFD)) ? name.trimmed() : placeholder;
}
