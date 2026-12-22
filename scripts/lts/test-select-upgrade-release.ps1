# Tests select-upgrade-release.ps1 with made-up release lists.
$ErrorActionPreference = 'Stop'

$script = Join-Path $PSScriptRoot 'select-upgrade-release.ps1'
$file = [System.IO.Path]::GetTempFileName()
$script:count = 0
$script:failures = 0

# $releases: tags, a leading "draft:" marks a draft. $expected: "version msi", '' for nothing to test, $null for an error.
function Test-Case([string]$version, [string[]]$releases, $expected, [switch]$Tag) {
    $list = @($releases | ForEach-Object {
        @{ tagName = ($_ -replace '^draft:', ''); isDraft = $_.StartsWith('draft:') }
    })
    [System.IO.File]::WriteAllText($file, (ConvertTo-Json -InputObject $list))

    $lines = @(& $script -ReleasesFile $file -Version $version -Tag:$Tag)
    $code = $LASTEXITCODE
    $got = ($lines -replace '^[a-z_]+=', '') -join ' '
    $ok = if ($null -eq $expected) { $code -eq 1 -and -not $lines } else { $code -eq 0 -and $got -ceq $expected }
    $script:count++
    if (-not $ok) {
        Write-Host "FAIL $version (tag: $Tag) from [$($releases -join ', ')]: exit $code '$got', expected '$expected'"
        $script:failures++
    }
}

try {
    Test-Case '1.0.0-rc.2' 'v1.0.0-rc.1' '1.0.0-rc.1 1.0.1'
    Test-Case '1.0.0-rc.2' 'v1.0.0-rc.1' '1.0.0-rc.1 1.0.1' -Tag
    # A release candidate is lower than its stable version
    Test-Case '1.0.0' 'v1.0.0-rc.1', 'v1.0.0-rc.2' '1.0.0-rc.2 1.0.2'
    Test-Case '1.0.1-rc.1' 'v1.0.0', 'v1.0.0-rc.9' '1.0.0 1.0.99'
    Test-Case '1.0.0' 'v1.0.1-rc.1', 'v1.0.0-rc.1' '1.0.0-rc.1 1.0.1'
    # Numbers, not text, and the order of the list does not matter
    Test-Case '1.11.0' 'v1.9.0', 'v1.10.0', 'v1.2.0' '1.10.0 1.10.99'
    Test-Case '1.0.0-rc.11' 'v1.0.0-rc.9', 'v1.0.0-rc.10' '1.0.0-rc.10 1.0.10'
    # Drafts and tags that are no version of ours don't count
    Test-Case '1.0.0' 'v1.0.0-rc.1', 'draft:v1.0.0-rc.2', 'nightly', 'v0.9', '1.0.0-rc.3' '1.0.0-rc.1 1.0.1'
    Test-Case '1.0.0-rc.2' 'draft:v1.0.0-rc.2', 'v1.0.0-rc.1' '1.0.0-rc.1 1.0.1'
    # Already published
    Test-Case '1.0.0-rc.2' 'v1.0.0-rc.1', 'v1.0.0-rc.2' ''
    Test-Case '1.0.0-rc.2' 'v1.0.0-rc.1', 'v1.0.0-rc.2' '1.0.0-rc.1 1.0.1' -Tag
    # Nothing older
    Test-Case '1.0.0-rc.1' @() ''
    Test-Case '1.0.0-rc.1' 'v1.0.0' ''
    Test-Case '1.0.0-rc.1' @() $null -Tag
    Test-Case '1.0.0-rc.1' 'v1.0.0', 'draft:v0.9.0' $null -Tag
    Test-Case 'not-a-version' 'v1.0.0' $null
}
finally {
    Remove-Item -LiteralPath $file -Force
}

if ($script:failures) {
    Write-Host "$($script:failures) of $($script:count) cases failed"
    exit 1
}
Write-Host "All $($script:count) cases behaved as expected"
exit 0
