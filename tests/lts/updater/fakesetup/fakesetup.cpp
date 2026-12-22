// See fakesetup.pro. Writes what it sees to <own path>.txt, then waits until the test sets the event.
#include <windows.h>

#include <cstdio>
#include <string>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR arguments, int)
{
    wchar_t path[32768];
    GetModuleFileNameW(nullptr, path, 32768);
    const std::wstring exe = path;

    // A release candidate plays an installer that fails right away
    if (exe.find(L"-rc.") != std::wstring::npos) {
        return 1;
    }

    wchar_t folder[MAX_PATH];
    GetCurrentDirectoryW(MAX_PATH, folder);

    // Renaming a running exe works unless somebody has locked it
    const bool renamed = MoveFileW(exe.c_str(), (exe + L".moved").c_str());

    FILE* report = nullptr;
    if (_wfopen_s(&report, (exe + L".txt").c_str(), L"w, ccs=UTF-8") != 0) {
        return 2;
    }
    fwprintf(report, L"arguments=%ls\nfolder=%ls\nrenamed=%d\ndone\n", arguments, folder, renamed ? 1 : 0);
    fclose(report);

    const HANDLE event = OpenEventW(SYNCHRONIZE, FALSE, L"Local\\MoonlightDesktopLtsFakeSetup");
    if (event) {
        WaitForSingleObject(event, 60000);
        CloseHandle(event);
    }
    return 0;
}
