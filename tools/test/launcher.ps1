# Starts the finished launcher, opens every tab, takes a picture of each and closes it.
# usage: launcher.ps1 <SWGBModern.exe> <folder for the pictures>
# Only on GitHub: on a player's PC the launcher would find the real game and save
# its settings there when it closes.
param([Parameter(Mandatory)] [string] $Exe, [Parameter(Mandatory)] [string] $Pictures)
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true') { Write-Output 'Runs only on GitHub, see the top of this file.'; exit 2 }
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes, System.Drawing
$A = [Windows.Automation.AutomationElement]
$all = [Windows.Automation.TreeScope]::Descendants
$project = Join-Path $PSScriptRoot '../../src/launcher'
$tabs = ([xml](Get-Content "$project/MainWindow.axaml" -Raw)).SelectNodes("//*[local-name()='TabItem']/@Header").Value
$version = 'v' + (([xml](Get-Content "$project/SWGBModern.csproj" -Raw)).SelectSingleNode('//Version').InnerText)
New-Item -ItemType Directory -Force $Pictures | Out-Null
$p = Start-Process (Resolve-Path $Exe) -PassThru

function Get-Windows {
    $mine = [Windows.Automation.PropertyCondition]::new($A::ProcessIdProperty, $p.Id)
    $kind = [Windows.Automation.PropertyCondition]::new($A::ControlTypeProperty, [Windows.Automation.ControlType]::Window)
    $A::RootElement.FindAll($all, [Windows.Automation.AndCondition]::new($mine, $kind))
}
function Save-Picture($name) {
    $r = $main.Current.BoundingRectangle
    $b = [Drawing.Bitmap]::new([int]$r.Width, [int]$r.Height); $g = [Drawing.Graphics]::FromImage($b)
    $g.CopyFromScreen([int]$r.X, [int]$r.Y, 0, 0, $b.Size); $g.Dispose()
    $b.Save("$Pictures/$name.png")
    $colors = [Collections.Generic.HashSet[int]]::new()
    for ($y = 0; $y -lt $b.Height; $y += 3) { for ($x = 0; $x -lt $b.Width; $x += 3) { [void]$colors.Add($b.GetPixel($x, $y).ToArgb()) } }
    $b.Dispose(); $colors.Count
}
# an error message or a question is a window of its own
function Test-Launcher($where) {
    $p.Refresh(); if ($p.HasExited) { throw "The launcher ended at $where, code $($p.ExitCode)" }
    foreach ($w in Get-Windows) {
        if ($w.Current.Name -eq 'SWGB Modern') { continue }
        $text = ($w.FindAll($all, [Windows.Automation.Condition]::TrueCondition) | ForEach-Object { $_.Current.Name }) -join ' | '
        if ($w.Current.Name -eq 'Update available') {         # a build older than the newest release asks this
            $w.GetCurrentPattern([Windows.Automation.WindowPattern]::Pattern).Close(); Write-Output 'closed the question about an update'; continue
        }
        [void](Save-Picture 'error'); throw "Window '$($w.Current.Name)' at ${where}: $text"
    }
}

try {
    for ($i = 0; $i -lt 120 -and -not $main; $i++) {
        Start-Sleep -Milliseconds 500; if ($p.HasExited) { throw "The launcher ended at the start, code $($p.ExitCode)" }
        $main = Get-Windows | Where-Object { $_.Current.Name -eq 'SWGB Modern' } | Select-Object -First 1
    }
    if (-not $main) { throw 'No window after a minute' }
    Start-Sleep 5; Test-Launcher 'the start'                  # time for the update check
    $texts = $main.FindAll($all, [Windows.Automation.Condition]::TrueCondition) | ForEach-Object { $_.Current.Name }
    if ($version -notin $texts) { throw "The window does not show $version" }
    foreach ($t in $tabs) {
        $c = [Windows.Automation.AndCondition]::new([Windows.Automation.PropertyCondition]::new($A::NameProperty, $t),
             [Windows.Automation.PropertyCondition]::new($A::ControlTypeProperty, [Windows.Automation.ControlType]::TabItem))
        $tab = $main.FindFirst($all, $c); if (-not $tab) { throw "No tab $t" }
        $tab.GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
        Start-Sleep -Milliseconds 700; Test-Launcher "tab $t"
        $colors = Save-Picture $t; if ($colors -lt 20) { throw "Tab $t is blank, $colors colors" }
        Write-Output "ok    $t ($colors colors)"
    }
    [void]$p.CloseMainWindow()
    if (-not $p.WaitForExit(20000)) { throw 'The launcher did not close' }
    if ($p.ExitCode) { throw "The launcher closed with code $($p.ExitCode)" }
    Write-Output "ok    launcher ${version}: $($tabs.Count) tabs, closed normally"
} catch { Write-Output "FAIL  $_"; exit 1 }
finally { if (-not $p.HasExited) { $p.Kill() } }
