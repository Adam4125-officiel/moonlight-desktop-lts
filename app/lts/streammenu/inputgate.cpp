#include "inputgate.h"

#include <cstdlib>

namespace {

// Sticks rarely rest at exactly 0
constexpr int STICK_REST = 8000;
constexpr int STICK_PUSHED = 20000;
constexpr int STICK_RELEASED = 12000;
constexpr int TRIGGER_REST = 30;

bool isStickAtRest(short x, short y)
{
    return std::abs(int(x)) < STICK_REST && std::abs(int(y)) < STICK_REST;
}

}

bool KeyGate::handleKey(SDL_Scancode key, bool pressed)
{
    if (!pressed) {
        const bool wasLocal = m_LocalKeys.remove(key);
        m_HostKeys.remove(key);
        return wasLocal || m_Open;
    }

    if (m_Open) {
        m_LocalKeys.insert(key);
        return true;
    }

    // If we never got the last key up event, don't mistake the next one for it: the host needs that one
    m_LocalKeys.remove(key);
    m_HostKeys.insert(key);
    return false;
}

void KeyGate::open()
{
    m_Open = true;
    m_LocalKeys.unite(m_HostKeys);
    m_HostKeys.clear();
}

void KeyGate::close()
{
    m_Open = false;
}

void PadGate::open(const PadState& state)
{
    m_Open = true;

    // A stick that is already pushed must not move the selection
    m_StickStep = stickDirection(state, STICK_RELEASED);
}

void PadGate::close(const PadState& state)
{
    m_Open = false;
    m_LocalButtons = state.buttons;
    m_LocalLt = state.lt > TRIGGER_REST;
    m_LocalRt = state.rt > TRIGGER_REST;
    m_LocalLs = !isStickAtRest(state.lsX, state.lsY);
    m_LocalRs = !isStickAtRest(state.rsX, state.rsY);
}

bool PadGate::handleButton(int button, bool pressed)
{
    if (m_Open) {
        return true;
    }

    const bool wasLocal = m_LocalButtons & button;
    m_LocalButtons &= ~button;
    return wasLocal && !pressed;
}

PadGate::Step PadGate::handleStick(const PadState& state)
{
    // The two thresholds keep a stick near one of them from making many steps
    if (m_StickStep != Step::None) {
        if (stickDirection(state, STICK_RELEASED) == Step::None) {
            m_StickStep = Step::None;
        }
        return Step::None;
    }

    m_StickStep = stickDirection(state, STICK_PUSHED);
    return m_StickStep;
}

PadState PadGate::filter(const PadState& state)
{
    if (m_Open) {
        return PadState();
    }

    m_LocalLt = m_LocalLt && state.lt > TRIGGER_REST;
    m_LocalRt = m_LocalRt && state.rt > TRIGGER_REST;
    m_LocalLs = m_LocalLs && !isStickAtRest(state.lsX, state.lsY);
    m_LocalRs = m_LocalRs && !isStickAtRest(state.rsX, state.rsY);

    PadState result = state;
    result.buttons &= ~m_LocalButtons;
    if (m_LocalLt) {
        result.lt = 0;
    }
    if (m_LocalRt) {
        result.rt = 0;
    }
    if (m_LocalLs) {
        result.lsX = result.lsY = 0;
    }
    if (m_LocalRs) {
        result.rsX = result.rsY = 0;
    }
    return result;
}

bool PadGate::isActive() const
{
    return m_Open || m_LocalButtons != 0 || m_LocalLt || m_LocalRt || m_LocalLs || m_LocalRs;
}

PadGate::Step PadGate::stickDirection(const PadState& state, int threshold)
{
    const int x = std::abs(int(state.lsX));
    const int y = std::abs(int(state.lsY));
    if (qMax(x, y) < threshold) {
        return Step::None;
    }
    if (y >= x) {
        return state.lsY > 0 ? Step::Up : Step::Down;
    }
    return state.lsX > 0 ? Step::Right : Step::Left;
}

bool MouseGate::handleButton(int button, bool pressed)
{
    // Also for a press: if we never got the last release, the next one is not mistaken for it
    const bool wasLocal = m_LocalButtons.remove(button);
    if (pressed) {
        return false;
    }

    m_HostButtons.remove(button);
    return wasLocal;
}

QVector<int> MouseGate::release()
{
    QVector<int> hostButtons;
    for (auto it = m_HostButtons.constBegin(); it != m_HostButtons.constEnd(); ++it) {
        m_LocalButtons.insert(it.key());
        hostButtons.append(it.value());
    }
    m_HostButtons.clear();
    return hostButtons;
}

FullScreenCapture captureAfterFullScreenChange(bool fullScreen, bool gameMouse, bool captured, bool locked)
{
    if (fullScreen) {
        return captured ? FullScreenCapture::Keep : FullScreenCapture::Capture;
    }
    if (gameMouse) {
        return captured ? FullScreenCapture::Free : FullScreenCapture::Keep;
    }
    return locked ? FullScreenCapture::Unlock : FullScreenCapture::Keep;
}

bool TouchGate::handleFinger(int touchpad, int finger, Event event)
{
    const int id = touchpad * 256 + finger;

    if (m_Open) {
        return true;
    }

    switch (event) {
    case Event::Down:
        m_HostFingers.insert(id);
        return false;
    case Event::Up:
        return !m_HostFingers.remove(id);
    default:
        // A finger that went down while the menu was open stays here
        return !m_HostFingers.contains(id);
    }
}

bool TouchGate::open()
{
    m_Open = true;

    const bool hadFingers = !m_HostFingers.isEmpty();
    m_HostFingers.clear();
    return hadFingers;
}
