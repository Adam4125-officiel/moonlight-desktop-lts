#include "winclipboard.h"

#include "clipboardprivacy.h"

#include <windows.h>

#include <cstring>
#include <cwchar>

namespace {

HGLOBAL copyToGlobal(const void* data, size_t size)
{
    HGLOBAL global = GlobalAlloc(GMEM_MOVEABLE, size);
    void* target = global ? GlobalLock(global) : nullptr;
    if (!target) {
        GlobalFree(global);
        return nullptr;
    }

    memcpy(target, data, size);
    GlobalUnlock(global);
    return global;
}

// The clipboard must be open. It owns the memory if this succeeds.
bool setData(UINT format, HGLOBAL global)
{
    if (global && !SetClipboardData(format, global)) {
        GlobalFree(global);
        return false;
    }
    return global != nullptr;
}

// The clipboard must be open
bool hasFormat(const wchar_t* name)
{
    return IsClipboardFormatAvailable(RegisterClipboardFormatW(name));
}

// The clipboard must be open
quint32 readValue(const wchar_t* name)
{
    DWORD value = 0;
    HANDLE data = GetClipboardData(RegisterClipboardFormatW(name));
    if (data && GlobalSize(data) >= sizeof(value)) {
        if (const void* source = GlobalLock(data)) {
            memcpy(&value, source, sizeof(value));
            GlobalUnlock(data);
        }
    }
    return value;
}

}

WinClipboard::WinClipboard()
    : m_Window(CreateWindowExW(0, L"STATIC", nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr))
{
}

WinClipboard::~WinClipboard()
{
    if (m_Window) {
        DestroyWindow(m_Window);
    }
}

quint32 WinClipboard::sequence()
{
    return GetClipboardSequenceNumber();
}

LocalClip WinClipboard::read(int maxLength)
{
    LocalClip clip;
    if (!m_Window || !OpenClipboard(m_Window)) {
        return clip;
    }

    clip.kind = LocalClip::Kind::Nothing;
    if (!ClipboardPrivacy::isPrivate(hasFormat, readValue)) {
        HANDLE data = GetClipboardData(CF_UNICODETEXT);
        if (const wchar_t* text = data ? static_cast<const wchar_t*>(GlobalLock(data)) : nullptr) {
            const size_t limit = qMin<size_t>(GlobalSize(data) / sizeof(wchar_t), static_cast<size_t>(maxLength) + 1);
            const size_t length = wcsnlen(text, limit);
            if (length <= static_cast<size_t>(maxLength)) {
                clip.kind = LocalClip::Kind::Text;
                clip.text = QString::fromWCharArray(text, static_cast<int>(length));
            }
            GlobalUnlock(data);
        }
    }

    // Last, because reading can make the owner provide the data, which counts as a change
    clip.sequence = GetClipboardSequenceNumber();
    CloseClipboard();
    return clip;
}

bool WinClipboard::write(const QString& text, quint32 expectedSequence)
{
    // Prepared first, so that running out of memory doesn't cost the user the current contents
    HGLOBAL global = copyToGlobal(text.utf16(), (static_cast<size_t>(text.size()) + 1) * sizeof(wchar_t));
    if (!global) {
        return false;
    }

    if (!m_Window || !OpenClipboard(m_Window)) {
        GlobalFree(global);
        return false;
    }

    bool ok = false;
    if (GetClipboardSequenceNumber() == expectedSequence && EmptyClipboard()) {
        ok = setData(CF_UNICODETEXT, global);

        // The host doesn't tell if this is a password, so keep it out of the history and the cloud
        const DWORD no = 0;
        for (const wchar_t* name : ClipboardPrivacy::ALLOW_FORMATS) {
            setData(RegisterClipboardFormatW(name), copyToGlobal(&no, sizeof(no)));
        }
    }
    else {
        GlobalFree(global);
    }

    CloseClipboard();
    return ok;
}
