// MoonlightRestart.exe: starts Moonlight again when the installer of an update has ended.
//
// Moonlight copies this program from the install folder to a temporary folder, because the installer replaces the
// original, and starts it right after the installer. It never has more rights than Moonlight had. It starts one program at
// most, once: Moonlight.exe in the folder that the installer recorded in HKLM. It leaves nothing behind but its own
// file, which Moonlight deletes later.
//
// Arguments: two inherited process handles as decimal numbers, the installer's and that of the Moonlight that quits.

#include "restartplan.h"

#include <windows.h>
#include <tlhelp32.h>
#include <userenv.h>

#include <cstdlib>
#include <string>
#include <vector>

namespace {

constexpr DWORD k_InstallerTimeoutMs = 60 * 60 * 1000;
constexpr DWORD k_OldMoonlightTimeoutMs = 2 * 60 * 1000;

// If Moonlight is not open, the message is all that the user finds when coming back to the PC
constexpr DWORD k_MessageTimeoutMs = 60 * 60 * 1000;

// Otherwise it is in front of Moonlight, where a gamepad can't close it
constexpr DWORD k_ShortMessageTimeoutMs = 2 * 60 * 1000;

// Closes itself
class Handle
{
public:
    explicit Handle(HANDLE handle) : m_Handle(handle == INVALID_HANDLE_VALUE ? nullptr : handle) {}
    ~Handle()
    {
        if (m_Handle) {
            CloseHandle(m_Handle);
        }
    }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;

    HANDLE get() const { return m_Handle; }
    explicit operator bool() const { return m_Handle != nullptr; }

private:
    HANDLE m_Handle;
};

// A process handle from the command line, or null if it is none
HANDLE inheritedProcess(const wchar_t* text)
{
    const HANDLE handle = reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(std::wcstoull(text, nullptr, 10)));
    return handle && GetProcessId(handle) != 0 ? handle : nullptr;
}

// Only administrators can change this value. See UpdateLauncher::recordedInstallFolder().
std::wstring recordedInstallFolder()
{
    std::vector<wchar_t> buffer(32768);
    DWORD size = static_cast<DWORD>(buffer.size() * sizeof(wchar_t));
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"Software\\Moonlight Desktop LTS", L"InstallFolder",
                     RRF_RT_REG_SZ | RRF_NOEXPAND | RRF_SUBKEY_WOW6464KEY, nullptr, buffer.data(), &size) != ERROR_SUCCESS) {
        return std::wstring();
    }

    std::wstring folder = buffer.data();
    if (!folder.empty() && folder.back() != L'\\') {
        folder += L'\\';
    }
    return folder;
}

// Tells files apart whatever their paths look like
bool identify(const std::wstring& path, BY_HANDLE_FILE_INFORMATION* info)
{
    const Handle file(CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr));
    return file && GetFileInformationByHandle(file.get(), info);
}

// Whether the user has opened Moonlight in the meantime. True if that can't be ruled out. Other users don't matter.
bool isRunning(const BY_HANDLE_FILE_INFORMATION& exe)
{
    DWORD ourSession = 0;
    const Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    if (!snapshot || !ProcessIdToSessionId(GetCurrentProcessId(), &ourSession)) {
        return true;
    }

    std::vector<wchar_t> path(32768);
    PROCESSENTRY32W entry = {};
    entry.dwSize = sizeof(entry);
    for (BOOL more = Process32FirstW(snapshot.get(), &entry); more; more = Process32NextW(snapshot.get(), &entry)) {
        DWORD session = 0;
        if (CompareStringOrdinal(entry.szExeFile, -1, L"Moonlight.exe", -1, TRUE) != CSTR_EQUAL ||
            !ProcessIdToSessionId(entry.th32ProcessID, &session) || session != ourSession) {
            continue;
        }

        const Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID));
        if (!process && GetLastError() == ERROR_INVALID_PARAMETER) {
            // It has ended in the meantime
            continue;
        }

        // Official Moonlight's exe has the same name
        DWORD length = static_cast<DWORD>(path.size());
        BY_HANDLE_FILE_INFORMATION other = {};
        if (!process || !QueryFullProcessImageNameW(process.get(), 0, path.data(), &length) ||
            !identify(path.data(), &other) ||
            (other.dwVolumeSerialNumber == exe.dwVolumeSerialNumber && other.nFileIndexHigh == exe.nFileIndexHigh &&
             other.nFileIndexLow == exe.nFileIndexLow)) {
            return true;
        }
    }
    return false;
}

