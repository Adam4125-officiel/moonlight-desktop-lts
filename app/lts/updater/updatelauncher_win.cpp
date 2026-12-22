#include "updatelauncher.h"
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
