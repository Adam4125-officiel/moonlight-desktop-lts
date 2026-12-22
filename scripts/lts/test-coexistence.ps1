# Installs official Moonlight, then ours beside it, starts and closes our app, tests that it starts again after
# an update, then uninstalls ours, and checks that
# official Moonlight's install and data never change. Only for a throwaway CI runner, see installer-test-helpers.ps1.
param(
    [Parameter(Mandatory = $true)][string]$Installer,
    [Parameter(Mandatory = $true)][string]$ExpectedVersion,
    [Parameter(Mandatory = $true)][string]$LogDir
)

. (Join-Path $PSScriptRoot 'installer-test-helpers.ps1')

New-Item -ItemType Directory -Force -Path $LogDir | Out-Null
$LogDir = (Resolve-Path -LiteralPath $LogDir).ProviderPath
$Installer = (Resolve-Path -LiteralPath $Installer).ProviderPath

$official = Get-OfficialProduct
$ours = Get-OurProduct
Assert (-not (Test-Path -LiteralPath $ours.InstallDir)) "$($ours.InstallDir) does not exist on a clean runner"

# 1. Official Moonlight, with planted data
$baseline = @(Install-Official $official)

# 2. Ours, beside it. The updater starts the installer with this lock on it: others can only read the file.
$lock = [System.IO.File]::Open($Installer, 'Open', 'Read', 'Read')
try {
    Invoke-Setup $Installer @('/install', '/quiet') 'lts-install'
}
finally {
    $lock.Dispose()
}
Assert-Installed $ours
Assert-InstallRecord $ours.InstallDir
Assert-OurVersion $ours $ExpectedVersion
Assert-SameSnapshot $baseline @(Get-ProductSnapshot $official) 'official-after-install' `
    'official Moonlight unchanged after installing ours'

# 3. The app itself starts, loads its GUI, checks for updates and closes
$app = Start-OurApp $ours 'app'
Stop-OurApp $app 'app'
Assert-SameSnapshot $baseline @(Get-ProductSnapshot $official) 'official-after-app' `
    'official Moonlight unchanged after running ours'

# 4. It starts again after an update
& (Join-Path $PSScriptRoot 'test-restart.ps1') -Installer $Installer -LogDir $LogDir
Assert-SameSnapshot $baseline @(Get-ProductSnapshot $official) 'official-after-restart' `
    'official Moonlight unchanged after the restart test'

# 5. Uninstall ours. Plant data like the app writes, which only the installer's cleanup removes.
$settingsKey = Join-Path $ours.RegistryKey 'Moonlight'
New-Item -Path $settingsKey -Force | Out-Null
New-ItemProperty -LiteralPath $settingsKey -Name 'LtsSentinel' -Value 'our settings' -PropertyType String | Out-Null
$appDataFile = Join-Path $ours.AppData 'Moonlight\cache\lts-sentinel.txt'
New-Item -ItemType Directory -Force -Path (Split-Path $appDataFile) | Out-Null
Set-Content -LiteralPath $appDataFile -Value 'our app data'

Uninstall-Ours $ours
Assert-SameSnapshot $baseline @(Get-ProductSnapshot $official) 'official-after-uninstall' `
    'official Moonlight unchanged after uninstalling ours'

Write-Host 'Coexistence test passed'
