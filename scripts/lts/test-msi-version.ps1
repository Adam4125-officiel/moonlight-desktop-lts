# Tests msi-version.ps1 with the same PowerShell that runs this script.
$ErrorActionPreference = 'Stop'

$shell = (Get-Process -Id $PID).Path
$script = Join-Path $PSScriptRoot 'msi-version.ps1'
$temp = Join-Path ([System.IO.Path]::GetTempPath()) ([System.IO.Path]::GetRandomFileName())
New-Item -ItemType Directory -Path $temp | Out-Null

function Invoke-MsiVersion([string]$content) {
    $file = Join-Path $temp 'version.txt'
    [System.IO.File]::WriteAllText($file, $content)

    $start = New-Object System.Diagnostics.ProcessStartInfo
    $start.FileName = $shell
    $start.Arguments = "-NoProfile -ExecutionPolicy Bypass -File `"$script`" -VersionFile `"$file`""
    $start.UseShellExecute = $false
    $start.RedirectStandardOutput = $true
    $start.RedirectStandardError = $true
    $process = [System.Diagnostics.Process]::Start($start)
    $stderr = $process.StandardError.ReadToEndAsync()
    $stdout = $process.StandardOutput.ReadToEnd()
    $process.WaitForExit()

    return @{ Code = $process.ExitCode; Out = $stdout.Trim(); Err = $stderr.Result.Trim() }
}

$valid = @(
    @('1.0.0-rc.1', '1.0.1'),
    @('1.0.0', '1.0.99'),
    @('1.0.1-rc.1', '1.0.101'),
    @('1.0.1', '1.0.199'),
    @('1.0.0-rc.98', '1.0.98'),
    @('2.13.7-rc.12', '2.13.712'),
    @('255.255.654', '255.255.65499'),
    @("1.0.0`n", '1.0.99')
)
$invalid = @(
    '', '1.0', '1.0.0.0', 'v1.0.0', ' 1.0.0', '1.0.0 ', "1.0.0`n`n", '1.0.0-rc', '1.0.0-rc1', '1.0.0-RC.1',
    '1.0.0-beta.1', '1.0.0-rc.0', '1.0.0-rc.99', '1.0.0-rc.100', '1.0.0-rc.01', '01.0.0', '1.00.0', '1.0.01',
    '256.0.0', '1.256.0', '1.0.655', '99999999999.0.0'
)

$failures = 0
try {
    foreach ($case in $valid) {
        $result = Invoke-MsiVersion $case[0]
        if ($result.Code -ne 0 -or $result.Out -cne $case[1]) {
            Write-Host "FAIL '$($case[0])': expected $($case[1]), got exit $($result.Code) '$($result.Out)' $($result.Err)"
            $failures++
        }
    }
    foreach ($content in $invalid) {
        # Require our own message, so that a script that cannot run at all does not pass
        $result = Invoke-MsiVersion $content
        if ($result.Code -ne 1 -or $result.Out -or $result.Err -notlike 'Unsupported version*') {
            Write-Host "FAIL '$content': expected a rejection, got exit $($result.Code) '$($result.Out)' $($result.Err)"
            $failures++
        }
    }

    # The same from text, as select-upgrade-release.ps1 uses it
    $result = & $script -Version '1.0.0-rc.2'
    if ($LASTEXITCODE -ne 0 -or "$result" -cne '1.0.2') {
        Write-Host "FAIL -Version 1.0.0-rc.2: expected 1.0.2, got exit $LASTEXITCODE '$result'"
        $failures++
    }
    $result = & $script -Version 'v1.0.0'
    if ($LASTEXITCODE -ne 1 -or $result) {
        Write-Host "FAIL -Version v1.0.0: expected a rejection, got exit $LASTEXITCODE '$result'"
        $failures++
    }
}
finally {
    Remove-Item -LiteralPath $temp -Recurse -Force
}

if ($failures) {
    Write-Host "$failures version mapping case(s) failed"
    exit 1
}
Write-Host "$($valid.Count) valid and $($invalid.Count) invalid versions behaved as expected"
exit 0