bool startMoonlight(const std::wstring& exe, const std::wstring& folder)
{
    // Not our own environment: the old version has put its settings for Qt and SDL there
    void* environment = nullptr;
    HANDLE token = nullptr;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY | TOKEN_DUPLICATE, &token)) {
        if (!CreateEnvironmentBlock(&environment, token, FALSE)) {
            environment = nullptr;
        }
        CloseHandle(token);
    }

    std::wstring commandLine = L"\"" + exe + L"\"";
    STARTUPINFOW startup = {};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process = {};
    const BOOL started = CreateProcessW(exe.c_str(), commandLine.data(), nullptr, nullptr, FALSE,
                                        CREATE_UNICODE_ENVIRONMENT, environment, folder.c_str(), &startup, &process);
    if (environment) {
        DestroyEnvironmentBlock(environment);
    }
    if (!started) {
        return false;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}

void show(RestartPlan::Message message, DWORD exitCode)
{
    std::wstring text;
    switch (message) {
    case RestartPlan::Message::None:
        return;
    case RestartPlan::Message::WindowsMustRestart:
        text = L"The update is installed, but Windows has to restart to finish it.\n\n"
               L"Restart your PC before you open Moonlight.";
        break;
    case RestartPlan::Message::NotInstalled:
        text = L"The update was not installed. You still have the previous version.\n\nInstaller error: " +
            std::to_wstring(RestartPlan::errorCode(exitCode));
        break;
    case RestartPlan::Message::StillRuns:
        text = L"The installer has finished, but the Moonlight that was open before doesn't close.\n\n"
               L"Close it, or restart your PC, and open Moonlight again.\n\nInstaller result: " +
            std::to_wstring(RestartPlan::errorCode(exitCode));
        break;
    case RestartPlan::Message::Broken:
        text = L"Moonlight could not be started after the update. Please install it again.\n\nInstaller result: " +
            std::to_wstring(RestartPlan::errorCode(exitCode));
        break;
    }

    // Nobody may be there to close it
    static DWORD timeoutMs;
    timeoutMs = message == RestartPlan::Message::NotInstalled ? k_ShortMessageTimeoutMs : k_MessageTimeoutMs;
    const HANDLE timeout = CreateThread(nullptr, 0, [](void*) -> DWORD {
        Sleep(timeoutMs);
        ExitProcess(0);
    }, nullptr, 0, nullptr);
    if (timeout) {
        CloseHandle(timeout);
        MessageBoxW(nullptr, text.c_str(), L"Moonlight Desktop LTS", MB_OK | MB_ICONWARNING | MB_SETFOREGROUND | MB_TOPMOST);
    }
}

}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int)
{
    if (__argc != 3) {
        return 1;
    }
    const HANDLE installer = inheritedProcess(__wargv[1]);
    const HANDLE oldMoonlight = inheritedProcess(__wargv[2]);
    if (!installer || !oldMoonlight) {
        return 1;
    }

    // An installer that takes longer is stuck, and the user has moved on
    DWORD exitCode = 0;
    if (WaitForSingleObject(installer, k_InstallerTimeoutMs) != WAIT_OBJECT_0 || !GetExitCodeProcess(installer, &exitCode)) {
        return 2;
    }

    // It may take a while to quit
    RestartPlan::Situation situation;
    situation.oldRuns = WaitForSingleObject(oldMoonlight, k_OldMoonlightTimeoutMs) != WAIT_OBJECT_0;

    const RestartPlan::Result result = RestartPlan::resultOf(exitCode);
    if (result != RestartPlan::Result::Installed) {
        // Signing out also ends the installer. Give Windows time to end us too.
        Sleep(2000);
    }

    const std::wstring folder = recordedInstallFolder();
    const std::wstring exe = folder + L"Moonlight.exe";
    BY_HANDLE_FILE_INFORMATION exeInfo = {};
    situation.sessionEnds = GetSystemMetrics(SM_SHUTTINGDOWN) != 0;
    situation.installed = !folder.empty() && identify(exe, &exeInfo);
    situation.running = situation.installed && isRunning(exeInfo);

    const RestartPlan::Plan plan = RestartPlan::plan(result, situation);
    if (plan.start && !startMoonlight(exe, folder)) {
        show(RestartPlan::Message::Broken, exitCode);
        return 3;
    }
    show(plan.message, exitCode);
    return 0;
}
