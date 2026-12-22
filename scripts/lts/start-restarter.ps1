# Does what the app does right after it has started an installer, see UpdateLauncher::startRestarter(): starts a copy of
# MoonlightRestart.exe that waits for the installer and for the old Moonlight. Dot-source it for the function
# Start-Restarter, or run it with -Setup: then it plays the whole app, starting -Setup with administrator rights and
# quitting. test-restart.ps1 runs it as another user, who has no access to the variables of that script.
param(
    [string]$Restarter,
    [string]$Setup,
    [string]$SetupArguments,
    [string]$Report
)

$ErrorActionPreference = 'Stop'

if (-not ('LtsHandles' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.ComponentModel;
using System.Runtime.InteropServices;

public static class LtsHandles
{
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool SetHandleInformation(IntPtr handle, uint mask, uint flags);
    [DllImport("advapi32.dll", SetLastError = true)]
    static extern bool OpenProcessToken(IntPtr process, uint access, out IntPtr token);
    [DllImport("advapi32.dll", SetLastError = true)]
    static extern bool GetTokenInformation(IntPtr token, int type, out int value, int size, out int returned);
    [DllImport("kernel32.dll")]
    static extern bool CloseHandle(IntPtr handle);

    public static void SetInheritable(IntPtr handle, bool inheritable)
    {
        if (!SetHandleInformation(handle, 1, inheritable ? 1u : 0u))
            throw new Win32Exception();
    }

    // Whether the process has administrator rights
    public static bool IsElevated(IntPtr process)
    {
        IntPtr token;
        int value, returned;
        if (!OpenProcessToken(process, 8, out token))
            throw new Win32Exception();
        bool known = GetTokenInformation(token, 20, out value, 4, out returned);
        CloseHandle(token);
        if (!known)
            throw new Win32Exception();
        return value != 0;
    }
}
'@
}

function Start-Restarter([string]$path, $setupProcess, $oldApp) {
    $folder = Join-Path $env:TEMP ('MoonlightDesktopLTS-Update-{0:x16}' -f (Get-Random -Maximum ([long]::MaxValue)))
    New-Item -ItemType Directory -Path $folder | Out-Null
    $copy = Join-Path $folder 'MoonlightRestart.exe'
    Copy-Item -LiteralPath $path -Destination $copy

    $handles = @($setupProcess.Handle, $oldApp.Handle)
    $info = [System.Diagnostics.ProcessStartInfo]::new($copy, ($handles -join ' '))
    # Else no handles are inherited
    $info.UseShellExecute = $false
    $info.WorkingDirectory = [Environment]::SystemDirectory
    foreach ($handle in $handles) { [LtsHandles]::SetInheritable($handle, $true) }
    try {
        return [System.Diagnostics.Process]::Start($info)
    }
    finally {
        foreach ($handle in $handles) { [LtsHandles]::SetInheritable($handle, $false) }
    }
}

if ($Setup) {
    try {
        $self = [System.Diagnostics.Process]::GetCurrentProcess()
        $elevated = [LtsHandles]::IsElevated($self.Handle)
        $setupProcess = Start-Process -FilePath $Setup -ArgumentList $SetupArguments -Verb RunAs -PassThru
        $restarterProcess = Start-Restarter $Restarter $setupProcess $self
        $lines = "elevated=$elevated", "restarter=$($restarterProcess.Id)", "folder=$(Split-Path $restarterProcess.StartInfo.FileName)"
    }
    catch {
        $lines = "error=$_"
    }
    Set-Content -LiteralPath $Report -Value $lines
}
