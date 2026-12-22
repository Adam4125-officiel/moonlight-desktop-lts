$ErrorActionPreference = 'Stop'

$Organization = "moonlight-stream"
$PrebuiltRepo = "moonlight-qt-deps"
$TargetDir = Join-Path $PSScriptRoot "libs\windows"
$Assets = @("windows-x64.zip", "windows-ARM64.zip")
$Tag = "v26"

# moonlight-lts: SHA-256 of the release files, because a tag can be moved and its files replaced. When $Tag changes,
# compute the hashes from the new downloads and compare them with the digests that GitHub shows for the release.
$LtsHashes = @{
    "v26/windows-x64.zip"   = "7fc1af71c1bf1bc04ea2824c19f2f9dadb38c46d0c3a00593809794071d11696"
    "v26/windows-ARM64.zip" = "0a11c3054497036c52f39213dac93626ad7805da70759df86a3fa9690d7ffad7"
}
foreach ($AssetName in $Assets) {
    if (-not $LtsHashes["$Tag/$AssetName"]) {
        throw "setup-deps.ps1 has no SHA-256 for $Tag/$AssetName. Add it to `$LtsHashes."
    }
}

if (Test-Path $TargetDir) {
    Write-Host "Cleaning target directory..." -ForegroundColor Cyan
    Remove-Item -Path "$TargetDir\*" -Recurse -Force
} else {
    New-Item -ItemType Directory -Path $TargetDir | Out-Null
}

foreach ($AssetName in $Assets) {
    $Url = "https://github.com/$Organization/$PrebuiltRepo/releases/download/$Tag/$AssetName"
    $ArchivePath = Join-Path $env:TEMP $AssetName

    Write-Host "Downloading $AssetName..." -ForegroundColor Cyan
    curl.exe -s -L -f -o "$ArchivePath" "$Url"
    if ($LASTEXITCODE -ne 0) {
        exit $LASTEXITCODE
    }

    # moonlight-lts: nothing is unpacked unless it is the file we know
    $Hash = (Get-FileHash -LiteralPath $ArchivePath -Algorithm SHA256).Hash
    if ($Hash -ne $LtsHashes["$Tag/$AssetName"]) {
        Remove-Item $ArchivePath
        throw "$AssetName of $Tag has the SHA-256 $Hash instead of $($LtsHashes["$Tag/$AssetName"])"
    }

    Write-Host "Extracting $AssetName..." -ForegroundColor Cyan
    Expand-Archive -Path $ArchivePath -DestinationPath $TargetDir -Force
    Remove-Item $ArchivePath
}

Write-Host "Dependencies successfully deployed" -ForegroundColor Green