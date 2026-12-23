#include "streammenumodel.h"

#include "hostkeys.h"
#include "menulabel.h"

namespace {

constexpr int DEFAULT_MONITORS = 4;

// Fits the main menu with every entry
constexpr int ROWS_PER_PAGE = 14;
// One digit for each row
constexpr int LIST_ROWS_PER_PAGE = 9;

// Column of the shortcuts, counted from the start of the label
constexpr int SHORTCUT_COLUMN = 27;

// The rows with a digit are 1 to 9 and then 0
constexpr int MAX_DIGITS = 10;

// Entries that belong together. A line separates them from the next ones.
enum class Group { Stream, Host, View, Leave };

Group groupOf(MenuAction action)
{
    switch (action) {
    case MenuAction::OpenMonitors:
    case MenuAction::OpenServerCommands:
    case MenuAction::SendClipboard:
    case MenuAction::FetchClipboard:
    case MenuAction::OpenKeys:
        return Group::Host;
    case MenuAction::ToggleStatistics:
    case MenuAction::ToggleMouseMode:
    case MenuAction::ToggleFullScreen:
    case MenuAction::Minimize:
    case MenuAction::OpenMore:
        return Group::View;
    case MenuAction::Disconnect:
    case MenuAction::DisconnectAndExit:
    case MenuAction::AskQuitGame:
    case MenuAction::QuitGame:
        return Group::Leave;
    default:
        return Group::Stream;
    }
}

bool opensPage(MenuAction action)
{
    switch (action) {
    case MenuAction::OpenMonitors:
    case MenuAction::OpenServerCommands:
    case MenuAction::OpenKeys:
    case MenuAction::OpenMore:
    case MenuAction::AskQuitGame:
        return true;
    default:
        return false;
    }
}

}

std::optional<StreamMenuModel::KeyInput> StreamMenuModel::inputForKey(SDL_Scancode key, bool numLock)
{
    if (!numLock) {
        // What is printed below the digits
        switch (key) {
        case SDL_SCANCODE_KP_8:
            key = SDL_SCANCODE_UP;
            break;
        case SDL_SCANCODE_KP_2:
            key = SDL_SCANCODE_DOWN;
            break;
        case SDL_SCANCODE_KP_4:
            key = SDL_SCANCODE_LEFT;
            break;
        case SDL_SCANCODE_KP_6:
            key = SDL_SCANCODE_RIGHT;
            break;
        case SDL_SCANCODE_KP_9:
            key = SDL_SCANCODE_PAGEUP;
            break;
        case SDL_SCANCODE_KP_3:
            key = SDL_SCANCODE_PAGEDOWN;
            break;
        case SDL_SCANCODE_KP_0:
        case SDL_SCANCODE_KP_1:
        case SDL_SCANCODE_KP_5:
        case SDL_SCANCODE_KP_7:
            return std::nullopt;
        default:
            break;
        }
    }

    // SDL has 0 after 9 in both blocks
    if (key >= SDL_SCANCODE_1 && key <= SDL_SCANCODE_9) {
        return KeyInput { Input::Digit, key - SDL_SCANCODE_1 + 1 };
    }
    if (key >= SDL_SCANCODE_KP_1 && key <= SDL_SCANCODE_KP_9) {
        return KeyInput { Input::Digit, key - SDL_SCANCODE_KP_1 + 1 };
    }

    switch (key) {
    case SDL_SCANCODE_0:
    case SDL_SCANCODE_KP_0:
        return KeyInput { Input::Digit, 0 };
    case SDL_SCANCODE_UP:
        return KeyInput { Input::Up, -1 };
    case SDL_SCANCODE_DOWN:
        return KeyInput { Input::Down, -1 };
    case SDL_SCANCODE_LEFT:
    case SDL_SCANCODE_PAGEUP:
        return KeyInput { Input::PreviousPage, -1 };
    case SDL_SCANCODE_RIGHT:
    case SDL_SCANCODE_PAGEDOWN:
        return KeyInput { Input::NextPage, -1 };
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER:
        return KeyInput { Input::Select, -1 };
    case SDL_SCANCODE_ESCAPE:
        return KeyInput { Input::Back, -1 };
    default:
        return std::nullopt;
    }
}

