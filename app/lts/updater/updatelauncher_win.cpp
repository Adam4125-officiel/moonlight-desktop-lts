#include "updatelauncher.h"
#include "updatefolder.h"
#include "updatepubkeys.h"
#include "updatesignature.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>

#include <fcntl.h>
#include <io.h>

#include <memory>
#include <vector>

namespace {

struct HandleCloser
{
    void operator()(HANDLE handle) const
    {
        if (handle != INVALID_HANDLE_VALUE) {
            CloseHandle(handle);
        }
    }
};
using UniqueHandle = std::unique_ptr<void, HandleCloser>;

const wchar_t* toWide(const QString& text)
{
    return reinterpret_cast<const wchar_t*>(text.utf16());
}

QString lastError(const char* what)
{
    const DWORD code = GetLastError();
    return QStringLiteral("%1: %2").arg(QLatin1String(what), qt_error_string(static_cast<int>(code)));
}

QString canonicalPath(const QString& path)
{
    const QString canonical = QFileInfo(path).canonicalFilePath();
    return canonical.isEmpty() ? QDir::fromNativeSeparators(path) : canonical;
}

// A copy of a process handle that a new process can inherit, and that can only be used to wait and to get the exit code
UniqueHandle inheritableProcess(HANDLE process)
{
    HANDLE copy = nullptr;
    DuplicateHandle(GetCurrentProcess(), process, GetCurrentProcess(), &copy,
                    SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, TRUE, 0);
    return UniqueHandle(copy);
}

QString restarterPath()
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(k_RestarterName);
}

// The path of the open file, with all links resolved. Empty if it isn't on a drive of this PC.
QString finalPath(HANDLE file)
{
    std::vector<wchar_t> buffer(32768);
    const DWORD length = GetFinalPathNameByHandleW(file, buffer.data(), static_cast<DWORD>(buffer.size()),
                                                   FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (length == 0 || length >= buffer.size()) {
        return QString();
    }

    // "\\?\C:\..." is a drive, "\\?\UNC\..." is a network share
    const QString path = QString::fromWCharArray(buffer.data(), static_cast<int>(length));
    if (!path.startsWith(QStringLiteral("\\\\?\\")) || path.mid(5, 2) != QStringLiteral(":\\")) {
        return QString();
    }
    return path.mid(4);
}

}

UpdateLauncher::~UpdateLauncher()
{
    if (m_Process) {
        CloseHandle(m_Process);
    }
    if (m_Restarter) {
        CloseHandle(m_Restarter);
    }
}

QString UpdateLauncher::recordedInstallFolder()
{
    std::vector<wchar_t> buffer(32768);
    DWORD size = static_cast<DWORD>(buffer.size() * sizeof(wchar_t));

    // Other value types and the 32-bit view are never ours. Without RRF_NOEXPAND, REG_EXPAND_SZ would count as REG_SZ.
    // The result always ends with a NUL.
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"Software\\Moonlight Desktop LTS", L"InstallFolder",
                     RRF_RT_REG_SZ | RRF_NOEXPAND | RRF_SUBKEY_WOW6464KEY, nullptr, buffer.data(), &size) != ERROR_SUCCESS) {
        return QString();
    }
    return QString::fromWCharArray(buffer.data());
}

bool UpdateLauncher::otherInstanceRuns()
{
    return isExeRunning(QCoreApplication::applicationFilePath(), GetCurrentProcessId());
}

bool UpdateLauncher::isExeRunning(const QString& exePath, unsigned long ignoredProcessId)
{
    const UniqueHandle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    if (snapshot.get() == INVALID_HANDLE_VALUE) {
        return true;
    }

    const QString ourPath = canonicalPath(exePath);
    const QString ourName = QFileInfo(exePath).fileName();
    std::vector<wchar_t> buffer(32768);

    PROCESSENTRY32W entry = {};
    entry.dwSize = sizeof(entry);
    for (BOOL more = Process32FirstW(snapshot.get(), &entry); more; more = Process32NextW(snapshot.get(), &entry)) {
        if (entry.th32ProcessID == ignoredProcessId ||
            QString::fromWCharArray(entry.szExeFile).compare(ourName, Qt::CaseInsensitive) != 0) {
            continue;
        }

        const UniqueHandle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID));
        if (!process && GetLastError() == ERROR_INVALID_PARAMETER) {
            // It has ended in the meantime
            continue;
        }

        // Official Moonlight's exe has the same name, so the path decides. A process of another user can't be asked.
        // It could be ours and streaming, so it counts as ours: a needless refusal is better than a cut stream.
        DWORD length = static_cast<DWORD>(buffer.size());
        if (!process || !QueryFullProcessImageNameW(process.get(), 0, buffer.data(), &length) ||
            canonicalPath(QString::fromWCharArray(buffer.data(), static_cast<int>(length)))
                .compare(ourPath, Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

bool UpdateLauncher::canRestart()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        return false;
    }
    const UniqueHandle tokenCloser(token);

    // "Full" is the elevated half of an account that also has a limited one. Without two halves, as with UAC turned
    // off, all programs of the user have the same rights anyway.
    TOKEN_ELEVATION_TYPE type = TokenElevationTypeFull;
    DWORD size = 0;
    return GetTokenInformation(token, TokenElevationType, &type, sizeof(type), &size) &&
        type != TokenElevationTypeFull && QFileInfo(restarterPath()).isFile();
}

