#include "cursormove.h"

#include <Limelight.h>

bool CursorMove::isSwitchKey(short keyCode, char modifiers)
{
    constexpr int KEY_F1 = 0x70;
    constexpr int KEY_F13 = 0x7C;
    constexpr int ALL = MODIFIER_CTRL | MODIFIER_ALT | MODIFIER_SHIFT;

    const int key = keyCode & 0xFF;
    return key >= KEY_F1 && key <= KEY_F13 && (modifiers & ALL) == ALL;
}

void CursorMove::switchRequested(quint32 now)
{
    // Unsigned, so this is right when the time wraps around
    if (now - m_LastRequest > TIMEOUT_MS) {
        m_Requests = 0;
    }
    m_Requests++;
    m_LastRequest = now;
}

bool CursorMove::hdrModeReceived(quint32 now)
{
    if (now - m_LastRequest > TIMEOUT_MS) {
        m_Requests = 0;
    }
    if (m_Requests == 0) {
        return false;
    }

    // Two fast switches may restart the capture once or twice. A request that is left over expires.
    m_Requests--;
    return true;
}
