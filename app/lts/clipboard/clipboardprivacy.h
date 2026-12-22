#pragma once

#include <QtGlobal>

// Clipboard formats that programs, mostly password managers, set to keep text out of clipboard tools.
// Apart from Windows itself, so that this can be tested anywhere.
namespace ClipboardPrivacy
{

// Private if present, whatever they contain
constexpr const wchar_t* EXCLUDE_FORMATS[] = {
    L"ExcludeClipboardContentFromMonitorProcessing",
    L"Clipboard Viewer Ignore",
};

// Private if present with the value 0
constexpr const wchar_t* ALLOW_FORMATS[] = {
    L"CanIncludeInClipboardHistory",
    L"CanUploadToCloudClipboard",
};

// hasFormat takes a name and returns a bool. readValue takes a name and returns a quint32, 0 if it can't be read.
template<typename HasFormat, typename ReadValue>
bool isPrivate(HasFormat hasFormat, ReadValue readValue)
{
    for (const wchar_t* name : EXCLUDE_FORMATS) {
        if (hasFormat(name)) {
            return true;
        }
    }

    for (const wchar_t* name : ALLOW_FORMATS) {
        if (hasFormat(name) && readValue(name) == 0) {
            return true;
        }
    }

    return false;
}

}
