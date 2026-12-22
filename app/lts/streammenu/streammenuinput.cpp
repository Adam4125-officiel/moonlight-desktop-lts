// The parts of SdlInputHandler for the stream menu: which input goes to it instead of the host, and what its
// entries do

#include "streaming/session.h"

#include <Limelight.h>

using Input = StreamMenuModel::Input;
using Page = StreamMenuModel::Page;

namespace {

constexpr int MENU_COMBO = BACK_FLAG | LB_FLAG | RB_FLAG | Y_FLAG;
constexpr int STATISTICS_COMBO = BACK_FLAG | LB_FLAG | RB_FLAG | X_FLAG;

PadState padState(const GamepadState& state)
{
    PadState pad;
    pad.buttons = state.buttons;
    pad.lt = state.lt;
    pad.rt = state.rt;
    pad.lsX = state.lsX;
    pad.lsY = state.lsY;
    pad.rsX = state.rsX;
    pad.rsY = state.rsY;
    return pad;
}

}

StreamMenuConfig SdlInputHandler::streamMenuConfig(bool usesController)
{
    Session* session = Session::get();
    const ApolloHost host = session->m_Computer->copyApolloHost();
    const ClipboardSync* clipboard = session->clipboardSync();

    // Unknown permissions are not denied
    StreamMenuConfig config;
    config.usesController = usesController;
    config.hostKeys = host.keyboardAccess() != ApolloHost::Access::Denied;
    config.monitors = config.hostKeys && hostSwitchesMonitors();
    config.monitorNames = m_StreamMenu.hostMonitors().isAvailable();
    config.serverCommands = m_StreamMenu.serverCommands().hasCommands();
    config.sendClipboard = clipboard != nullptr && clipboard->canSend();
    config.fetchClipboard = clipboard != nullptr && clipboard->canFetch();
    config.quitGame = host.launchAccess() != ApolloHost::Access::Denied;
    config.windowControls = m_SpecialKeyCombos[KeyComboToggleFullScreen].enabled;
    config.controllerQuitCombo = qgetenv("NO_GAMEPAD_QUIT") != "1";

    config.statisticsShown = session->getOverlayManager().isOverlayEnabled(Overlay::OverlayDebug);
    config.desktopMouse = m_AbsoluteMouseMode;
    config.fullScreen = SDL_GetWindowFlags(m_Window) & SDL_WINDOW_FULLSCREEN;
    config.mouseCaptured = isCaptureActive();
    config.pointerLocked = m_PointerRegionLockActive;
    config.keyboardGrabbed = isSystemKeyCaptureActive();
    config.disconnectQuitsGame = session->m_Preferences->quitAppAfter;
    return config;
}

void SdlInputHandler::toggleStreamMenu(bool usesController, Page page)
{
    if (!m_StreamMenu.isAvailable()) {
        return;
    }

    // Ctrl+Alt+Shift+R goes to the server commands from any other page
    if (m_StreamMenu.isOpen() && (page == Page::Main || m_StreamMenu.isOn(page))) {
        closeStreamMenu();
        return;
    }

    if (!m_StreamMenu.isOpen()) {
        // Nothing may stay pressed on the host
        raiseAllKeys();
        m_KeyGate.open();
        releaseAllEmulatedMouseButtons();

        for (int i = 0; i < MAX_GAMEPADS; i++) {
            m_PadGates[i].open(padState(m_GamepadState[i]));
        }
        for (int i = 0; i < MAX_GAMEPADS; i++) {
            const bool cancelTouches = m_TouchGates[i].open();
            GamepadState* state = &m_GamepadState[i];
            if (state->controller == nullptr) {
                continue;
            }

            // This is neutral because of the gate
            sendGamepadState(state);

            if (cancelTouches) {
                LiSendControllerTouchEvent2((uint8_t)state->index, LI_TOUCH_EVENT_CANCEL_ALL, 0, 0, 0, 0, 0);
            }
#if SDL_VERSION_ATLEAST(2, 0, 14)
            if (state->gyroReportPeriodMs != 0) {
                // The host would go on turning with the last value
                SDL_zero(state->lastGyroEventData);
                LiSendControllerMotionEvent((uint8_t)state->index, LI_MOTION_TYPE_GYRO, 0, 0, 0);
            }
#endif
        }
    }

    m_StreamMenu.open(streamMenuConfig(usesController), page);
}

void SdlInputHandler::closeStreamMenu()
{
    if (m_StreamMenu.isOpen()) {
        m_StreamMenu.close();
        closeInputGates();
    }
}

