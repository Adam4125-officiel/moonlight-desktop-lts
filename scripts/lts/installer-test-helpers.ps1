# Shared by test-coexistence.ps1 and test-upgrade.ps1, which dot-source it. These tests install and remove software,
# so they only run on a throwaway CI runner. The caller sets $LogDir.

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

if ($env:GITHUB_ACTIONS -ne 'true') {
    throw 'This script installs and uninstalls software: it only runs on a GitHub Actions runner.'
}

$OfficialUrl = 'https://github.com/moonlight-stream/moonlight-qt/releases/download/v6.2.0/MoonlightSetup-6.2.0.exe'
$OfficialSha256 = 'ee2a1b56ec83010f4f8a275bb71892a7dc7a3bc874dfaebe706b74d5d10831bd'
$SetupTimeoutMs = 10 * 60 * 1000

function Get-Product([string]$name, [string]$folder, [string]$organization, [string]$shortcut, [string]$installDir) {
    if (-not $installDir) {
        $installDir = Join-Path $env:ProgramFiles $folder
    }
    $startMenuDir = Join-Path $env:ProgramData "Microsoft\Windows\Start Menu\Programs\$folder"
    return @{
        Name         = $name
        InstallDir   = $installDir
        Exe          = Join-Path $installDir 'Moonlight.exe'
        StartMenuDir = $startMenuDir
        Shortcuts    = @(
            (Join-Path $startMenuDir "$shortcut.lnk"),
            (Join-Path $env:PUBLIC "Desktop\$shortcut.lnk")
        )
        RegistryKey  = "HKCU:\Software\$organization"
        AppData      = Join-Path $env:LOCALAPPDATA $organization
    }
}

function Get-OfficialProduct {
    Get-Product 'Moonlight Game Streaming Client' 'Moonlight Game Streaming' 'Moonlight Game Streaming Project' 'Moonlight'
}

function Get-OurProduct([string]$installDir) {
    Get-Product 'Moonlight Desktop LTS' 'Moonlight Desktop LTS' 'Moonlight Desktop LTS' 'Moonlight Desktop LTS' $installDir
}

function Assert([bool]$condition, [string]$message) {
    if (-not $condition) {
        throw "FAILED: $message"
    }
    Write-Host "ok: $message"
}

# Runs an installer with the given arguments, plus /norestart and a log. Returns its exit code. $onStarted gets its
# process while it runs.
function Start-Setup([string]$path, [string[]]$arguments, [string]$logName, [scriptblock]$onStarted) {
    $arguments += '/norestart', '/log', "`"$(Join-Path $LogDir "$logName.log")`""
    Write-Host "Running $logName"
    $process = Start-Process -FilePath $path -ArgumentList $arguments -PassThru
    # ExitCode stays empty unless the handle is opened while the process is running
    $null = $process.Handle
    if ($onStarted) {
        & $onStarted $process | Out-Null
    }
    if (-not $process.WaitForExit($SetupTimeoutMs)) {
        $process.Kill()
        throw "FAILED: $logName timed out"
    }
    Assert ($null -ne $process.ExitCode) "$logName has an exit code"
    return $process.ExitCode
}

function Invoke-Setup([string]$path, [string[]]$arguments, [string]$logName) {
    $code = Start-Setup $path $arguments $logName
    Assert ($code -eq 0 -or $code -eq 3010) "$logName exited with $code"
}

# The bundle's entry is in the 32-bit view and the hidden entry of its MSI in the 64-bit one
function Get-UninstallEntries([string]$name) {
    $roots = 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall',
             'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall',
             'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall'
    foreach ($root in $roots) {
        if (Test-Path -LiteralPath $root) {
            Get-ChildItem -LiteralPath $root | Where-Object { $_.GetValue('DisplayName') -ceq $name }
        }
    }
}

# Hidden entries (the chained MSI) have SystemComponent=1
function Get-VisibleUninstallEntry([string]$name) {
    $visible = @(Get-UninstallEntries $name | Where-Object { $_.GetValue('SystemComponent') -ne 1 })
    Assert ($visible.Count -eq 1) "exactly one visible uninstall entry '$name'"
    return $visible[0]
}

# Our HKLM key: whether it exists in the given registry view, and the InstallFolder value in it
function Get-InstallRecord([Microsoft.Win32.RegistryView]$view) {
    $hive = [Microsoft.Win32.RegistryKey]::OpenBaseKey([Microsoft.Win32.RegistryHive]::LocalMachine, $view)
    try {
        $key = $hive.OpenSubKey('Software\Moonlight Desktop LTS')
        if ($null -eq $key) {
            return $null
        }
        try {
            $value = $key.GetValue('InstallFolder', $null, [Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames)
            $kind = if ($null -ne $value) { "$($key.GetValueKind('InstallFolder'))" } else { $null }
            return @{ Value = $value; Kind = $kind }
        }
        finally {
            $key.Dispose()
        }
    }
    finally {
        $hive.Dispose()
    }
}

function Assert-InstallRecord([string]$installDir) {
    $record = Get-InstallRecord Registry64
    Assert ($null -ne $record) 'HKLM\Software\Moonlight Desktop LTS exists in the 64-bit view'
    Assert ($record.Kind -ceq 'String' -and $record.Value -eq "$installDir\") `
        "InstallFolder is REG_SZ '$installDir\' (found $($record.Kind) '$($record.Value)')"
    Assert ($null -eq (Get-InstallRecord Registry32)) 'HKLM\Software\Moonlight Desktop LTS is not in the 32-bit view'
}

