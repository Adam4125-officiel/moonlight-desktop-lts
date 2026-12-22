#pragma once

#include "clipboardsync.h"

struct HWND__;

// The Windows clipboard. Not QClipboard, because that one renders text on request, which needs a running
// GUI thread, and has no change counter. Create, use and destroy it on the GUI thread.
//
// Text from the host is marked to stay out of the clipboard history and the cloud, as it may be a password.
// read() respects these marks, so such text isn't sent to another host either.
class WinClipboard : public LocalClipboard
{
public:
    WinClipboard();
    ~WinClipboard() override;

    WinClipboard(const WinClipboard&) = delete;
    WinClipboard& operator=(const WinClipboard&) = delete;

    quint32 sequence() override;
    LocalClip read(int maxLength) override;
    bool write(const QString& text, quint32 expectedSequence) override;

private:
    // Setting the clipboard needs an owner window, and SDL may recreate the stream window
    HWND__* m_Window;
};