UpdateLauncher::CheckResult UpdateLauncher::check(const QString& path, const UpdateVersion& version,
                                                  const QByteArray& signatureFile, QString* error)
{
    return checkWithKeys(path, version, signatureFile, UPDATE_PUBKEY_PRIMARY, UPDATE_PUBKEY_RECOVERY, error);
}

UpdateLauncher::CheckResult UpdateLauncher::checkWithKeys(const QString& path, const UpdateVersion& version,
                                                          const QByteArray& signatureFile,
                                                          const QByteArray& primaryKeyHex,
                                                          const QByteArray& recoveryKeyHex, QString* error)
{
    m_Valid = false;
    if (!lock(path, error)) {
        return CheckResult::Unreadable;
    }
    m_Valid = verifyUpdate(m_File, version, signatureFile, primaryKeyHex, recoveryKeyHex, error);
    return m_Valid ? CheckResult::Valid : CheckResult::Invalid;
}

bool UpdateLauncher::lock(const QString& path, QString* error)
{
    m_File.close();
    m_LockedPath.clear();

    // Without FILE_SHARE_WRITE and FILE_SHARE_DELETE this fails while anyone else could still change the file. A virus
    // scanner may have it open for a moment.
    const QString nativePath = QDir::toNativeSeparators(path);
    UniqueHandle file;
    for (int attempt = 0; attempt < 10; attempt++) {
        file.reset(CreateFileW(toWide(nativePath), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                               FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
        if (file.get() != INVALID_HANDLE_VALUE || GetLastError() != ERROR_SHARING_VIOLATION) {
            break;
        }
        Sleep(100);
    }
    if (file.get() == INVALID_HANDLE_VALUE) {
        *error = lastError("could not lock the installer");
        return false;
    }

    // Asks the open file, not the path
    FILE_ATTRIBUTE_TAG_INFO info = {};
    if (!GetFileInformationByHandleEx(file.get(), FileAttributeTagInfo, &info, sizeof(info)) ||
        (info.FileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY))) {
        *error = QStringLiteral("the installer is not a regular file");
        return false;
    }

    m_LockedPath = finalPath(file.get());
    if (m_LockedPath.isEmpty()) {
        *error = QStringLiteral("the installer is not on a local drive");
        return false;
    }

    // Each step takes over the handle: the C runtime, then QFile
    const int descriptor = _open_osfhandle(reinterpret_cast<intptr_t>(file.get()), _O_RDONLY | _O_BINARY);
    if (descriptor == -1) {
        *error = QStringLiteral("could not wrap the file handle");
        return false;
    }
    file.release();
    if (!m_File.open(descriptor, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
        _close(descriptor);
        *error = QStringLiteral("could not read the installer: ") + m_File.errorString();
        return false;
    }
    return true;
}

UpdateLauncher::StartResult UpdateLauncher::start(QString* error)
{
    if (!m_Valid || !m_File.isOpen() || m_Process) {
        *error = QStringLiteral("the installer was not checked, or it was started already");
        return StartResult::Failed;
    }

    // Windows looks for DLLs next to an exe first. The installer protects itself against that early on, but there must
    // be nothing to find in the first place.
    const QDir folder = QFileInfo(m_LockedPath).absoluteDir();
    if (folder.entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot).size() != 1) {
        *error = QStringLiteral("there are other files next to the installer");
        return StartResult::Failed;
    }

    // Not our own current directory, and not the download folder
    wchar_t systemFolder[MAX_PATH];
    const UINT systemFolderLength = GetSystemDirectoryW(systemFolder, MAX_PATH);
    if (systemFolderLength == 0 || systemFolderLength >= MAX_PATH) {
        *error = lastError("no system folder");
        return StartResult::Failed;
    }

    SHELLEXECUTEINFOW info = {};
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    info.hwnd = GetActiveWindow();
    info.lpVerb = L"runas";
    info.lpFile = toWide(m_LockedPath);
    info.lpParameters = L"/passive /norestart";
    info.lpDirectory = systemFolder;
    info.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&info)) {
        const bool declined = GetLastError() == ERROR_CANCELLED;
        *error = lastError("could not start the installer");
        return declined ? StartResult::Declined : StartResult::Failed;
    }

    m_Process = info.hProcess;
    return StartResult::Started;
}

