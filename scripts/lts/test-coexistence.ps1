# Installs official Moonlight, then ours beside it, then uninstalls ours, and checks that official Moonlight's
# install and data never change. It installs and removes software, so it only runs on a throwaway CI runner.
param(
    [Parameter(Mandatory = $true)][string]$Installer,
    [Parameter(Mandatory = $true)][string]$ExpectedVersion,
    [Parameter(Mandatory = $true)][string]$LogDir
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

if ($env:GITHUB_ACTIONS -ne 'true') {
    throw 'This script installs and uninstalls software: it only runs on a GitHub Actions runner.'
}

$OfficialUrl = 'https://github.com/moonlight-stream/moonlight-qt/releases/download/v6.2.0/MoonlightSetup-6.2.0.exe'
$OfficialSha256 = 'ee2a1b56ec83010f4f8a275bb71892a7dc7a3bc874dfaebe706b74d5d10831bd'
$SetupTimeoutMs = 10 * 60 * 1000

function Get-Product([string]$name, [string]$folder, [string]$organization, [string]$shortcut) {
    $installDir = Join-Path $env:ProgramFiles $folder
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

$official = Get-Product 'Moonlight Game Streaming Client' 'Moonlight Game Streaming' 'Moonlight Game Streaming Project' 'Moonlight'
$ours = Get-Product 'Moonlight Desktop LTS' 'Moonlight Desktop LTS' 'Moonlight Desktop LTS' 'Moonlight Desktop LTS'

function Assert([bool]$condition, [string]$message) {
    if (-not $condition) {
        throw "FAILED: $message"
    }
    Write-Host "ok: $message"
}

function Invoke-Setup([string]$path, [string[]]$arguments, [string]$logName) {
    $arguments += '/quiet', '/norestart', '/log', "`"$(Join-Path $LogDir "$logName.log")`""
    Write-Host "Running $logName"
    $process = Start-Process -FilePath $path -ArgumentList $arguments -PassThru
    # ExitCode stays empty unless the handle is opened while the process is running
    $null = $process.Handle
    if (-not $process.WaitForExit($SetupTimeoutMs)) {
        $process.Kill()
        throw "FAILED: $logName timed out"
    }
    Assert ($process.ExitCode -eq 0 -or $process.ExitCode -eq 3010) "$logName exited with $($process.ExitCode)"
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

# Everything that belongs to official Moonlight, as text that can be compared
function Get-OfficialSnapshot {
    '--- install folder'
    Get-FolderSnapshot $official.InstallDir
    '--- start menu folder'
    Get-FolderSnapshot $official.StartMenuDir
    '--- shortcuts'
    foreach ($shortcut in $official.Shortcuts) {
        if (Test-Path -LiteralPath $shortcut) {
            "$shortcut $((Get-FileHash -LiteralPath $shortcut).Hash) -> $(Get-ShortcutTarget $shortcut)"
        }
        else {
            "missing $shortcut"
        }
    }
    '--- firewall rules'
    Get-FirewallRules $official.Name | Sort-Object Id | ForEach-Object { "$_" }
    '--- uninstall entries'
    foreach ($entry in @(Get-UninstallEntries $official.Name)) {
        Get-RegistrySnapshot "Registry::$($entry.Name)"
    }
    '--- settings'
    Get-RegistrySnapshot $official.RegistryKey
    '--- app data'
    Get-FolderSnapshot $official.AppData
}

function Assert-OfficialUnchanged([string]$when) {
    $now = @(Get-OfficialSnapshot)
    Set-Content -LiteralPath (Join-Path $LogDir "official-$when.txt") -Value $now
    if (($now -join "`n") -cne ($baseline -join "`n")) {
        Compare-Object -ReferenceObject $baseline -DifferenceObject $now -CaseSensitive | Format-List | Out-String -Width 300 | Write-Host
        throw "FAILED: official Moonlight changed $when"
    }
    Write-Host "ok: official Moonlight unchanged $when"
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

New-Item -ItemType Directory -Force -Path $LogDir | Out-Null
$LogDir = (Resolve-Path -LiteralPath $LogDir).ProviderPath
$Installer = (Resolve-Path -LiteralPath $Installer).ProviderPath

# 1. Official Moonlight
foreach ($product in $official, $ours) {
    Assert (-not (Test-Path -LiteralPath $product.InstallDir)) "$($product.InstallDir) does not exist on a clean runner"
}
$download = Join-Path $LogDir 'download'
New-Item -ItemType Directory -Force -Path $download | Out-Null
$officialSetup = Join-Path $download 'MoonlightSetup-6.2.0.exe'
curl.exe --silent --show-error --fail --location --retry 3 --max-time 600 --output $officialSetup $OfficialUrl
Assert ($LASTEXITCODE -eq 0) 'official installer downloaded'
Assert ((Get-FileHash -LiteralPath $officialSetup -Algorithm SHA256).Hash -eq $OfficialSha256) 'official installer checksum matches'
Invoke-Setup $officialSetup @('/install') 'official-install'
Remove-Item -LiteralPath $download -Recurse -Force

# 2. Sentinels, then record the official install
$settingsKey = Join-Path $official.RegistryKey 'Moonlight'
New-Item -Path $settingsKey -Force | Out-Null
New-ItemProperty -LiteralPath $official.RegistryKey -Name 'LtsSentinel' -Value 'official root' -PropertyType String | Out-Null
New-ItemProperty -LiteralPath $settingsKey -Name 'LtsSentinel' -Value 'official settings' -PropertyType String | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $official.AppData 'Moonlight\cache') | Out-Null
Set-Content -LiteralPath (Join-Path $official.AppData 'Moonlight\cache\lts-sentinel.txt') -Value 'official app data'

Assert-Installed $official
$baseline = @(Get-OfficialSnapshot)
Set-Content -LiteralPath (Join-Path $LogDir 'official-baseline.txt') -Value $baseline

# 3. Ours, beside it
Invoke-Setup $Installer @('/install') 'lts-install'
Assert-Installed $ours

$info = [System.Diagnostics.FileVersionInfo]::GetVersionInfo($ours.Exe)
$fileVersion = "$($info.FileMajorPart).$($info.FileMinorPart).$($info.FileBuildPart).$($info.FilePrivatePart)"
Assert ($fileVersion -eq "$ExpectedVersion.0") "Moonlight.exe file version $fileVersion matches $ExpectedVersion"
Assert ($info.ProductName -ceq $ours.Name -and $info.CompanyName -ceq $ours.Name) `
    "Moonlight.exe product '$($info.ProductName)' and company '$($info.CompanyName)' are ours"

# Hidden entries (the chained MSI) have SystemComponent=1
$visible = @(Get-UninstallEntries $ours.Name | Where-Object { $_.GetValue('SystemComponent') -ne 1 })
Assert ($visible.Count -eq 1) "exactly one visible uninstall entry '$($ours.Name)'"
$displayVersion = $visible[0].GetValue('DisplayVersion')
Assert ($displayVersion -eq "$ExpectedVersion.0") "uninstall entry version $displayVersion matches $ExpectedVersion"
Assert-OfficialUnchanged 'after installing ours'

# 4. Uninstall ours. Plant data like the app writes, which only the installer's cleanup removes.
$settingsKey = Join-Path $ours.RegistryKey 'Moonlight'
New-Item -Path $settingsKey -Force | Out-Null
New-ItemProperty -LiteralPath $settingsKey -Name 'LtsSentinel' -Value 'our settings' -PropertyType String | Out-Null
$appDataFile = Join-Path $ours.AppData 'Moonlight\cache\lts-sentinel.txt'
New-Item -ItemType Directory -Force -Path (Split-Path $appDataFile) | Out-Null
Set-Content -LiteralPath $appDataFile -Value 'our app data'

$command = $visible[0].GetValue('QuietUninstallString')
Assert ($command -match '\A"([^"]+)"') "uninstall command found: $command"
Invoke-Setup $Matches[1] @('/uninstall') 'lts-uninstall'

Assert (-not (Test-Path -LiteralPath $ours.InstallDir)) "$($ours.InstallDir) is gone"
Assert (-not (Test-Path -LiteralPath $ours.RegistryKey)) "$($ours.RegistryKey) is gone"
Assert (-not (Test-Path -LiteralPath $ours.AppData)) "$($ours.AppData) is gone"
Assert (-not (Test-Path -LiteralPath $ours.StartMenuDir)) "$($ours.StartMenuDir) is gone"
foreach ($shortcut in $ours.Shortcuts) {
    Assert (-not (Test-Path -LiteralPath $shortcut)) "shortcut $shortcut is gone"
}
Assert (@(Get-FirewallRules $ours.Name).Count -eq 0) "firewall rule '$($ours.Name)' is gone"
Assert (@(Get-UninstallEntries $ours.Name).Count -eq 0) "uninstall entries '$($ours.Name)' are gone"
Assert-OfficialUnchanged 'after uninstalling ours'

Write-Host 'Coexistence test passed'
