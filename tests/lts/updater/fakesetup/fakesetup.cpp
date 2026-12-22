// See fakesetup.pro. Writes what it sees to <own path>.txt, then waits until the test sets the event. In place of
// MoonlightRestart.exe, it writes to <own folder>.txt.
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cwctype>
#include <string>

namespace {

void waitForTest()
{
    const HANDLE event = OpenEventW(SYNCHRONIZE, FALSE, L"Local\\MoonlightDesktopLtsFakeSetup");
    if (event) {
        WaitForSingleObject(event, 60000);
        CloseHandle(event);
    }
}

// It got two process handles. Reports what can be done with them.
int playRestarter(const std::wstring& exe, const wchar_t* folder)
{
    FILE* report = nullptr;
    if (_wfopen_s(&report, (exe.substr(0, exe.rfind(L'\\')) + L".txt").c_str(), L"w, ccs=UTF-8") != 0) {
        return 2;
    }
    fwprintf(report, L"folder=%ls\n", folder);
    for (int i = 1; i < 3; i++) {
        const HANDLE process = reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(wcstoull(__wargv[i], nullptr, 10)));
        DWORD exitCode = 0;
        fwprintf(report, L"process%d=%lu wait=%lu exit=%d terminate=%d\n", i, GetProcessId(process),
                 WaitForSingleObject(process, 0), GetExitCodeProcess(process, &exitCode), TerminateProcess(process, 99));
    }
    fwprintf(report, L"done\n");
    fclose(report);
    waitForTest();
    return 0;
}

}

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

    if (__argc == 3 && iswdigit(__wargv[1][0])) {
        return playRestarter(exe, folder);
    }

    // Renaming a running exe works unless somebody has locked it
    const bool renamed = MoveFileW(exe.c_str(), (exe + L".moved").c_str());

    FILE* report = nullptr;
    if (_wfopen_s(&report, (exe + L".txt").c_str(), L"w, ccs=UTF-8") != 0) {
        return 2;
    }
    fwprintf(report, L"arguments=%ls\nfolder=%ls\nrenamed=%d\ndone\n", arguments, folder, renamed ? 1 : 0);
    fclose(report);

    waitForTest();
    return 0;
}