function Get-FirewallRules([string]$name) {
    foreach ($rule in @(Get-NetFirewallRule | Where-Object { $_.DisplayName -ceq $name })) {
        [pscustomobject]@{
            Id        = $rule.InstanceID
            Enabled   = "$($rule.Enabled)"
            Direction = "$($rule.Direction)"
            Action    = "$($rule.Action)"
            Profile   = "$($rule.Profile)"
            Protocol  = "$(($rule | Get-NetFirewallPortFilter).Protocol)"
            Program   = [Environment]::ExpandEnvironmentVariables("$(($rule | Get-NetFirewallApplicationFilter).Program)")
        }
    }
}

function Get-ShortcutTarget([string]$path) {
    return (New-Object -ComObject WScript.Shell).CreateShortcut($path).TargetPath
}

function Get-RegistrySnapshot([string]$path) {
    if (-not (Test-Path -LiteralPath $path)) {
        return "missing key $path"
    }
    $keys = @(Get-Item -LiteralPath $path) + @(Get-ChildItem -LiteralPath $path -Recurse)
    foreach ($key in ($keys | Sort-Object Name)) {
        "[$($key.Name)]"
        foreach ($name in ($key.GetValueNames() | Sort-Object)) {
            "  $name ($($key.GetValueKind($name))) = $($key.GetValue($name, $null, 'DoNotExpandEnvironmentNames') -join ',')"
        }
    }
}

function Get-FolderSnapshot([string]$path) {
    if (-not (Test-Path -LiteralPath $path)) {
        return "missing folder $path"
    }
    foreach ($item in (Get-ChildItem -LiteralPath $path -Recurse -Force | Sort-Object FullName)) {
        if ($item.PSIsContainer) {
            "$($item.FullName)\"
        }
        else {
            "$($item.FullName) $((Get-FileHash -LiteralPath $item.FullName).Hash)"
        }
    }
}

# Everything that belongs to a product, as text that can be compared
function Get-ProductSnapshot($product) {
    '--- install folder'
    Get-FolderSnapshot $product.InstallDir
    '--- start menu folder'
    Get-FolderSnapshot $product.StartMenuDir
    '--- shortcuts'
    foreach ($shortcut in $product.Shortcuts) {
        if (Test-Path -LiteralPath $shortcut) {
            "$shortcut $((Get-FileHash -LiteralPath $shortcut).Hash) -> $(Get-ShortcutTarget $shortcut)"
        }
        else {
            "missing $shortcut"
        }
    }
    '--- firewall rules'
    Get-FirewallRules $product.Name | Sort-Object Id | ForEach-Object { "$_" }
    '--- uninstall entries'
    foreach ($entry in @(Get-UninstallEntries $product.Name)) {
        Get-RegistrySnapshot "Registry::$($entry.Name)"
    }
    '--- settings'
    Get-RegistrySnapshot $product.RegistryKey
    '--- app data'
    Get-FolderSnapshot $product.AppData
}

# Compares two snapshots and saves the second one to the log folder
function Assert-SameSnapshot([string[]]$before, [string[]]$now, [string]$fileName, [string]$message) {
    Set-Content -LiteralPath (Join-Path $LogDir "$fileName.txt") -Value $now
    if (($now -join "`n") -cne ($before -join "`n")) {
        Compare-Object -ReferenceObject $before -DifferenceObject $now -CaseSensitive | Format-List | Out-String -Width 300 | Write-Host
        throw "FAILED: $message"
    }
    Write-Host "ok: $message"
}

