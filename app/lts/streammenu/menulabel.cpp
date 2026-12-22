#include "menulabel.h"

QString menuLabel(const QString& text, const QString& placeholder)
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
    if (label.size() > MAX_MENU_LABEL_LENGTH) {
        label = label.left(MAX_MENU_LABEL_LENGTH - 3).trimmed() + QStringLiteral("...");
    }
    return label;
}
