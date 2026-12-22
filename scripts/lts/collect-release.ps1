# Copies the built packages to build\release under their release names and writes SHA256SUMS.txt over them.
# Run it from anywhere after scripts\generate-bundle.bat. The names are frozen after the first public build: the
# updater looks for them. See docs/lts/FEATURE-updater.md.
$ErrorActionPreference = 'Stop'

$build = Join-Path $PSScriptRoot '..\..\build'
$release = Join-Path $build 'release'
$version = [System.IO.File]::ReadAllText((Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..\app\version.txt')).ProviderPath) -replace '\r?\n\z', ''

# Built file -> release name
$files = [ordered]@{
    "installer-release\MoonlightSetup-$version.exe"           = "MoonlightDesktopLTS-Setup-$version.exe"
    "installer-x64-release\MoonlightPortable-x64-$version.zip"     = "MoonlightDesktopLTS-Portable-x64-$version.zip"
    "installer-arm64-release\MoonlightPortable-arm64-$version.zip" = "MoonlightDesktopLTS-Portable-arm64-$version.zip"
}

if (Test-Path -LiteralPath $release) {
    Remove-Item -LiteralPath $release -Recurse -Force
}
New-Item -ItemType Directory -Path $release | Out-Null

$sums = ''
foreach ($source in $files.Keys) {
    $target = Join-Path $release $files[$source]
    Copy-Item -LiteralPath (Join-Path $build $source) -Destination $target
    # The format of sha256sum: lowercase hash, two spaces, file name, LF
    $sums += "$((Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash.ToLowerInvariant())  $($files[$source])`n"
}
[System.IO.File]::WriteAllText((Join-Path $release 'SHA256SUMS.txt'), $sums)
Write-Host $sums