function Assert-Installed($product) {
    Assert (Test-Path -LiteralPath $product.Exe -PathType Leaf) "$($product.Exe) exists"
    foreach ($shortcut in $product.Shortcuts) {
        Assert (Test-Path -LiteralPath $shortcut -PathType Leaf) "shortcut $shortcut exists"
        Assert ((Get-ShortcutTarget $shortcut) -eq $product.Exe) "shortcut $shortcut points to $($product.Exe)"
    }
    $rules = @(Get-FirewallRules $product.Name)
    Assert ($rules.Count -ge 1) "firewall rule '$($product.Name)' exists"
    foreach ($rule in $rules) {
        Assert ($rule.Program -eq $product.Exe -and $rule.Enabled -eq 'True' -and $rule.Action -eq 'Allow') `
            "firewall rule '$($product.Name)' allows $($product.Exe): $rule"
    }
    Assert (@(Get-UninstallEntries $product.Name).Count -ge 1) "uninstall entry '$($product.Name)' exists"
    Assert (Test-Path -LiteralPath $product.RegistryKey) "$($product.RegistryKey) exists"
}

# Installed version of ours: exe version resource and the visible uninstall entry
function Assert-OurVersion($product, [string]$version) {
    $info = [System.Diagnostics.FileVersionInfo]::GetVersionInfo($product.Exe)
    $fileVersion = "$($info.FileMajorPart).$($info.FileMinorPart).$($info.FileBuildPart).$($info.FilePrivatePart)"
    Assert ($fileVersion -eq "$version.0") "Moonlight.exe file version $fileVersion matches $version"
    Assert ($info.ProductName -ceq $product.Name -and $info.CompanyName -ceq $product.Name) `
        "Moonlight.exe product '$($info.ProductName)' and company '$($info.CompanyName)' are ours"

    $displayVersion = (Get-VisibleUninstallEntry $product.Name).GetValue('DisplayVersion')
    Assert ($displayVersion -eq "$version.0") "uninstall entry version $displayVersion matches $version"
}

# Uninstalls ours like Windows Settings does, and checks that nothing of it is left
function Uninstall-Ours($product) {
    $command = (Get-VisibleUninstallEntry $product.Name).GetValue('QuietUninstallString')
    Assert ($command -match '\A"([^"]+)"') "uninstall command found: $command"
    Invoke-Setup $Matches[1] @('/uninstall', '/quiet') 'lts-uninstall'

    Assert (-not (Test-Path -LiteralPath $product.InstallDir)) "$($product.InstallDir) is gone"
    Assert (-not (Test-Path -LiteralPath $product.RegistryKey)) "$($product.RegistryKey) is gone"
    Assert (-not (Test-Path -LiteralPath $product.AppData)) "$($product.AppData) is gone"
    Assert (-not (Test-Path -LiteralPath $product.StartMenuDir)) "$($product.StartMenuDir) is gone"
    foreach ($shortcut in $product.Shortcuts) {
        Assert (-not (Test-Path -LiteralPath $shortcut)) "shortcut $shortcut is gone"
    }
    Assert (@(Get-FirewallRules $product.Name).Count -eq 0) "firewall rule '$($product.Name)' is gone"
    Assert (@(Get-UninstallEntries $product.Name).Count -eq 0) "uninstall entries '$($product.Name)' are gone"
    Assert ($null -eq (Get-InstallRecord Registry64) -and $null -eq (Get-InstallRecord Registry32)) `
        'HKLM\Software\Moonlight Desktop LTS is gone'
}

# Installs official Moonlight, plants data in its settings and AppData, and returns a snapshot of all of it
function Install-Official($official) {
    Assert (-not (Test-Path -LiteralPath $official.InstallDir)) "$($official.InstallDir) does not exist on a clean runner"
    $download = Join-Path $LogDir 'download'
    New-Item -ItemType Directory -Force -Path $download | Out-Null
    $setup = Join-Path $download 'MoonlightSetup-6.2.0.exe'
    curl.exe --silent --show-error --fail --location --retry 3 --max-time 600 --output $setup $OfficialUrl
    Assert ($LASTEXITCODE -eq 0) 'official installer downloaded'
    Assert ((Get-FileHash -LiteralPath $setup -Algorithm SHA256).Hash -eq $OfficialSha256) 'official installer checksum matches'
    Invoke-Setup $setup @('/install', '/quiet') 'official-install'
    Remove-Item -LiteralPath $download -Recurse -Force

    $settingsKey = Join-Path $official.RegistryKey 'Moonlight'
    New-Item -Path $settingsKey -Force | Out-Null
    New-ItemProperty -LiteralPath $official.RegistryKey -Name 'LtsSentinel' -Value 'official root' -PropertyType String | Out-Null
    New-ItemProperty -LiteralPath $settingsKey -Name 'LtsSentinel' -Value 'official settings' -PropertyType String | Out-Null
    New-Item -ItemType Directory -Force -Path (Join-Path $official.AppData 'Moonlight\cache') | Out-Null
    Set-Content -LiteralPath (Join-Path $official.AppData 'Moonlight\cache\lts-sentinel.txt') -Value 'official app data'

    Assert-Installed $official
    $snapshot = @(Get-ProductSnapshot $official)
    Set-Content -LiteralPath (Join-Path $LogDir 'official-baseline.txt') -Value $snapshot
    return $snapshot
}

# Files that Windows replaces or deletes at the next restart
function Get-PendingRenames {
    $key = Get-Item -LiteralPath 'HKLM:\SYSTEM\CurrentControlSet\Control\Session Manager'
    return @($key.GetValue('PendingFileRenameOperations', @()) | Where-Object { $_ })
}

# Starts the installed app and waits until its window is open and the first update check is done. Returns the process.
function Start-OurApp($product, [string]$logName) {
    $log = Join-Path $LogDir "$logName.txt"
    Write-Host "Starting $($product.Exe)"
    # The app writes its log to stderr if that is redirected
    $process = Start-Process -FilePath $product.Exe -PassThru -RedirectStandardError $log
    # See Start-Setup
    $null = $process.Handle

    # The check starts when main.qml is complete. GitHub limits requests per address, and runners share theirs, so its
    # refusal is fine. A failure without an HTTP status is not: a file for HTTPS could be missing from the package.
    $checkDone = 'Update check: |Update available: |Update check failed: '
    $deadline = (Get-Date).AddSeconds(120)
    do {
        Start-Sleep -Milliseconds 500
        $process.Refresh()
        $text = "$(Get-Content -LiteralPath $log -Raw)"
        $ready = $text -cmatch $checkDone -and $process.MainWindowHandle -ne 0
    } while (-not $ready -and -not $process.HasExited -and (Get-Date) -lt $deadline)

    Write-Host "::group::$logName"
    Write-Host $text
    Write-Host '::endgroup::'
    Assert (-not $process.HasExited) "$logName is running"
    Assert ($text -cmatch $checkDone) "$logName checked for updates"
    Assert ($text -cnotmatch 'Update check failed: (?!HTTP status )') "$logName reached GitHub"
    Assert ($process.MainWindowTitle -ceq $product.Name) "$logName has the window '$($process.MainWindowTitle)'"
    return $process
}

# Closes the app that Start-OurApp started, and checks the log of the whole run
function Stop-OurApp($process, [string]$logName) {
    # Some things are loaded after the window
    Start-Sleep -Seconds 3
    Assert ($process.CloseMainWindow()) "$logName was asked to close"
    Assert ($process.WaitForExit(60 * 1000)) "$logName closed"
    Assert ($process.ExitCode -eq 0) "$logName ended with $($process.ExitCode)"
    Assert-AppLog $logName
}

function Assert-AppLog([string]$logName) {
    # Everything that Qt says about our QML files, except for a harmless warning about two shortcuts of upstream
    $errors = @(Get-Content -LiteralPath (Join-Path $LogDir "$logName.txt") | Where-Object {
        $_ -cmatch ' - Qt (Warning|Critical|Fatal): .*(qrc:/|QML|QQml)' -and
        $_ -cnotmatch 'QML Shortcut: Shortcut: Only binding to one of multiple key bindings'
    })
    Assert ($errors.Count -eq 0) "$logName has no QML errors $($errors -join "`n")"
    $dumps = @(Get-ChildItem -Path $env:TEMP -Filter 'MoonlightLTS-*.dmp')
    Assert ($dumps.Count -eq 0) "no crash dumps $($dumps -join ', ')"
}
