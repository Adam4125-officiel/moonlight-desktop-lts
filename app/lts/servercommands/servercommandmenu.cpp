#include "servercommandmenu.h"

namespace {

// Returns 0 to 9, or -1 if it isn't a digit
int digitForKey(SDL_Scancode key)
{
    // SDL has 0 after 9 in both blocks
    if (key >= SDL_SCANCODE_1 && key <= SDL_SCANCODE_9) {
        return key - SDL_SCANCODE_1 + 1;
    }
    if (key >= SDL_SCANCODE_KP_1 && key <= SDL_SCANCODE_KP_9) {
        return key - SDL_SCANCODE_KP_1 + 1;
    }
    if (key == SDL_SCANCODE_0 || key == SDL_SCANCODE_KP_0) {
        return 0;
    }
    return -1;
}

}

void ServerCommandMenu::open()
{
    m_State = State::Loading;
    m_Names.clear();
    m_Page = 0;
}

void ServerCommandMenu::setCommands(const QStringList& names)
{
    m_State = State::List;
    m_Names = names;
    m_Page = 0;
}

void ServerCommandMenu::close()
{
    // Keep m_SwallowedKeys and the names, which label() needs after a command was picked
    m_State = State::Closed;
}

ServerCommandMenu::KeyResult ServerCommandMenu::handleKey(SDL_Scancode key, bool pressed)
{
    KeyResult result;

    if (!pressed) {
        result.swallow = m_SwallowedKeys.remove(key);
        return result;
    }

    result = handleKeyDown(key);
    if (result.swallow) {
        m_SwallowedKeys.insert(key);
    }
    else {
        // If we never got the last key up event, don't mistake the next one for it: the host needs that one
        m_SwallowedKeys.remove(key);
    }
    return result;
}

ServerCommandMenu::KeyResult ServerCommandMenu::handleKeyDown(SDL_Scancode key)
{
    KeyResult result;

    if (m_State == State::Closed) {
        return result;
    }

    if (key == SDL_SCANCODE_ESCAPE) {
        close();
        result.swallow = true;
        result.effect = Effect::Close;
        return result;
    }

    const int digit = digitForKey(key);
    if (digit >= 0) {
        // Also swallow digits without a command, so a slip doesn't type into the host
        result.swallow = true;

        const int index = m_Page * COMMANDS_PER_PAGE + digit - 1;
        if (m_State == State::List && digit > 0 && index < m_Names.size()) {
            close();
            result.effect = Effect::Run;
            result.index = index;
        }
        return result;
    }

    if ((key == SDL_SCANCODE_PAGEUP || key == SDL_SCANCODE_PAGEDOWN) && pageCount() > 1) {
        const int page = qBound(0, m_Page + (key == SDL_SCANCODE_PAGEDOWN ? 1 : -1), pageCount() - 1);
        result.swallow = true;
        if (page != m_Page) {
            m_Page = page;
            result.effect = Effect::Redraw;
        }
    }

    return result;
}

int ServerCommandMenu::pageCount() const
{
    return (int(m_Names.size()) + COMMANDS_PER_PAGE - 1) / COMMANDS_PER_PAGE;
}

// No QString::arg() here: a name could contain "%1"
QString ServerCommandMenu::text() const
{
    QString text = QStringLiteral("Server commands");

    if (m_State == State::Loading) {
        return text + QStringLiteral("\nLoading...\nEsc: close");
    }

    if (pageCount() > 1) {
        text += QStringLiteral(" (") + QString::number(m_Page + 1) + QLatin1Char('/') +
                QString::number(pageCount()) + QLatin1Char(')');
    }

    const int first = m_Page * COMMANDS_PER_PAGE;
    for (int i = first; i < m_Names.size() && i < first + COMMANDS_PER_PAGE; i++) {
        text += QLatin1Char('\n') + QString::number(i - first + 1) + QStringLiteral("  ") + label(i);
    }

    text += pageCount() > 1 ? QStringLiteral("\nPgUp/PgDn: page  Esc: close") : QStringLiteral("\nEsc: close");
    return text;
}

QString ServerCommandMenu::label(int index) const
{
    return makeLabel(m_Names.value(index), index);
}

QString ServerCommandMenu::makeLabel(const QString& name, int index)
{
    QString label;
    bool readable = false;

    // Decomposing turns an accented letter into the plain letter and a mark, which we leave out
    const QString decomposed = name.normalized(QString::NormalizationForm_KD);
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
        return QStringLiteral("Command ") + QString::number(index + 1);
    }

    label = label.trimmed();
    if (label.size() > MAX_LABEL_LENGTH) {
        label = label.left(MAX_LABEL_LENGTH - 3).trimmed() + QStringLiteral("...");
    }
    return label;
}