bool UpdateLauncher::isRunning() const
{
    // Windows doesn't promise a handle. Without one, nothing says that it has ended.
    return !m_Process || WaitForSingleObject(m_Process, 0) == WAIT_TIMEOUT;
}

bool UpdateLauncher::startRestarter(QString* error)
{
    return startRestarterFrom(restarterPath(), error);
}

bool UpdateLauncher::startRestarterFrom(const QString& restarter, QString* error)
{
    if (!m_Process || m_Restarter) {
        *error = QStringLiteral("no installer to wait for, or the restarter runs already");
        return false;
    }
    const UniqueHandle installer = inheritableProcess(m_Process);
    const UniqueHandle self = inheritableProcess(GetCurrentProcess());
    if (!installer || !self) {
        *error = lastError("could not share the process handles");
        return false;
    }

    // Exactly these two handles are inherited, whatever else in this process is inheritable
    HANDLE handles[] = { installer.get(), self.get() };
    SIZE_T listSize = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &listSize);
    std::vector<char> listBuffer(listSize);
    const auto list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(listBuffer.data());
    if (!InitializeProcThreadAttributeList(list, 1, 0, &listSize)) {
        *error = lastError("no attribute list");
        return false;
    }
    const std::unique_ptr<_PROC_THREAD_ATTRIBUTE_LIST, decltype(&DeleteProcThreadAttributeList)>
        listCloser(list, DeleteProcThreadAttributeList);
    if (!UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles, sizeof(handles), nullptr, nullptr)) {
        *error = lastError("could not list the handles");
        return false;
    }

    wchar_t systemFolder[MAX_PATH];
    const UINT systemFolderLength = GetSystemDirectoryW(systemFolder, MAX_PATH);
    if (systemFolderLength == 0 || systemFolderLength >= MAX_PATH) {
        *error = lastError("no system folder");
        return false;
    }

    // The installer replaces the original, which must not be in use then. Not next to the installer, see start().
    const QString folder = createUpdateFolder();
    const QString copy = QDir::toNativeSeparators(QDir(folder).filePath(k_RestarterName));
    if (folder.isEmpty() || !CopyFileW(toWide(QDir::toNativeSeparators(restarter)), toWide(copy), TRUE)) {
        *error = lastError("could not copy the restarter");
        removeUpdateFolder(folder);
        return false;
    }

    QString commandLine = u'"' + copy + QStringLiteral("\" ") + QString::number(reinterpret_cast<quintptr>(installer.get())) +
        u' ' + QString::number(reinterpret_cast<quintptr>(self.get()));
    STARTUPINFOEXW startup = {};
    startup.StartupInfo.cb = sizeof(startup);
    startup.lpAttributeList = list;
    PROCESS_INFORMATION process = {};
    if (!CreateProcessW(toWide(copy), reinterpret_cast<wchar_t*>(commandLine.data()), nullptr, nullptr, TRUE,
                        EXTENDED_STARTUPINFO_PRESENT, nullptr, systemFolder, &startup.StartupInfo, &process)) {
        *error = lastError("could not start the restarter");
        removeUpdateFolder(folder);
        return false;
    }
    CloseHandle(process.hThread);
    m_Restarter = process.hProcess;
    m_RestarterFolder = folder;
    return true;
}

void UpdateLauncher::stopRestarter()
{
    if (!m_Restarter) {
        return;
    }

    // Its file can only be deleted when it is gone. If something is in the way, it is deleted later.
    TerminateProcess(m_Restarter, 1);
    WaitForSingleObject(m_Restarter, 5000);
    CloseHandle(m_Restarter);
    m_Restarter = nullptr;
    removeUpdateFolder(m_RestarterFolder);
    m_RestarterFolder.clear();
}
