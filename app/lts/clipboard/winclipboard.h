#pragma once

#include "clipboardsync.h"

struct HWND__;

// The Windows clipboard. Not QClipboard, because that one renders text on request, which needs a running
// GUI thread, and has no change counter. Create, use and destroy it on the GUI thread.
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