void SdlInputHandler::closeInputGates()
{
    // What is still held stays on this PC until it is released
    m_KeyGate.close();
    for (int i = 0; i < MAX_GAMEPADS; i++) {
        m_PadGates[i].close(padState(m_GamepadState[i]));
        m_TouchGates[i].close();
    }
}

void SdlInputHandler::handleStreamMenuInput(Input input, int digit)
{
    const StreamMenuModel::Result result = m_StreamMenu.handleInput(input, digit);
    if (!result.closed) {
        return;
    }

    closeInputGates();

    switch (result.action) {
    case MenuAction::SwitchMonitor:
        // Never together with the keys. This host moves the mouse itself.
        if (m_StreamMenu.switchMonitor(result.value, m_MoveMouseToNewMonitor)) {
            m_CursorMove.cancel();
        }
        break;
    case MenuAction::SwitchMonitorByKey:
        monitorSwitchRequested();
        m_StreamMenu.pressHostKeys(hostKeysForMonitor(result.value));
        break;
    case MenuAction::RunServerCommand:
        m_StreamMenu.runServerCommand(result.value, result.label);
        break;
    case MenuAction::SendKeys:
        m_StreamMenu.pressHostKeys(hostKeysForMenu().at(result.value));
        break;
    case MenuAction::SendClipboard:
        if (ClipboardSync* clipboard = Session::get()->clipboardSync()) {
            clipboard->sendNow();
            m_StreamMenu.showClipboardResult(clipboard->takeManualResult());
        }
        break;
    case MenuAction::FetchClipboard:
        if (ClipboardSync* clipboard = Session::get()->clipboardSync()) {
            clipboard->fetchNow();
        }
        break;
    case MenuAction::ToggleStatistics:
        performSpecialKeyCombo(KeyComboToggleStatsOverlay);
        break;
    case MenuAction::ToggleMouseMode:
        performSpecialKeyCombo(KeyComboToggleMouseMode);
        break;
    case MenuAction::ToggleFullScreen:
        performSpecialKeyCombo(KeyComboToggleFullScreen);
        break;
    case MenuAction::Minimize:
        performSpecialKeyCombo(KeyComboToggleMinimize);
        break;
    case MenuAction::QuitGame:
        // Like disconnecting with the "quit app after" setting
        Session::get()->quitAppAfterStream();
        performSpecialKeyCombo(KeyComboQuit);
        break;
    case MenuAction::Disconnect:
        performSpecialKeyCombo(KeyComboQuit);
        break;
    case MenuAction::FreeMouse:
    case MenuAction::CaptureMouse:
        // A click may have captured the mouse while the menu was open, so don't just toggle
        if (isCaptureActive() != (result.action == MenuAction::CaptureMouse)) {
            performSpecialKeyCombo(KeyComboUngrabInput);
        }
        break;
    case MenuAction::ToggleCursor:
        performSpecialKeyCombo(KeyComboToggleCursorHide);
        break;
    case MenuAction::TypeClipboard:
        performSpecialKeyCombo(KeyComboPasteText);
        break;
    case MenuAction::TogglePointerLock:
        performSpecialKeyCombo(KeyComboTogglePointerRegionLock);
        break;
    case MenuAction::ToggleKeyboardGrab:
        performSpecialKeyCombo(KeyComboToggleKeyboardGrab);
        break;
    case MenuAction::DisconnectAndExit:
        // Not KeyComboQuitAndExit: that also quits the game
        Session::get()->exitAfterStream();
        performSpecialKeyCombo(KeyComboQuit);
        break;
    default:
        break;
    }
}

bool SdlInputHandler::handleMenuKey(const SDL_KeyboardEvent* event)
{
    const bool pressed = event->state == SDL_PRESSED;
    const bool staysHere = m_KeyGate.handleKey(event->keysym.scancode, pressed);

    if (pressed && m_StreamMenu.isOpen()) {
        if (const auto key = StreamMenuModel::inputForKey(event->keysym.scancode, event->keysym.mod & KMOD_NUM)) {
            handleStreamMenuInput(key->input, key->digit);
        }
    }
    else if (!staysHere) {
        // Don't mix the user's keys with those of the menu
        m_StreamMenu.releaseHostKeys();
    }

    return staysHere;
}

