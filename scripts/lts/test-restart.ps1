# Checks that Moonlight starts again after an update: with the installed MoonlightRestart.exe, for a user whose programs
# have no administrator rights while the installer has them. Ours must be installed and not run. The installer of the
# same version stands in for an update, because it changes nothing; test-upgrade.ps1 has a real one.
# Only for a throwaway CI runner, see installer-test-helpers.ps1.
param(
    [Parameter(Mandatory = $true)][string]$Installer,
    [Parameter(Mandatory = $true)][string]$LogDir,
    [string]$InstallDir
)

. (Join-Path $PSScriptRoot 'installer-test-helpers.ps1')
. (Join-Path $PSScriptRoot 'start-restarter.ps1')

$ours = Get-OurProduct $InstallDir
$restarter = Join-Path $ours.InstallDir 'MoonlightRestart.exe'
Assert (Test-Path -LiteralPath $restarter -PathType Leaf) "$restarter exists"

# An administrator, like most owners of a PC: the installer gets the rights, and other programs of the user don't. On the
# runner, Windows gives them without asking. The user of this script has no such separation.
$user = 'lts-restart'
$password = "Aa1!$([guid]::NewGuid())"
$securePassword = ConvertTo-SecureString $password -AsPlainText -Force
New-LocalUser -Name $user -Password $securePassword | Out-Null
Add-LocalGroupMember -SID 'S-1-5-32-544' -Member $user
$credential = [pscredential]::new("$env:COMPUTERNAME\$user", $securePassword)

# Readable and writable for that user
$shared = Join-Path $env:PUBLIC 'lts-restart'
New-Item -ItemType Directory -Path $shared | Out-Null
icacls.exe $shared /grant "${user}:(OI)(CI)M" | Out-Null
Assert ($LASTEXITCODE -eq 0) "$shared is shared"
Copy-Item -LiteralPath $Installer -Destination (Join-Path $shared 'setup.exe')
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'start-restarter.ps1') -Destination $shared
[System.Diagnostics.Process]::EnterDebugMode()

function Get-OurApps {
    @(Get-CimInstance Win32_Process -Filter "Name='Moonlight.exe'" | Where-Object { $_.ExecutablePath -eq $ours.Exe })
}

# Plays the app that starts an update and quits. Returns the process ID of the restarter and its folder.
function Start-Update([string]$setup, [string]$arguments) {
    $report = Join-Path $shared "$([guid]::NewGuid()).txt"
    $script = Join-Path $shared 'start-restarter.ps1'
    Start-Process -FilePath (Get-Process -Id $PID).Path -Credential $credential -UseNewEnvironment -WindowStyle Hidden `
        -WorkingDirectory ([Environment]::SystemDirectory) -ArgumentList @(
            '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$script`"", '-Restarter', "`"$restarter`"",
            '-Setup', "`"$setup`"", '-SetupArguments', "`"$arguments`"", '-Report', "`"$report`"")
    Wait-Until 60 { (Test-Path -LiteralPath $report) -and (Get-Content -LiteralPath $report -Raw) } | Out-Null
    $lines = "$(Get-Content -LiteralPath $report -Raw)"
    Write-Host $lines
    Assert ($lines -cmatch 'elevated=False\r?\nrestarter=(\d+)\r?\nfolder=(.+?)\r?\n') 'the restarter was started without administrator rights'
    return @{ Id = [int]$Matches[1]; Folder = $Matches[2] }
}

function Wait-Until([int]$seconds, [scriptblock]$condition) {
    $deadline = (Get-Date).AddSeconds($seconds)
    while (-not (& $condition)) {
        if ((Get-Date) -gt $deadline) {
            return $false
        }
        Start-Sleep -Milliseconds 250
    }
    return $true
}

function Test-Ended($update) {
    $null -eq (Get-Process -Id $update.Id -ErrorAction SilentlyContinue)
}

function Get-Title([int]$id) {
    $process = Get-Process -Id $id -ErrorAction SilentlyContinue
    if ($process) { "$($process.MainWindowTitle)" } else { '' }
}

# Exactly one Moonlight, as the right user, in the right session, without administrator rights
function Assert-Restarted([string]$when) {
    Assert (Wait-Until 60 { @(Get-OurApps).Count -gt 0 }) "Moonlight started $when"
    $app = @(Get-OurApps)[0]
    $process = Get-Process -Id $app.ProcessId
    Assert ((Invoke-CimMethod -InputObject $app -MethodName GetOwner).User -eq $user) 'it runs as the user who had it open'
    Assert (-not [LtsHandles]::IsElevated($process.Handle)) 'it has no administrator rights'
    Assert ($app.SessionId -eq (Get-Process -Id $PID).SessionId) 'it is in the session of that user'
    Assert (Wait-Until 60 { $process.Refresh(); $process.MainWindowHandle -ne 0 }) 'it has a window'

    # Neither a second one nor a crash
    Start-Sleep -Seconds 5
    $all = @(Get-OurApps)
    Assert ($all.Count -eq 1 -and $all[0].ProcessId -eq $app.ProcessId) 'it was started once and still runs'
    return $process
}

function Stop-App($process) {
    Assert ($process.CloseMainWindow() -and $process.WaitForExit(60 * 1000)) 'Moonlight closed'
}

$cmd = Join-Path ([Environment]::SystemDirectory) 'cmd.exe'
Assert (@(Get-OurApps).Count -eq 0) 'Moonlight does not run yet'

# 1. After a successful installer. This is the real one, with the arguments of the updater.
$update = Start-Update (Join-Path $shared 'setup.exe') '/passive /norestart'
$app = Assert-Restarted 'after the installer'
Assert (Test-Ended $update) 'the restarter has ended'
Assert (-not (Test-Path -LiteralPath $update.Folder)) 'Moonlight deleted the restarter'

# 2. The user opened Moonlight in the meantime
$update = Start-Update $cmd '/c exit 0'
Assert (Wait-Until 30 { Test-Ended $update }) 'the restarter has ended'
Start-Sleep -Seconds 3
$all = @(Get-OurApps)
Assert ($all.Count -eq 1 -and $all[0].ProcessId -eq $app.Id) 'no second Moonlight was started'
Stop-App $app

# 3. Cancelled: the installed version starts, without a message
$update = Start-Update $cmd '/c exit 1602'
$app = Assert-Restarted 'after a cancelled update'
Assert (Test-Ended $update) 'the restarter has ended without a message'
Stop-App $app

# 4. Failed: the installed version starts, and a message says so
$update = Start-Update $cmd '/c exit 1603'
$app = Assert-Restarted 'after a failed update'
Assert ((Get-Title $update.Id) -ceq $ours.Name) 'a message is shown'
Assert (Wait-Until 150 { Test-Ended $update }) 'it closed itself'
Stop-App $app

# 5. Windows has to restart first: only a message, for an hour
$update = Start-Update $cmd '/c exit 3010'
Assert (Wait-Until 30 { (Get-Title $update.Id) -ceq $ours.Name }) 'a message is shown'
Start-Sleep -Seconds 5
$message = Get-Process -Id $update.Id
Assert ($message.CloseMainWindow() -and $message.WaitForExit(10 * 1000)) 'the restarter ends with its message'
Assert (@(Get-OurApps).Count -eq 0) 'Moonlight was not started'

Write-Host 'Restart test passed'
