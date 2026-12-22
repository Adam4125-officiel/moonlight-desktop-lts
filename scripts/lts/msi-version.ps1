# Prints the numeric Windows version of app/version.txt: MAJOR.MINOR.(PATCH*100+N), where N is the RC number
# (1..98) and a stable version is 99. Exits 1 on any other format. app/app.pro uses it for the exe's file
# version, which the MSI and the bundle bind to. See docs/lts/BUILD-AND-RELEASE.md.
# -Version takes the version as text instead of reading a file.
# Must run on Windows PowerShell 5.1.
param([string]$VersionFile, [string]$Version)

$ErrorActionPreference = 'Stop'
if (-not $PSBoundParameters.ContainsKey('Version')) {
    if (-not $VersionFile) {
        $VersionFile = Join-Path $PSScriptRoot '..\..\app\version.txt'
    }
    # One newline at the end of the file is not part of the version. Anything else is.
    $Version = [System.IO.File]::ReadAllText((Resolve-Path -LiteralPath $VersionFile).ProviderPath) -replace '\r?\n\z', ''
}

# No leading zeros. The digit limits only keep the integer conversions from overflowing.
$number = '(0|[1-9][0-9]{0,4})'
if ($version -cmatch "\A$number\.$number\.$number(-rc\.([1-9][0-9]?))?\z") {
    $major = [int]$Matches[1]
    $minor = [int]$Matches[2]
    $rc = 99
    $valid = $true
    if ($Matches[4]) {
        $rc = [int]$Matches[5]
        $valid = $rc -le 98
    }
    $build = [int]$Matches[3] * 100 + $rc

    # Windows Installer limits
    if ($valid -and $major -le 255 -and $minor -le 255 -and $build -le 65535) {
        Write-Output "$major.$minor.$build"
        exit 0
    }
}

[Console]::Error.WriteLine("Unsupported version '$version': expected MAJOR.MINOR.PATCH or MAJOR.MINOR.PATCH-rc.N (N = 1..98)")
exit 1
