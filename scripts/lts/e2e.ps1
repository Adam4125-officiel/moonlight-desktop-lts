# Throwaway: a user without administrator rights updates an older throwaway version to the published release from inside
# the app, with the real download and signature check.
param([string]$Installer, [string]$LogDir, [int]$Rounds = 1)
. (Join-Path $PSScriptRoot 'installer-test-helpers.ps1')
. (Join-Path $PSScriptRoot 'start-restarter.ps1')
New-Item -ItemType Directory -Force -Path $LogDir | Out-Null
$ours = Get-OurProduct

Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes, System.Windows.Forms, System.Drawing
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
public static class Ui {
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr w);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr w, out uint pid);
  [DllImport("user32.dll")] public static extern void keybd_event(byte k, byte s, uint f, UIntPtr e);
  public static void Key(byte k) { keybd_event(k, 0, 0, UIntPtr.Zero); keybd_event(k, 0, 2, UIntPtr.Zero); }
  public static uint ForegroundPid() { uint p; GetWindowThreadProcessId(GetForegroundWindow(), out p); return p; }
}
'@
$script:shot = 0
function Shot([string]$name) {
    $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    $bmp = [System.Drawing.Bitmap]::new($b.Width, $b.Height)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
    $script:shot++
    $bmp.Save((Join-Path $LogDir "$script:shot-$name.png"))
}
$user = 'lts-e2e'
$secure = ConvertTo-SecureString "Aa1!$([guid]::NewGuid())" -AsPlainText -Force
New-LocalUser -Name $user -Password $secure | Out-Null
Add-LocalGroupMember -SID 'S-1-5-32-544' -Member $user
$cred = [pscredential]::new("$env:COMPUTERNAME\$user", $secure)
[System.Diagnostics.Process]::EnterDebugMode()

