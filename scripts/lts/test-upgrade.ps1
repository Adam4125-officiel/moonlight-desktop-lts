# Updates an older build of ours, installed into a custom folder, to a newer one the way the updater does, while the old
# app is still running, and checks that the update is complete, that the folder and settings are kept, that going back is refused, and that official Moonlight never changes.
# OLD is normally the last published release. Versions are Windows versions (see msi-version.ps1), e.g. 1.0.1.
# Only for a throwaway CI runner, see installer-test-helpers.ps1.
param(
    [Parameter(Mandatory = $true)][string]$OldInstaller,
    [Parameter(Mandatory = $true)][string]$NewInstaller,
    [Parameter(Mandatory = $true)][string]$OldVersion,
    [Parameter(Mandatory = $true)][string]$NewVersion,
    [Parameter(Mandatory = $true)][string]$LogDir
)

. (Join-Path $PSScriptRoot 'installer-test-helpers.ps1')
. (Join-Path $PSScriptRoot 'start-restarter.ps1')

# ERROR_PRODUCT_VERSION, as a Win32 code or as an HRESULT
$DowngradeExitCodes = 1638, -2147023258

New-Item -ItemType Directory -Force -Path $LogDir | Out-Null
$LogDir = (Resolve-Path -LiteralPath $LogDir).ProviderPath
$OldInstaller = (Resolve-Path -LiteralPath $OldInstaller).ProviderPath
$NewInstaller = (Resolve-Path -LiteralPath $NewInstaller).ProviderPath
Assert ([version]$OldVersion -lt [version]$NewVersion) "$OldVersion is older than $NewVersion"

$customDir = "$env:SystemDrive\LTS Upgrade Test\My Moonlight"
$decoyDir = "$env:SystemDrive\LTS Upgrade Test\Decoy"
$official = Get-OfficialProduct
$ours = Get-OurProduct $customDir
$default = Get-OurProduct
foreach ($dir in $default.InstallDir, $customDir, $decoyDir) {
    Assert (-not (Test-Path -LiteralPath $dir)) "$dir does not exist on a clean runner"
}

# 1. Official Moonlight, with planted data
$baseline = @(Install-Official $official)

# 2. OLD into a custom folder. A recorded folder is planted first: the command line must win over it.
Assert ($null -eq (Get-InstallRecord Registry64)) 'no install folder is recorded yet'
New-Item -Path 'HKLM:\Software\Moonlight Desktop LTS' | Out-Null
New-ItemProperty -LiteralPath 'HKLM:\Software\Moonlight Desktop LTS' -Name 'InstallFolder' -Value "$decoyDir\" -PropertyType String | Out-Null