bool SdlInputHandler::handleMenuButton(GamepadState* state, int button, bool pressed)
{
    if (!m_PadGates[state - m_GamepadState].handleButton(button, pressed)) {
        return false;
    }

    if (!pressed) {
        state->buttons &= ~button;
        return true;
    }

    // First, so that this button counts as held if it closes the menu
    state->buttons |= button;

    if (state->buttons == MENU_COMBO) {
        // checkMenuCombo() comes next
        return true;
    }
    if (state->buttons == STATISTICS_COMBO) {
        // The caller handles it like without the menu, which would then show the wrong state
        closeStreamMenu();
        return true;
    }

    switch (button) {
    case UP_FLAG:
        handleStreamMenuInput(Input::Up, -1);
        break;
    case DOWN_FLAG:
        handleStreamMenuInput(Input::Down, -1);
        break;
    case LEFT_FLAG:
        handleStreamMenuInput(Input::PreviousPage, -1);
        break;
    case RIGHT_FLAG:
        handleStreamMenuInput(Input::NextPage, -1);
        break;
    case A_FLAG:
        handleStreamMenuInput(Input::Select, -1);
        break;
    case B_FLAG:
        handleStreamMenuInput(Input::Back, -1);
        break;
    }
    return true;
}

bool SdlInputHandler::checkMenuCombo(GamepadState* state, bool pressed)
{
    if (!pressed || state->buttons != MENU_COMBO || !m_StreamMenu.isAvailable()) {
        return false;
    }

    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                "Detected stream menu gamepad combo");
    toggleStreamMenu(true, Page::Main);
    return true;
}

bool SdlInputHandler::handleMenuSticks(GamepadState* state)
{
    if (!m_StreamMenu.isOpen()) {
        return false;
    }

    switch (m_PadGates[state - m_GamepadState].handleStick(padState(*state))) {
    case PadGate::Step::Up:
        handleStreamMenuInput(Input::Up, -1);
        break;
    case PadGate::Step::Down:
        handleStreamMenuInput(Input::Down, -1);
        break;
    case PadGate::Step::Left:
        handleStreamMenuInput(Input::PreviousPage, -1);
        break;
    case PadGate::Step::Right:
        handleStreamMenuInput(Input::NextPage, -1);
        break;
    case PadGate::Step::None:
        break;
    }
    return true;
}

GamepadState* SdlInputHandler::gamepadSeenByHost(GamepadState* state, GamepadState& copy)
{
    PadGate& gate = m_PadGates[state - m_GamepadState];
    if (!gate.isActive()) {
        return state;
    }

    const PadState pad = gate.filter(padState(*state));
    copy = *state;
    copy.buttons = pad.buttons;
    copy.lt = pad.lt;
    copy.rt = pad.rt;
    copy.lsX = pad.lsX;
    copy.lsY = pad.lsY;
    copy.rsX = pad.rsX;
    copy.rsY = pad.rsY;
    return &copy;
}

void SdlInputHandler::menuGamepadRemoved(int slot)
{
    // The next controller in this slot has nothing pressed
    m_PadGates[slot] = PadGate();
    m_TouchGates[slot] = TouchGate();
    if (m_StreamMenu.isOpen()) {
        m_PadGates[slot].open(PadState());
        m_TouchGates[slot].open();
    }
}

bool SdlInputHandler::hostSwitchesMonitors()
{
    const auto computer = Session::get()->m_Computer;
    QReadLocker locker(&computer->lock);
    return !computer->isNvidiaServerSoftware;
}

void SdlInputHandler::monitorSwitchRequested()
{
    m_StreamMenu.hostMonitors().keySwitchRequested();

    if (m_MoveMouseToNewMonitor && hostSwitchesMonitors()) {
        m_CursorMove.switchRequested(SDL_GetTicks());
    }
}

void SdlInputHandler::handleHostHdrMode()
{
    if (!m_CursorMove.hdrModeReceived(SDL_GetTicks())) {
        return;
    }

    int x, y;
    SDL_GetMouseState(&x, &y);
    if (m_AbsoluteMouseMode && isCaptureActive() && isMouseInVideoRegion(x, y)) {
        // The cursor of this PC is over the stream, so the host's belongs in the same place
        SDL_MouseMotionEvent event = {};
        event.type = SDL_MOUSEMOTION;
        event.timestamp = SDL_GetTicks();
        event.windowID = SDL_GetWindowID(m_Window);
        event.x = x;
        event.y = y;
        handleMouseMotionEvent(&event);
    }
    else {
        LiSendMousePositionEvent((short)(m_StreamWidth / 2), (short)(m_StreamHeight / 2),
                                 (short)m_StreamWidth, (short)m_StreamHeight);
    }
}