foreach ($round in 1..$Rounds) {
Write-Host "===== round $round"
Invoke-Setup $Installer @('/install', '/quiet') "install-a-$round"
Assert-OurVersion $ours '1.0.1'
Start-Process -FilePath $ours.Exe -Credential $cred -UseNewEnvironment -WorkingDirectory $ours.InstallDir
$old = $null
foreach ($i in 1..120) {
    $old = Get-Process Moonlight -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($old -and $old.MainWindowHandle -ne 0) { break }
    Start-Sleep -Milliseconds 500
}
Assert ($null -ne $old -and $old.MainWindowHandle -ne 0) 'old app has a window'
Assert (-not [LtsHandles]::IsElevated($old.Handle)) 'old app is not elevated'
Start-Sleep 8
[Ui]::SetForegroundWindow($old.MainWindowHandle) | Out-Null
Start-Sleep 1
Shot 'start'
$window = [System.Windows.Automation.AutomationElement]::FromHandle($old.MainWindowHandle)
$any = [System.Windows.Automation.Condition]::TrueCondition
function Elements { $window.FindAll([System.Windows.Automation.TreeScope]::Descendants, $any) }
function Find-Button([string]$name) {
    Elements | Where-Object { $_.Current.Name -ceq $name -and $_.Current.ControlType -eq [System.Windows.Automation.ControlType]::Button } | Select-Object -First 1
}
function Press($button) { $button.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke() }
$ok = Find-Button 'OK'
if ($ok) { Press $ok; Start-Sleep 2 }
[Ui]::SetForegroundWindow($old.MainWindowHandle) | Out-Null
[Ui]::Key(0x5D)
Start-Sleep 3
Shot 'settings'
Elements | Select-Object -First 60 | ForEach-Object { "$($_.Current.ControlType.ProgrammaticName) | $($_.Current.Name)" } | Write-Host
foreach ($i in 1..10) {
    $show = Find-Button 'Show update'
    if ($show) { break }
    $check = Find-Button 'Check for updates'
    Assert ($null -ne $check) 'the settings have a check button'
    Press $check
    Start-Sleep 3
    Shot "checked$i"
    Start-Sleep 60
}
Assert ($null -ne $show) 'an update was found'
Press $show
Start-Sleep 2
Shot 'dialog'
$texts = (Elements | ForEach-Object { $_.Current.Name }) -join "`n"
Assert ($texts -match 'opens again when the installer has finished') 'the dialog says that Moonlight opens again'
Press (Find-Button 'Update')
$pressed = Get-Date
$seenRestarter = $false; $setupElevated = $false; $deadline = (Get-Date).AddMinutes(4)
$new = $null; $exited = $null
while (-not $new -and (Get-Date) -lt $deadline) {
    foreach ($r in @(Get-Process MoonlightRestart -ErrorAction SilentlyContinue)) {
        if (-not $seenRestarter) {
            $seenRestarter = $true
            Write-Host "restarter after $([int]((Get-Date) - $pressed).TotalMilliseconds) ms, old app has quit: $($old.HasExited), elevated: $([LtsHandles]::IsElevated($r.Handle)), $($r.Path)"
        }
    }
    foreach ($s in @(Get-Process | Where-Object { $_.Name -like 'MoonlightDesktopLTS-Setup*' })) {
        try {
            if (-not $setupElevated -and [LtsHandles]::IsElevated($s.Handle)) {
                $setupElevated = $true
                Write-Host "elevated setup after $([int]((Get-Date) - $pressed).TotalMilliseconds) ms"
                # Like a fast installer that closes Moonlight long before it would quit by itself
                if ($round % 2 -eq 0) { Write-Host "closing the old app now: $($old.CloseMainWindow())" }
            }
        } catch { Write-Host "$_" }
    }
    if (-not $exited -and $old.HasExited) {
        $exited = Get-Date
        Write-Host "old app quit after $([int]($exited - $pressed).TotalMilliseconds) ms with $($old.ExitCode)"
        Shot 'installing'
    }
    if ($exited) {
        $new = Get-Process Moonlight -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $ours.Exe } | Select-Object -First 1
    }
    Start-Sleep -Milliseconds 100
}
if (-not $new) { Shot 'nothing'; Get-Process | Where-Object Name -match 'Moonlight' | Format-Table Id, Name, Path | Out-String | Write-Host }
Assert ($null -ne $exited) 'the old app has quit'
Assert ($seenRestarter -and $setupElevated) 'saw the restarter and an elevated installer'
Assert ($null -ne $new) "the new app started $([int]((Get-Date) - $exited).TotalSeconds) s after the old one quit"
Start-Sleep 10
Shot 'after'
$apps = @(Get-CimInstance Win32_Process -Filter "Name='Moonlight.exe'")
Assert ($apps.Count -eq 1) 'exactly one app'
$new = Get-Process -Id $apps[0].ProcessId
Assert (-not [LtsHandles]::IsElevated($new.Handle)) 'the new app is not elevated'
Assert ((Invoke-CimMethod -InputObject $apps[0] -MethodName GetOwner).User -eq $user) 'the new app runs as the same user'
Assert ($new.SessionId -eq (Get-Process -Id $PID).SessionId) 'same session'
Assert-OurVersion $ours '1.0.2'
Assert (@(Get-Process MoonlightRestart -ErrorAction SilentlyContinue).Count -eq 0) 'the restarter has ended'
"foreground: $([Ui]::ForegroundPid()), new app: $($new.Id), $((Get-Process -Id ([Ui]::ForegroundPid())).Name)"
Get-ChildItem "C:\Users\$user\AppData\Local\Temp" -Recurse -Force -ErrorAction SilentlyContinue | Where-Object FullName -match 'Moonlight' | ForEach-Object FullName

Assert ($new.CloseMainWindow() -and $new.WaitForExit(60000)) 'the new app closed'
$command = (Get-VisibleUninstallEntry $ours.Name).GetValue('QuietUninstallString')
Assert ($command -match '\A"([^"]+)"') 'uninstall command found'
Invoke-Setup $Matches[1] @('/uninstall', '/quiet') "uninstall-$round"
Write-Host "ROUND PASSED $round"
}
Write-Host 'End-to-end test passed'