void StreamMenuModel::open(const StreamMenuConfig& config, Page page)
{
    close();
    m_Config = config;
    push(page);
}

void StreamMenuModel::close()
{
    m_Pages.clear();
    m_Notice.clear();
}

void StreamMenuModel::push(Page page)
{
    OpenPage newPage;
    newPage.page = page;

    switch (page) {
    case Page::Main:
        newPage.entries = mainEntries();
        break;
    case Page::Monitors:
    case Page::ServerCommands:
        newPage.loading = true;
        break;
    case Page::Keys:
        newPage.entries = keyEntries();
        break;
    case Page::More:
        newPage.entries = moreEntries();
        break;
    case Page::ConfirmQuit:
        newPage.entries = confirmQuitEntries();
        break;
    }

    m_Pages.append(newPage);

    if (page == Page::Monitors && !m_Config.monitorNames) {
        setMonitors({});
    }
}

QString StreamMenuModel::shortcut(char letter, const char* controllerCombo) const
{
    if (m_Config.usesController) {
        return QString::fromLatin1(controllerCombo);
    }
    return QStringLiteral("Ctrl+Alt+Shift+") + QLatin1Char(letter);
}

QVector<StreamMenuModel::Entry> StreamMenuModel::mainEntries() const
{
    QVector<Entry> entries;

    entries.append({ MenuAction::Resume, QStringLiteral("Resume"), shortcut('O', "Select+L1+R1+Y"), -1, false });
    if (m_Config.windowControls) {
        // High up: after a click captured the mouse, this is how to get it back
        entries.append({ m_Config.mouseCaptured ? MenuAction::FreeMouse : MenuAction::CaptureMouse,
                         m_Config.mouseCaptured ? QStringLiteral("Free the mouse") : QStringLiteral("Capture the mouse"),
                         shortcut('Z') });
    }
    if (m_Config.monitors) {
        entries.append({ MenuAction::OpenMonitors, QStringLiteral("Monitor..."), QString() });
    }
    if (m_Config.serverCommands) {
        entries.append({ MenuAction::OpenServerCommands, QStringLiteral("Server commands..."), shortcut('R') });
    }
    if (m_Config.sendClipboard) {
        entries.append({ MenuAction::SendClipboard, QStringLiteral("Send clipboard to the PC"), QString() });
    }
    if (m_Config.fetchClipboard) {
        entries.append({ MenuAction::FetchClipboard, QStringLiteral("Get clipboard from the PC"), QString() });
    }
    if (m_Config.hostKeys) {
        entries.append({ MenuAction::OpenKeys, QStringLiteral("Send keys..."), QString() });
    }
    entries.append({ MenuAction::ToggleStatistics,
                     m_Config.statisticsShown ? QStringLiteral("Hide statistics") : QStringLiteral("Show statistics"),
                     shortcut('S', "Select+L1+R1+X") });
    entries.append({ MenuAction::ToggleMouseMode,
                     m_Config.desktopMouse ? QStringLiteral("Mouse mode: use game") : QStringLiteral("Mouse mode: use desktop"),
                     shortcut('M') });
    if (m_Config.windowControls) {
        entries.append({ MenuAction::ToggleFullScreen,
                         m_Config.fullScreen ? QStringLiteral("Show in a window") : QStringLiteral("Full screen"),
                         shortcut('X') });
        // No digit: there are only ten, and "More..." needs one
        entries.append({ MenuAction::Minimize, QStringLiteral("Minimize"), shortcut('D'), -1, false });
    }
    entries.append({ MenuAction::OpenMore, QStringLiteral("More..."), QString() });

    // No digits here, so a slip doesn't end the stream
    entries.append({ MenuAction::Disconnect,
                     m_Config.disconnectQuitsGame ? QStringLiteral("Disconnect and quit game") : QStringLiteral("Disconnect"),
                     shortcut('Q', m_Config.controllerQuitCombo ? "Start+Select+L1+R1" : nullptr), -1, false });
    if (m_Config.quitGame) {
        entries.append({ MenuAction::AskQuitGame, QStringLiteral("Quit the game on the PC..."), QString(), -1, false });
    }

    return entries;
}

