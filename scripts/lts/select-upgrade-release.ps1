# Chooses the release that the "upgrade" job updates from: the newest published one whose version is lower than
# -Version. Prints "version=..." and "msi_version=..." for GITHUB_OUTPUT, or nothing if there is nothing to test: the
# version is already published, or no lower one is. With -Tag, for the build of a release, an already published version
# is tested too, and a missing lower release is an error.
# -ReleasesFile is the output of: gh release list --json tagName,isDraft
param(
    [Parameter(Mandatory = $true)][string]$ReleasesFile,
    [Parameter(Mandatory = $true)][string]$Version,
    [switch]$Tag
)

$ErrorActionPreference = 'Stop'
$msiScript = Join-Path $PSScriptRoot 'msi-version.ps1'

# Windows versions order like ours: a release candidate is lower than its stable version
function Get-MsiVersion([string]$text) {
    $result = & $msiScript -Version $text
    if ($LASTEXITCODE -ne 0) {
        return $null
    }
    return [version]"$result"
}

$current = Get-MsiVersion $Version
if ($null -eq $current) {
    exit 1
}

# Windows PowerShell passes a JSON array on as one object, unless it is assigned first
$releases = Get-Content -LiteralPath $ReleasesFile -Raw | ConvertFrom-Json
$best = $null
$published = $false
foreach ($release in @($releases)) {
    if ($release.isDraft -or $release.tagName -cnotlike 'v*') {
        continue
    }
    $text = $release.tagName.Substring(1)
    $msi = Get-MsiVersion $text
    if ($null -eq $msi) {
        continue
    }
    if ($msi -eq $current) {
        $published = $true
    }
    elseif ($msi -lt $current -and ($null -eq $best -or $msi -gt $best.Msi)) {
        $best = @{ Text = $text; Msi = $msi }
    }
}

if ($published -and -not $Tag) {
    Write-Host "::notice::Upgrade not tested: $Version is already published"
    exit 0
}
if ($null -eq $best) {
    if ($Tag) {
        Write-Host "::error::No published release is older than $Version"
        exit 1
    }
    Write-Host "::notice::Upgrade not tested: no published release is older than $Version"
    exit 0
}

Write-Host "Updating from $($best.Text) (Windows $($best.Msi)) to $Version (Windows $current)"
Write-Output "version=$($best.Text)"
Write-Output "msi_version=$($best.Msi)"
exit 0