Invoke-Setup $OldInstaller @('/install', '/quiet', "InstallFolder=`"$customDir`"") 'old-install'
Assert-Installed $ours
Assert-InstallRecord $customDir
Assert-OurVersion $ours $OldVersion
Assert (-not (Test-Path -LiteralPath $decoyDir)) 'the command line folder won over the recorded one'
Assert (-not (Test-Path -LiteralPath $default.InstallDir)) "nothing in $($default.InstallDir)"
$entryCount = @(Get-UninstallEntries $ours.Name).Count
$ruleCount = @(Get-FirewallRules $ours.Name).Count

# The app creates its identity (certificate, key) at the first start. It stays open during the update.
$window = Start-OurApp $ours 'old-app'
Start-Sleep -Seconds 3

# Settings like a paired host, in the shapes QSettings writes
$settingsKey = Join-Path $ours.RegistryKey 'Moonlight'
$hostKey = Join-Path $settingsKey 'hosts\1'
Assert ("$((Get-Item -LiteralPath $settingsKey).GetValue('certificate'))" -ne '') 'the app created its identity'
New-Item -Path $hostKey -Force | Out-Null
$bytes = [byte[]](0..255)
New-ItemProperty -LiteralPath (Split-Path $hostKey) -Name 'size' -Value 1 -PropertyType DWord | Out-Null
New-ItemProperty -LiteralPath $hostKey -Name 'hostname' -Value 'TEST-HOST' -PropertyType String | Out-Null
New-ItemProperty -LiteralPath $hostKey -Name 'uuid' -Value '00000000-0000-0000-0000-000000000001' -PropertyType String | Out-Null
New-ItemProperty -LiteralPath $hostKey -Name 'manualaddress' -Value '192.0.2.1' -PropertyType String | Out-Null
New-ItemProperty -LiteralPath $hostKey -Name 'srvcert' -Value $bytes -PropertyType Binary | Out-Null
# Only this subkey: the parent holds the installer's own values
$settings = @(Get-RegistrySnapshot $settingsKey)
$appDataFile = Join-Path $ours.AppData 'Moonlight\cache\lts-sentinel.txt'
New-Item -ItemType Directory -Force -Path (Split-Path $appDataFile) | Out-Null
Set-Content -LiteralPath $appDataFile -Value 'our app data'

# 3. Update to NEW with the updater's arguments: no folder. The updater starts the installer and then quits, which can
# take half a minute, so the old files are in use in two ways:
# - A window that doesn't close by itself. Windows Installer has to close it.
# - A process without a window, like the app while it quits. Nothing can ask it to close, so the installer has to wait.
#   This one looks for a host that doesn't exist and ends after 30 seconds. It is no child of this script, because
#   they would share a console, and closing that would also end the runner.
$pending = Get-PendingRenames
$created = Invoke-CimMethod -ClassName Win32_Process -MethodName Create `
    -Arguments @{ CommandLine = "`"$($ours.Exe)`" list 192.0.2.2" }
Assert ($created.ReturnValue -eq 0) 'the app without a window was started'
$windowless = Get-Process -Id $created.ProcessId
$null = $windowless.Handle

# Versions up to 1.0.0-rc.2 can't start again by themselves
$restarter = Join-Path $ours.InstallDir 'MoonlightRestart.exe'
$restarts = Test-Path -LiteralPath $restarter
$restarterProcess = $null

$started = Get-Date
$code = Start-Setup $NewInstaller @('/passive') 'new-update' {
    param($setup)
    # Like the app: at once, because the installer closes the window seconds later
    if ($restarts) {
        $script:restarterProcess = Start-Restarter $restarter $setup $window
    }
}
$ended = Get-Date
# Not 3010, which asks for a restart
Assert ($code -eq 0) "the update ended with $code after $([int]($ended - $started).TotalSeconds) s"
foreach ($process in $window, $windowless) {
    Assert ($process.HasExited) "process $($process.Id) of the old version is gone"
    Assert ($process.ExitTime -gt $started.AddSeconds(1) -and $process.ExitTime -lt $ended) `
        "it ran during the update, for $([int]($process.ExitTime - $started).TotalSeconds) s"
}
$left = @(Get-PendingRenames | Where-Object { $pending -notcontains $_ -and $_ -match 'Moonlight|Config\.Msi' })
Assert ($left.Count -eq 0) "nothing is left to do at the next restart $($left -join ', ')"
Assert-AppLog 'old-app'
Assert-Installed $ours
Assert-InstallRecord $customDir
Assert-OurVersion $ours $NewVersion
Assert (-not (Test-Path -LiteralPath $default.InstallDir)) "nothing in $($default.InstallDir)"
Assert (@(Get-UninstallEntries $ours.Name).Count -eq $entryCount) "the old version's uninstall entries are gone"
foreach ($entry in @(Get-UninstallEntries $ours.Name)) {
    # Windows Installer ignores a fourth field, so compare three
    $entryVersion = $entry.GetValue('DisplayVersion')
    Assert (([version]$entryVersion).ToString(3) -eq $NewVersion) "uninstall entry $($entry.PSChildName) is $entryVersion"
}
Assert (@(Get-FirewallRules $ours.Name).Count -eq $ruleCount) 'no extra firewall rule'
Assert-SameSnapshot $settings @(Get-RegistrySnapshot $settingsKey) 'settings-after-update' 'settings kept by the update'
Assert-SameSnapshot $baseline @(Get-ProductSnapshot $official) 'official-after-update' `
    'official Moonlight unchanged after the update'

# Informational: the app data folder only holds caches
$appDataKept = Test-Path -LiteralPath $appDataFile
$note = "App data in $($ours.AppData) survived the update: $appDataKept"
Write-Host $note
if ($env:GITHUB_STEP_SUMMARY) {
    Add-Content -LiteralPath $env:GITHUB_STEP_SUMMARY -Value $note
}

# The old version started the new one. test-restart.ps1 has more about this.
if ($restarts) {
    Assert ($restarterProcess.WaitForExit(30 * 1000)) 'the restarter has ended'
    Start-Sleep -Seconds 5
    $apps = @(Get-Process -Name 'Moonlight' -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $ours.Exe })
    Assert ($apps.Count -eq 1) "Moonlight $NewVersion started once by itself"
    Assert ($apps[0].CloseMainWindow() -and $apps[0].WaitForExit(60 * 1000)) 'it closed'
}
else {
    Write-Host "Moonlight $OldVersion can't start the new version by itself"
}

# The updated app works
$app = Start-OurApp $ours 'new-app'
Stop-OurApp $app 'new-app'

# The uninstall must have something to remove
New-Item -ItemType Directory -Force -Path (Split-Path $appDataFile) | Out-Null
Set-Content -LiteralPath $appDataFile -Value 'our app data'

# 4. Going back is refused and changes nothing
$before = @(Get-ProductSnapshot $ours) + "record $((Get-InstallRecord Registry64).Value)"
$code = Start-Setup $OldInstaller @('/passive') 'old-over-new'
Assert ($DowngradeExitCodes -contains $code) "installing $OldVersion over $NewVersion is refused (exit code $code)"
Assert-SameSnapshot $before (@(Get-ProductSnapshot $ours) + "record $((Get-InstallRecord Registry64).Value)") `
    'ours-after-downgrade' "$NewVersion is intact after the refused downgrade"

# 5. Uninstall
Uninstall-Ours $ours
Assert (-not (Test-Path -LiteralPath $default.InstallDir)) "nothing in $($default.InstallDir)"
Assert-SameSnapshot $baseline @(Get-ProductSnapshot $official) 'official-after-uninstall' `
    'official Moonlight unchanged after uninstalling ours'

Write-Host 'Upgrade test passed'