QVector<StreamMenuModel::Entry> StreamMenuModel::keyEntries() const
{
    QVector<Entry> entries;
    for (int i = 0; i < hostKeysForMenu().size(); i++) {
        entries.append({ MenuAction::SendKeys, QString::fromLatin1(hostKeysForMenu().at(i).label), QString(), i,
                         hostKeysForMenu().at(i).hasDigit });
    }
    return entries;
}

QVector<StreamMenuModel::Entry> StreamMenuModel::moreEntries() const
{
    QVector<Entry> entries;

    if (m_Config.hostKeys) {
        entries.append({ MenuAction::TypeClipboard, QStringLiteral("Type the clipboard text"), shortcut('V') });
    }
    if (m_Config.desktopMouse) {
        entries.append({ MenuAction::ToggleCursor, QStringLiteral("Show or hide the cursor"), shortcut('C') });
        entries.append({ MenuAction::TogglePointerLock,
                         m_Config.pointerLocked ? QStringLiteral("Let the mouse leave") : QStringLiteral("Keep the mouse inside"),
                         shortcut('L') });
    }
    if (m_Config.windowControls) {
        entries.append({ MenuAction::ToggleKeyboardGrab,
                         m_Config.keyboardGrabbed ? QStringLiteral("Keep system keys here") : QStringLiteral("Send system keys"),
                         shortcut('K') });
    }
    // Ctrl+Alt+Shift+E is not shown, because it also quits the game
    entries.append({ MenuAction::DisconnectAndExit, QStringLiteral("Disconnect and close Moonlight (game keeps running)"),
                     QString(), -1, false });

    return entries;
}

QVector<StreamMenuModel::Entry> StreamMenuModel::confirmQuitEntries() const
{
    return {
        { MenuAction::Back, QStringLiteral("No, go back"), QString(), -1, false },
        { MenuAction::QuitGame, QStringLiteral("Yes, quit it"), QString(), -1, false },
    };
}

void StreamMenuModel::setServerCommands(const QStringList& names, const QString& error)
{
    if (!isOn(Page::ServerCommands) || !isLoading()) {
        return;
    }

    OpenPage& page = m_Pages.last();
    page.loading = false;
    page.message = names.isEmpty() ? error : QString();
    for (int i = 0; i < names.size(); i++) {
        const QString placeholder = QStringLiteral("Command ") + QString::number(i + 1);
        page.entries.append({ MenuAction::RunServerCommand, menuLabel(names.at(i), placeholder), QString(), i, true,
                              menuName(names.at(i), placeholder) });
    }
}

void StreamMenuModel::setMonitors(const QVector<StreamMenuMonitor>& monitors)
{
    if (!isOn(Page::Monitors) || !isLoading()) {
        return;
    }

    OpenPage& page = m_Pages.last();
    page.loading = false;

    if (monitors.isEmpty()) {
        for (int i = 0; i < DEFAULT_MONITORS; i++) {
            page.entries.append({ MenuAction::SwitchMonitorByKey, QStringLiteral("Monitor ") + QString::number(i + 1), QString(), i });
        }
        return;
    }

    for (int i = 0; i < monitors.size(); i++) {
        const StreamMenuMonitor& monitor = monitors.at(i);
        const QString placeholder = QStringLiteral("Monitor ") + QString::number(i + 1);
        page.entries.append({ MenuAction::SwitchMonitor, menuLabel(monitor.label, placeholder),
                              monitor.active ? QStringLiteral("(active)") : QString(), monitor.action, true,
                              menuName(monitor.label, placeholder), monitor.active });
        if (monitor.active) {
            page.selected = i;
        }
    }
}

int StreamMenuModel::rowsPerPage(Page page)
{
    return page == Page::ServerCommands || page == Page::Monitors ? LIST_ROWS_PER_PAGE : ROWS_PER_PAGE;
}

int StreamMenuModel::entryForDigit(const OpenPage& page, int digit)
{
    const int rows = rowsPerPage(page.page);
    const int first = page.selected / rows * rows;

    int number = 1;
    for (int i = first; i < page.entries.size() && i < first + rows; i++) {
        if (page.entries.at(i).hasDigit && number <= MAX_DIGITS) {
            if (number % MAX_DIGITS == digit) {
                return i;
            }
            number++;
        }
    }
    return -1;
}

