#include "streammenu.h"
#include "menulabel.h"
#include "menupanel.h"
#include "menusurface.h"

#include "backend/nvcomputer.h"
#include "streaming/video/overlaymanager.h"

#include <Limelight.h>

#define MESSAGE_TIME_MS 4000

// A few frames of a game
#define HOST_KEYS_TIME_MS 50

namespace {

// Never 0. Not restarted with each stream, so a late event can't match something in the next one.
quint32 nextId()
{
    static quint32 lastId = 0;
    if (++lastId == 0) {
        ++lastId;
    }
    return lastId;
}

// The id of a timer, or 0 to draw the menu again
void pushEvent(void* id)
{
    SDL_Event event = {};
    event.type = SDL_USEREVENT;
    event.user.code = SDL_CODE_STREAM_MENU;
    event.user.data1 = id;
    SDL_PushEvent(&event);
}

Uint32 timerCallback(Uint32, void* param)
{
    pushEvent(param);
    return 0;
}

SDL_TimerID startTimer(Uint32 ms, quint32 id)
{
    return SDL_AddTimer(ms, timerCallback, (void*)(uintptr_t)id);
}

void sendHostKeys(const QVector<HostKeyEvent>& events)
{
    for (const HostKeyEvent& event : events) {
        LiSendKeyboardEvent2(event.keyCode, event.pressed ? KEY_ACTION_DOWN : KEY_ACTION_UP, event.modifiers, 0);
    }
}

}

StreamMenu::StreamMenu(QSharedPointer<NvComputer> computer, Overlay::OverlayManager& overlayManager)
    : m_OverlayManager(overlayManager),
#ifdef STEAM_LINK
      // Its renderer can't show our overlay
      m_Available(false),
#else
      m_Available(true),
#endif
      m_ServerCommands(computer, {
          [this](const QStringList& names, const QString& error) {
              m_Model.setServerCommands(names, error);
              showMenu();
          },
          [this](const QString& message) {
              showMessage(message);
          }
      }),
      m_HostMonitors(computer, {
          [this](const QVector<HostMonitor>& monitors) {
              m_Monitors = monitors;

              QVector<StreamMenuMonitor> entries;
              for (int i = 0; i < monitors.size(); i++) {
                  entries.append({ monitors.at(i).label, i, monitors.at(i).capturing });
              }
              m_Model.setMonitors(entries);
              showMenu();
          },
          [this](const HostMonitor& monitor) {
              showMessage(QStringLiteral("The PC did not switch to this monitor:\n") +
                          menuName(monitor.label, QStringLiteral("Monitor")));
          }
      })
{
    m_OverlayManager.setServerCommandsPainter([this]() { return paint(); });
}

StreamMenu::~StreamMenu()
{
    m_OverlayManager.setServerCommandsPainter(nullptr);
    stopMessageTimer();
    if (m_HostKeysTimer != 0) {
        SDL_RemoveTimer(m_HostKeysTimer);
    }
}

void StreamMenu::open(const StreamMenuConfig& config, StreamMenuModel::Page page)
{
    m_ServerCommands.cancelLoading();
    m_HostMonitors.cancelLoading();
    m_Model.open(config, page);

    if (page == StreamMenuModel::Page::ServerCommands) {
        loadList(MenuAction::OpenServerCommands);
    }
    showMenu();
}

void StreamMenu::close()
{
    if (m_Model.isOpen()) {
        m_Model.close();
        m_ServerCommands.cancelLoading();
        m_HostMonitors.cancelLoading();
        hideOverlay();
    }
}

StreamMenuModel::Result StreamMenu::handleInput(StreamMenuModel::Input input, int digit)
{
    const StreamMenuModel::Result result = m_Model.handleInput(input, digit);

    if (!m_Model.isLoading()) {
        m_ServerCommands.cancelLoading();
        m_HostMonitors.cancelLoading();
    }

    if (result.closed) {
        hideOverlay();
    }
    else {
        loadList(result.action);
        if (result.redraw) {
            showMenu();
        }
    }
    return result;
}

void StreamMenu::loadList(MenuAction action)
{
    if (action == MenuAction::OpenServerCommands) {
        m_ServerCommands.load();
    }
    else if (action == MenuAction::OpenMonitors) {
        m_HostMonitors.load();
    }
}

bool StreamMenu::switchMonitor(int index, bool centerCursor)
{
    if (index < 0 || index >= m_Monitors.size() || !m_HostMonitors.needsSwitch(m_Monitors.at(index))) {
        return false;
    }

    m_HostMonitors.switchTo(m_Monitors.at(index), centerCursor);
    return true;
}

void StreamMenu::runServerCommand(int index, const QString& label)
{
    if (!m_ServerCommands.run(index, label)) {
        showMessage(QStringLiteral("The last command is still being sent"));
    }
}

