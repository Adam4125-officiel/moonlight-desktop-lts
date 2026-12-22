#include "cursormove.h"

bool CursorMove::isSwitchKey(short keyCode, const QSet<quint32>& hostKeysDown)
{
    constexpr int KEY_F1 = 0x70;
    constexpr int KEY_F13 = 0x7C;

    const int key = keyCode & 0xFF;
    if (key < KEY_F1 || key > KEY_F13) {
        return false;
    }

    bool shift = false, ctrl = false, alt = false;
    for (quint32 down : hostKeysDown) {
        // The left and the right one
        shift = shift || (down & 0xFE) == 0xA0;
        ctrl = ctrl || (down & 0xFE) == 0xA2;
        alt = alt || (down & 0xFE) == 0xA4;
    }
    return shift && ctrl && alt;
}

bool CursorMove::isExpired(quint32 now) const
{
    // Unsigned, so this is right when the time wraps around
    return now - m_WaitStart > m_WaitTime;
}

void CursorMove::switchRequested(quint32 now)
{
    if (isExpired(now)) {
        m_Requests = 0;
    }
    m_Requests++;
    m_WaitStart = now;
    m_WaitTime = TIMEOUT_MS;
}

bool CursorMove::hdrModeReceived(quint32 now)
{
    if (isExpired(now)) {
        m_Requests = 0;
    }
    if (m_Requests == 0) {
        return false;
    }

    // Two fast switches may restart the capture once or twice. Don't let a request that is left over wait for long.
    m_Requests--;
    const quint32 left = m_WaitTime - (now - m_WaitStart);
    m_WaitStart = now;
    m_WaitTime = qMin(left, NEXT_SWITCH_MS);
    return true;
}
