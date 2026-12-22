# Updates an older build of ours, installed into a custom folder, to a newer one the way the updater does, and checks
# that the folder and settings are kept, that going back is refused, and that official Moonlight never changes.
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

# Settings like a paired host, in the shapes QSettings writes
$settingsKey = Join-Path $ours.RegistryKey 'Moonlight'
$hostKey = Join-Path $settingsKey 'hosts\1'
New-Item -Path $hostKey -Force | Out-Null
$bytes = [byte[]](0..255)
New-ItemProperty -LiteralPath $settingsKey -Name 'certificate' -Value $bytes -PropertyType Binary | Out-Null
New-ItemProperty -LiteralPath $settingsKey -Name 'key' -Value $bytes -PropertyType Binary | Out-Null
New-ItemProperty -LiteralPath $settingsKey -Name 'uniqueid' -Value '0123456789ABCDEF' -PropertyType String | Out-Null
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

# 3. Update to NEW with the updater's arguments: no folder
Invoke-Setup $NewInstaller @('/passive') 'new-update'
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
