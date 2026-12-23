#pragma once

#include "menuview.h"

#include "SDL_compat.h"

#include <QString>
#include <QStringList>
#include <QVector>

#include <optional>

enum class MenuAction
{
    None,
    Resume,
    FreeMouse,
    CaptureMouse,

    // Submenus
    OpenMonitors,
    OpenServerCommands,
    OpenKeys,
    OpenMore,
    AskQuitGame,
    Back,

    SwitchMonitor,    // The value is StreamMenuMonitor::action
    SwitchMonitorByKey, // The value is the index for hostKeysForMonitor()
    RunServerCommand, // The value is the index in the host's list
    SendKeys,         // The value is the index in hostKeysForMenu()
    SendClipboard,
    FetchClipboard,
    ToggleStatistics,
    ToggleMouseMode,
    ToggleFullScreen,
    Minimize,
    Disconnect,
    QuitGame,

    // In the "More" submenu
    ToggleCursor,
    TypeClipboard,
    TogglePointerLock,
    ToggleKeyboardGrab,
    DisconnectAndExit
};

struct StreamMenuMonitor
{
    QString label;       // May be any text from the host
    int action = 0;      // Given back when it is picked
    bool active = false; // Shown on the stream right now
};

// What works with this host and setup, and what is on. Everything else is hidden.
struct StreamMenuConfig
{
    bool usesController = false; // Opened with a controller: show its buttons instead of keys

    bool hostKeys = false; // The host takes keys from us
    bool monitors = false; // The host switches monitors
    bool monitorNames = false; // Its list of monitors must be loaded first
    bool serverCommands = false;
    bool sendClipboard = false;
    bool fetchClipboard = false;
    bool quitGame = false;
    bool windowControls = false; // Full screen, minimize, free the mouse, system keys
    bool controllerQuitCombo = true;

    bool statisticsShown = false;
    bool desktopMouse = false; // Some entries only work in this mode
    bool fullScreen = false;
    bool mouseCaptured = false;
    bool pointerLocked = false;
    bool keyboardGrabbed = false;
    bool disconnectQuitsGame = false;
};

// The entries, pages and selection of the menu. It knows nothing about the host, the overlay or threads.
class StreamMenuModel
{
public:
    enum class Page
    {
        Main,
        Monitors,
        ServerCommands,
        Keys,
        More,
        ConfirmQuit
    };

    enum class Input
    {
        Up,
        Down,
        PreviousPage,
        NextPage,
        Select,
        Back,
        Digit
    };

    struct KeyInput
    {
        Input input;
        int digit;
    };

    struct Result
    {
        bool redraw = false;
        bool closed = false; // The action comes after closing

        // OpenMonitors and OpenServerCommands mean that the list must be loaded. The page is already open.
        MenuAction action = MenuAction::None;
        int value = -1;
        QString label;
    };

    // The keys are matched by position, because the top row has no digits on some layouts (AZERTY)
    static std::optional<KeyInput> inputForKey(SDL_Scancode key, bool numLock);

    // Starting on another page than Main leaves out the way back to it. If the page needs a list, it is loading.
    void open(const StreamMenuConfig& config, Page page = Page::Main);
    void close();

    bool isOpen() const { return !m_Pages.isEmpty(); }
    bool isOn(Page page) const { return isOpen() && m_Pages.last().page == page; }
    bool isLoading() const { return isOpen() && m_Pages.last().loading; }

    Result handleInput(Input input, int digit = -1);

    // The lists that were loaded. Ignored if their page isn't waiting for them anymore.
    // The error is shown if there are no names.
    void setServerCommands(const QStringList& names, const QString& error = QString());
    // An empty list means that it couldn't be loaded, and gives "Monitor 1" to "Monitor 4" with SwitchMonitorByKey
    void setMonitors(const QVector<StreamMenuMonitor>& monitors);

    // Shown below the entries until the next input. May have several lines.
    void setNotice(const QString& notice) { m_Notice = notice; }

    // What the panel shows
    MenuView view() const;

    // The same as printable ASCII and line breaks, for when the panel can't be drawn
    QString text() const;

private:
    struct Entry
    {
        MenuAction action;
        QString label;
        QString shortcut;
        int value = -1;
        bool hasDigit = true;
        QString hostName = QString(); // Text from the host. The label is its ASCII form.
        bool active = false;          // The monitor that is streamed
    };

    struct OpenPage
    {
        Page page;
        QVector<Entry> entries;
        int selected = 0;
        bool loading = false;
        QString message; // Instead of entries
    };

    void push(Page page);
    QVector<Entry> mainEntries() const;
    QVector<Entry> keyEntries() const;
    QVector<Entry> moreEntries() const;
    QVector<Entry> confirmQuitEntries() const;
    QString shortcut(char letter, const char* controllerCombo = nullptr) const;
    Result activate(int index);
    static MenuView::Row viewOf(const Entry& entry);

    static QString title(Page page);
    static int rowsPerPage(Page page);
    static int entryForDigit(const OpenPage& page, int digit);

    StreamMenuConfig m_Config;
    QVector<OpenPage> m_Pages; // The last one is shown
    QString m_Notice;
};