StreamMenuModel::Result StreamMenuModel::handleInput(Input input, int digit)
{
    Result result;
    if (!isOpen()) {
        return result;
    }

    result.redraw = !m_Notice.isEmpty();
    m_Notice.clear();

    OpenPage& page = m_Pages.last();
    const int count = int(page.entries.size());
    const int previous = page.selected;

    switch (input) {
    case Input::Back:
        m_Pages.removeLast();
        result.closed = m_Pages.isEmpty();
        result.redraw = true;
        return result;

    case Input::Up:
        // Never from the first entry to the last one, which often ends the stream
        page.selected = qMax(page.selected - 1, 0);
        break;

    case Input::Down:
        if (count > 0) {
            page.selected = (page.selected + 1) % count;
        }
        break;

    case Input::PreviousPage:
    case Input::NextPage:
    {
        // In the same row of the other page, or its last one
        const int rows = rowsPerPage(page.page);
        const int target = page.selected / rows + (input == Input::NextPage ? 1 : -1);
        if (target >= 0 && target * rows < count) {
            page.selected = qMin(target * rows + page.selected % rows, count - 1);
        }
        break;
    }

    case Input::Select:
        return count > 0 ? activate(page.selected) : result;

    case Input::Digit:
    {
        const int index = entryForDigit(page, digit);
        return index >= 0 ? activate(index) : result;
    }
    }

    result.redraw = result.redraw || page.selected != previous;
    return result;
}

StreamMenuModel::Result StreamMenuModel::activate(int index)
{
    m_Pages.last().selected = index;

    // A copy, because opening or closing a page moves the original
    const Entry entry = m_Pages.last().entries.at(index);

    Result result;
    result.redraw = true;

    switch (entry.action) {
    case MenuAction::Back:
        return handleInput(Input::Back);
    case MenuAction::OpenKeys:
        push(Page::Keys);
        return result;
    case MenuAction::OpenMore:
        push(Page::More);
        return result;
    case MenuAction::AskQuitGame:
        push(Page::ConfirmQuit);
        return result;
    case MenuAction::OpenMonitors:
        push(Page::Monitors);
        if (isLoading()) {
            result.action = entry.action;
        }
        return result;
    case MenuAction::OpenServerCommands:
        push(Page::ServerCommands);
        result.action = entry.action;
        return result;
    default:
        close();
        result.closed = true;
        result.action = entry.action;
        result.value = entry.value;
        result.label = entry.hostName.isEmpty() ? entry.label : entry.hostName;
        return result;
    }
}

QString StreamMenuModel::title(Page page)
{
    switch (page) {
    case Page::Monitors:
        return QStringLiteral("Monitor");
    case Page::ServerCommands:
        return QStringLiteral("Server commands");
    case Page::Keys:
        return QStringLiteral("Send keys");
    case Page::More:
        return QStringLiteral("More");
    case Page::ConfirmQuit:
        return QStringLiteral("Quit the game on the PC?");
    default:
        return QStringLiteral("Moonlight menu");
    }
}

MenuView::Row StreamMenuModel::viewOf(const Entry& entry)
{
    MenuView::Row row;
    row.label = entry.label;
    row.detail = entry.shortcut;
    row.submenu = opensPage(entry.action);
    row.warning = groupOf(entry.action) == Group::Leave;

    if (!entry.hostName.isEmpty()) {
        row.label = entry.hostName;
        row.detail = entry.active ? QStringLiteral("Current") : QString();
        row.hostText = true;
        return row;
    }

    if (row.submenu && row.label.endsWith(QStringLiteral("..."))) {
        // The arrow says the same
        row.label.chop(3);
    }

    // "Win+D (desktop)": the explanation has its own column
    const int bracket = int(row.label.indexOf(QStringLiteral(" (")));
    if (row.detail.isEmpty() && bracket > 0 && row.label.endsWith(QLatin1Char(')'))) {
        row.detail = row.label.mid(bracket + 2).chopped(1);
        row.detail[0] = row.detail.at(0).toUpper();
        row.label.truncate(bracket);
    }
    return row;
}