void StreamMenu::showClipboardResult(std::optional<ClipboardSync::ManualResult> result)
{
    if (!result) {
        return;
    }

    switch (*result) {
    case ClipboardSync::ManualResult::Sent:
        showMessage(QStringLiteral("Clipboard sent to the PC"));
        break;
    case ClipboardSync::ManualResult::Fetched:
        showMessage(QStringLiteral("Clipboard copied from the PC"));
        break;
    case ClipboardSync::ManualResult::NoText:
        showMessage(QStringLiteral("The clipboard has no text to copy"));
        break;
    case ClipboardSync::ManualResult::Failed:
        showMessage(QStringLiteral("Could not copy the clipboard"));
        break;
    }
}

void StreamMenu::pressHostKeys(const HostKeys& keys)
{
    releaseHostKeys();

    sendHostKeys(hostKeysDown(keys));
    m_HostKeys = keys;
    m_HostKeysId = nextId();
    m_HostKeysTimer = startTimer(HOST_KEYS_TIME_MS, m_HostKeysId);
    if (m_HostKeysTimer == 0) {
        releaseHostKeys();
    }
}

void StreamMenu::releaseHostKeys()
{
    if (m_HostKeys) {
        SDL_RemoveTimer(m_HostKeysTimer);
        m_HostKeysTimer = 0;
        m_HostKeysId = 0;
        sendHostKeys(hostKeysUp(*m_HostKeys));
        m_HostKeys.reset();
    }
}

void StreamMenu::handleUserEvent(const SDL_UserEvent* event)
{
    if (event->code == SDL_CODE_SERVER_COMMANDS) {
        m_ServerCommands.handleUserEvent();
        return;
    }
    if (event->code == SDL_CODE_HOST_MONITORS) {
        m_HostMonitors.handleUserEvent();
        return;
    }

    const quint32 id = (quint32)(uintptr_t)event->data1;
    if (id == 0) {
        redraw();
        return;
    }
    if (id == m_MessageId) {
        hideOverlay();
    }
    else if (id == m_HostKeysId) {
        releaseHostKeys();
    }
}

void StreamMenu::showMenu()
{
    if (m_Model.isOpen()) {
        stopMessageTimer();
        showText(m_Model.text());
    }
}

void StreamMenu::showMessage(const QString& message)
{
    if (m_Model.isOpen()) {
        // It was opened again before the result came
        m_Model.setNotice(message);
        showMenu();
        return;
    }

    stopMessageTimer();
    m_Message = message;
    showText(menuPlainText(message));
    m_MessageId = nextId();
    m_MessageTimer = startTimer(MESSAGE_TIME_MS, m_MessageId);
}

SDL_Surface* StreamMenu::paint() const
{
    MenuView view;
    if (m_Model.isOpen()) {
        view = m_Model.view();
    }
    else {
        view.message = m_Message;
    }

    int width = 0, height = 0;
    if (m_Window != nullptr) {
        SDL_GetWindowSize(m_Window, &width, &height);
    }
    return menuSurface(drawMenuPanel(view, QSize(width, height)));
}

// The text is only seen if the panel can't be drawn
void StreamMenu::showText(const QString& text)
{
    m_OverlayManager.setOverlayFontSize(Overlay::OverlayServerCommands, fontSize());
    m_OverlayManager.updateOverlayText(Overlay::OverlayServerCommands, text.toUtf8().constData());
    m_OverlayManager.setOverlayState(Overlay::OverlayServerCommands, true);
}

void StreamMenu::redraw()
{
    m_OverlayManager.setOverlayFontSize(Overlay::OverlayServerCommands, fontSize());
    m_OverlayManager.setOverlayTextUpdated(Overlay::OverlayServerCommands);
}

void StreamMenu::requestRedraw()
{
    pushEvent(nullptr);
}

void StreamMenu::hideOverlay()
{
    stopMessageTimer();
    m_OverlayManager.setOverlayState(Overlay::OverlayServerCommands, false);
}

void StreamMenu::stopMessageTimer()
{
    m_MessageId = 0;
    if (m_MessageTimer != 0) {
        SDL_RemoveTimer(m_MessageTimer);
        m_MessageTimer = 0;
    }
}

int StreamMenu::fontSize() const
{
    int width = 0, height = 0;
    if (m_Window != nullptr) {
        SDL_GetWindowSize(m_Window, &width, &height);
    }

    // 24 at 720p, 27 at 1080p and 54 at 4K. A line of the menu has up to 56 characters, each about 0.6 times as wide
    // as the font size. The overlay is 2048 pixels wide at most, see OverlayManager.
    const int size = qMax(24, height / 40);
    return qBound(12, qMin(size, width / 35), 54);
}
