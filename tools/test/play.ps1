# Clicks PLAY in the launcher's window, for one or more copies of the game: chooses each in the
# list of installations, starts it, waits for the game's window and ends that game again.
# usage: play.ps1 <SWGBModern.exe> <folder for pictures> <game folder> [<game folder> ...]
# The launcher keeps its settings in a folder of its own here (SWGBM_SETTINGS), so the player's
# are neither read nor changed. The folders must be test copies: the mod is installed there.
param([Parameter(Mandatory)] [string] $Exe, [Parameter(Mandatory)] [string] $Pictures, [Parameter(Mandatory, ValueFromRemainingArguments)] [string[]] $Games)
$ErrorActionPreference = 'Stop'
$Games = $Games | ForEach-Object { (Resolve-Path $_).Path }
foreach ($g in $Games) { if ($g -notmatch 'test|scratch') { Write-Output "FAIL  not a test copy: $g"; exit 2 } }
if (Get-Process SWGBModern -ErrorAction SilentlyContinue) { Write-Output 'FAIL  the launcher is open: close it first'; exit 2 }
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes, System.Drawing
$A = [Windows.Automation.AutomationElement]; $T = [Windows.Automation.ControlType]
$all = [Windows.Automation.TreeScope]::Descendants
$own = Join-Path $env:APPDATA 'SWGBModern\launcher.json'
$before = if (Test-Path $own) { (Get-FileHash $own).Hash }
$settings = Join-Path ([IO.Path]::GetTempPath()) ("swgbm-play-" + [Guid]::NewGuid().ToString('N').Substring(0, 8))
New-Item -ItemType Directory -Force $Pictures, $settings | Out-Null
@{ GameDir = $Games[-1]; KnownDirs = $Games; Profile = 'enhanced'; Language = 'en'; EfOwnResolution = $true; CheckUpdates = $false } | ConvertTo-Json | Set-Content "$settings\launcher.json"
$env:SWGBM_SETTINGS = $settings
# as from Steam's launch options, with the program that Steam would have started: selects the first one
$p = Start-Process (Resolve-Path $Exe) -ArgumentList "`"$($Games[0])\steam.exe`"" -PassThru

function Find-One($from, $kind, $test) {
    $from.FindAll($all, [Windows.Automation.PropertyCondition]::new($A::ControlTypeProperty, $kind)) | Where-Object $test | Select-Object -First 1
}
function Get-Windows {
    $A::RootElement.FindAll([Windows.Automation.TreeScope]::Children, [Windows.Automation.PropertyCondition]::new($A::ProcessIdProperty, $p.Id))
}
# the list of installations gives the entry it shows as its help text
function Get-Shown { (Find-One $main $T::ComboBox { $_.Current.Name -eq 'Game folder' }).Current.HelpText }
function Get-Texts($w) { $w.FindAll($all, [Windows.Automation.Condition]::TrueCondition) | ForEach-Object { $_.Current.Name } | Where-Object { $_ } }
function Save-Picture($name) {
    $r = $main.Current.BoundingRectangle
    $b = [Drawing.Bitmap]::new([int]$r.Width, [int]$r.Height); $g = [Drawing.Graphics]::FromImage($b)
    $g.CopyFromScreen([int]$r.X, [int]$r.Y, 0, 0, $b.Size); $g.Dispose(); $b.Save("$Pictures/$name.png"); $b.Dispose()
}
try {
    for ($i = 0; $i -lt 60 -and -not $main; $i++) { Start-Sleep -Milliseconds 500; $main = Get-Windows | Where-Object { $_.Current.Name -eq 'SWGB Modern' } | Select-Object -First 1 }
    if (-not $main) { throw 'the launcher shows no window' }
    Start-Sleep 1; $n = 0
    if (-not ((Get-Shown) -match ('^\w+: ' + [regex]::Escape($Games[0]) + '$'))) { throw 'the installation named by the arguments is not the one shown' }
    foreach ($g in $Games) {
        $n++
        $main.GetCurrentPattern([Windows.Automation.WindowPattern]::Pattern).SetWindowVisualState('Normal'); Start-Sleep -Milliseconds 700
        # the list of installations is the one whose entries end in a folder
        $item = $null
        foreach ($box in $main.FindAll($all, [Windows.Automation.PropertyCondition]::new($A::ControlTypeProperty, $T::ComboBox))) {
            $list = $box.GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern); $list.Expand(); Start-Sleep -Milliseconds 300
            $item = Find-One $box $T::ListItem { (Get-Texts $_) -match ('^\w+: ' + [regex]::Escape($g) + '$') -or $_.Current.Name.Contains($g) }
            if ($item) { if ($n -eq 1) { Save-Picture 'installations' }; $item.GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select() }
            $list.Collapse(); if ($item) { break }
        }
        if (-not $item) { throw "not in the list of installations: $g" }
        Start-Sleep -Milliseconds 500; Save-Picture "play $n"
        if (-not ((Get-Shown) -match ('^\w+: ' + [regex]::Escape($g) + '$'))) { throw "the list does not show $g" }
        $button = Find-One $main $T::Button { $_.Current.Name -eq 'PLAY' }
        $button.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
        $game = $null
        for ($i = 0; $i -lt 80 -and -not $game; $i++) {
            Start-Sleep -Milliseconds 500
            $game = Get-Process battlegrounds* -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$g\*" -and $_.MainWindowHandle -ne 0 } | Select-Object -First 1
            $other = Get-Windows | Where-Object { $_.Current.Name -ne 'SWGB Modern' } | Select-Object -First 1
            if ($other) { throw "the launcher asks or reports: $((Get-Texts $other) -join ' | ')" }
        }
        if (-not $game) { throw "no game window after 40 s: $g" }
        Start-Sleep 3; if ($game.HasExited) { throw "the game ended by itself: $g" }
        Write-Output "ok    PLAY: $($game.ProcessName)"
        Stop-Process -Id $game.Id -Force; [void]$game.WaitForExit(5000)
    }
    [void]$p.CloseMainWindow(); if (-not $p.WaitForExit(15000)) { throw 'the launcher did not close' }
    $kept = Get-Content "$settings\launcher.json" -Raw | ConvertFrom-Json
    if ($kept.GameDir -ne $Games[-1]) { throw "the last installation is not remembered: $($kept.GameDir)" }
    $after = if (Test-Path $own) { (Get-FileHash $own).Hash }
    if ($after -ne $before) { throw "the player's own settings were changed" }
    Write-Output 'ok    the choice is remembered, the player''s settings are untouched'; exit 0
} catch { Write-Output "FAIL  $_"; if ($main) { try { Save-Picture 'failed' } catch { } }; exit 1 }
finally { if (-not $p.HasExited) { $p.Kill() }; Remove-Item -Recurse -Force $settings }