MenuView StreamMenuModel::view() const
{
    MenuView view;
    if (!isOpen()) {
        return view;
    }

    const OpenPage& page = m_Pages.last();
    const int rows = rowsPerPage(page.page);
    const int count = int(page.entries.size());
    const int first = page.selected / rows * rows;

    view.title = title(page.page);
    view.page = first / rows + 1;
    view.pages = (count + rows - 1) / rows;
    view.status = page.loading ? QStringLiteral("Loading...") : page.message;
    view.message = m_Notice;

    int number = 1;
    for (int i = first; i < count && i < first + rows; i++) {
        const Entry& entry = page.entries.at(i);

        MenuView::Row row = viewOf(entry);
        row.selected = i == page.selected;
        row.firstOfGroup = i > first && page.page != Page::ConfirmQuit &&
                groupOf(entry.action) != groupOf(page.entries.at(i - 1).action);
        if (entry.hasDigit && number <= MAX_DIGITS) {
            // There is no use for the digits with a controller
            row.digit = m_Config.usesController ? QString() : QString::number(number % MAX_DIGITS);
            number++;
        }
        view.rows.append(row);
    }

    if (view.pages > 1) {
        view.hints.append({ { QStringLiteral("Left"), QStringLiteral("Right") }, QStringLiteral("Page") });
    }
    if (count > 0) {
        view.hints.append({ { m_Config.usesController ? QStringLiteral("A") : QStringLiteral("Enter") },
                            QStringLiteral("Select") });
    }
    view.hints.append({ { m_Config.usesController ? QStringLiteral("B") : QStringLiteral("Esc") },
                        m_Pages.size() == 1 ? QStringLiteral("Close") : QStringLiteral("Back") });
    return view;
}

// No QString::arg() here: a name could contain "%1"
QString StreamMenuModel::text() const
{
    if (!isOpen()) {
        return QString();
    }

    const OpenPage& page = m_Pages.last();
    const int rows = rowsPerPage(page.page);
    const int count = int(page.entries.size());
    const int pages = (count + rows - 1) / rows;
    const int first = page.selected / rows * rows;

    QString text = title(page.page);
    if (pages > 1) {
        text += QStringLiteral(" (") + QString::number(first / rows + 1) + QLatin1Char('/') +
                QString::number(pages) + QLatin1Char(')');
    }

    if (page.loading) {
        text += QStringLiteral("\nLoading...");
    }
    if (!page.message.isEmpty()) {
        text += QLatin1Char('\n') + page.message;
    }

    int number = 1;
    for (int i = first; i < count && i < first + rows; i++) {
        const Entry& entry = page.entries.at(i);

        text += i == page.selected ? QStringLiteral("\n> ") : QStringLiteral("\n  ");
        if (entry.hasDigit && number <= MAX_DIGITS) {
            // There is no use for the digits with a controller
            text += m_Config.usesController ? QString() : QString::number(number % MAX_DIGITS) + QStringLiteral("  ");
            number++;
        }
        else if (!m_Config.usesController && page.page != Page::ConfirmQuit) {
            text += QStringLiteral("   ");
        }

        if (entry.shortcut.isEmpty()) {
            text += entry.label;
        }
        else {
            // Long labels, like monitor names, just push it to the right
            text += entry.label.leftJustified(SHORTCUT_COLUMN - 1) + QLatin1Char(' ') + entry.shortcut;
        }
    }

    if (!m_Notice.isEmpty()) {
        text += QLatin1Char('\n') + menuPlainText(m_Notice);
    }

    text += QLatin1Char('\n');
    if (pages > 1) {
        text += QStringLiteral("Left/Right: page  ");
    }
    if (count > 0) {
        text += m_Config.usesController ? QStringLiteral("A: select  ") : QStringLiteral("Enter: select  ");
    }
    const bool isRoot = m_Pages.size() == 1;
    if (m_Config.usesController) {
        text += isRoot ? QStringLiteral("B: close") : QStringLiteral("B: back");
    }
    else {
        text += isRoot ? QStringLiteral("Esc: close") : QStringLiteral("Esc: back");
    }
    return text;
}
