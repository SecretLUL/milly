# Tests the 4-view workbench with REAL desktop inputs: launches the game in fullscreen
# and dispatches keyboard and mouse events just as real hardware input would.
#
# Flow:
#   Run 1: Shooting Range -> B (Loadout) -> MODIFY primary (muzzle silencer, underbarrel
#          grenade launcher, optic red dot) -> back to Loadout -> smoke grenade -> MODIFY
#          secondary pistol (muzzle silencer) -> back to Loadout -> BACK [ESC] (close) -> fire,
#          toggle X + fire grenade, X, key 2 (pistol), fire, mouse wheel, Esc.
#          Verifies effective loadout, recording build_change, builds.toml persistence,
#          and deterministic replay checksum.
#   Run 2: Reloads last loadout automatically -> B -> switch to Test Map -> fire -> Esc.
#   Run 3: Progress save (Player level 4, Assault Rifle weapon level 4) -> verifies locked
#          parts (scope_8x, smoke) cannot be equipped while unlocked holo + perk
#          (sprint_reflex) work; real save files remain untouched.
#
# WARNING: Do not touch mouse or keyboard during the run (~35 seconds).
# Usage (from repository root):
#   powershell -ExecutionPolicy Bypass -File tools\workbench_inputs_check.ps1

$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
$milly = Join-Path $root 'build\release\bin\milly.exe'
$out = Join-Path $root 'output\workbench_inputs'
if (-not (Test-Path $milly)) { Write-Host 'ERROR: Game is not built (build\release\bin\milly.exe missing).'; exit 2 }
if (Test-Path $out) { Remove-Item -Recurse -Force $out }
New-Item -ItemType Directory -Force $out | Out-Null

Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class WinInput {
    public static void MouseWheel(int steps) { mouse_event(0x0800, 0, 0, (uint)(120 * steps), UIntPtr.Zero); }
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, uint dx, uint dy, uint data, UIntPtr extra);
    [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
    [DllImport("user32.dll")] public static extern int GetSystemMetrics(int index);
    public static void Key(byte vk, int ms) { keybd_event(vk, 0, 0, UIntPtr.Zero); System.Threading.Thread.Sleep(ms); keybd_event(vk, 0, 2, UIntPtr.Zero); }
    public static void Click(int ms) { mouse_event(2, 0, 0, 0, UIntPtr.Zero); System.Threading.Thread.Sleep(ms); mouse_event(4, 0, 0, 0, UIntPtr.Zero); }
    public static void ClickAt(int x, int y) { SetCursorPos(x, y); System.Threading.Thread.Sleep(150); Click(60); System.Threading.Thread.Sleep(250); }
}
'@

# Bring the game window to the foreground and verify focus so no synthetic inputs leak to other windows.
function FocusGameWindow($proc) {
    for ($attempt = 0; $attempt -lt 20; $attempt++) {
        $proc.Refresh()
        $hwnd = $proc.MainWindowHandle
        if ($hwnd -ne [IntPtr]::Zero) {
            if ([WinInput]::GetForegroundWindow() -eq $hwnd) { return $true }
            if ($attempt -gt 0) { [WinInput]::Key(0x12, 30) } # Alt allows foreground switch
            [WinInput]::SetForegroundWindow($hwnd) | Out-Null
        }
        Start-Sleep -Milliseconds 300
    }
    return ([WinInput]::GetForegroundWindow() -eq $proc.MainWindowHandle)
}

$screenW = [WinInput]::GetSystemMetrics(0)
$screenH = [WinInput]::GetSystemMetrics(1)

# --- 1. Run 1: Shooting Range, bare loadout, isolated builds & settings --------
$builds = Join-Path $out 'builds.toml'
$settings = Join-Path $out 'settings.toml'
$regionsFile = Join-Path $out 'workbench_regions.txt'
$args1 = @('--scene', 'range', '--esc-quits', '--fullscreen', '--mute', '--record', '--build', '-', '--builds', "`"$builds`"",
           '--settings', "`"$settings`"", '--output', "`"$out`"", '--duration', '40', '--test-workbench-regions')
$game1 = Start-Process -FilePath $milly -ArgumentList $args1 -PassThru -WorkingDirectory $root
Start-Sleep -Milliseconds 3500
if (-not (FocusGameWindow $game1)) {
    Write-Host 'ERROR: Could not focus game window for Run 1. No inputs were sent.'
    if (-not $game1.HasExited) { $game1.Kill() }
    exit 2
}
Start-Sleep -Milliseconds 800

$clicked = New-Object System.Collections.Generic.List[string]
function ClickRegion([string]$name) {
    Start-Sleep -Milliseconds 350 # allow the game to flush updated workbench_regions.txt
    if (-not (Test-Path $regionsFile)) { return }
    foreach ($line in (Get-Content $regionsFile)) {
        if ($line -match "^$([regex]::Escape($name)) (\d+) (\d+)$") {
            [WinInput]::ClickAt([int]$Matches[1], [int]$Matches[2])
            $script:clicked.Add($name)
            return
        }
    }
}

# --- 2. Open 4-view workbench and customize primary, tactical, and secondary ---
[WinInput]::Key(0x42, 60) # B -> Loadout Dashboard
Start-Sleep -Milliseconds 700

ClickRegion 'primaer_umbauen'       # Enter Modify view for primary (assault_rifle)
ClickRegion 'slot_muzzle'           # Open Muzzle popover
ClickRegion 'teil_silencer'         # Equip Silencer
ClickRegion 'slot_underbarrel'      # Open Underbarrel popover
ClickRegion 'teil_grenade_launcher' # Equip Underbarrel Grenade Launcher
ClickRegion 'punkt_optic'           # Open Optic popover
ClickRegion 'teil_red_dot'          # Equip Red Dot
ClickRegion 'zurueck_loadout'       # Return to Loadout Dashboard
ClickRegion 'slot_tactical'         # Open tactical picker
ClickRegion 'smoke'                 # Select Smoke tactical grenade
ClickRegion 'pistole_umbauen'       # Enter Modify view for secondary (pistol)
ClickRegion 'slot_muzzle'           # Open Muzzle popover
ClickRegion 'teil_silencer'         # Equip Silencer on pistol
ClickRegion 'zurueck_loadout'       # Return to Loadout Dashboard (auto-saved to current & slot_1)

ClickRegion 'weiter'                # BACK [ESC] -> back to Shooting Range
Start-Sleep -Milliseconds 900

# --- 3. In-game actions: fire rifle, toggle X + fire grenade, swap to pistol, wheel ---
[WinInput]::Click(200)
Start-Sleep -Milliseconds 500
[WinInput]::Key(0x58, 60) # X: underbarrel grenade launcher
Start-Sleep -Milliseconds 700
[WinInput]::Click(60)     # fire launcher grenade
Start-Sleep -Milliseconds 2500
[WinInput]::Key(0x58, 60) # X: back to rifle
Start-Sleep -Milliseconds 500
[WinInput]::Key(0x32, 60) # Key 2: pistol
Start-Sleep -Milliseconds 700
[WinInput]::Click(60)     # fire pistol
Start-Sleep -Milliseconds 400
[WinInput]::MouseWheel(1) # mouse wheel: cycle back
Start-Sleep -Milliseconds 900
[WinInput]::Key(0x1B, 60) # Esc
$null = $game1.WaitForExit(15000)
if (-not $game1.HasExited) { $game1.Kill() }

# --- 3b. Run 2: Persistence & switch to Test Map from Loadout Dashboard -------
$out2 = Join-Path $out 'run2'
$regionsFile = Join-Path $out2 'workbench_regions.txt'
$args2 = @('--scene', 'range', '--esc-quits', '--fullscreen', '--mute', '--record', '--builds', "`"$builds`"",
           '--settings', "`"$settings`"", '--output', "`"$out2`"", '--duration', '40', '--test-workbench-regions')
$game2 = Start-Process -FilePath $milly -ArgumentList $args2 -PassThru -WorkingDirectory $root
Start-Sleep -Milliseconds 3500
if (-not (FocusGameWindow $game2)) {
    Write-Host 'ERROR: Could not focus game window for Run 2. No inputs were sent.'
    if (-not $game2.HasExited) { $game2.Kill() }
    exit 2
}
Start-Sleep -Milliseconds 800
[WinInput]::Key(0x42, 60) # B -> Loadout Dashboard
Start-Sleep -Milliseconds 700
$before2 = $clicked.Count
ClickRegion 'zur_testmap' # Switch to Test Map
$testmapClicked = ($clicked.Count -eq $before2 + 1)
Start-Sleep -Milliseconds 1200
[WinInput]::Click(250)    # fire on Test Map
Start-Sleep -Milliseconds 800
[WinInput]::Key(0x1B, 60) # Esc
$null = $game2.WaitForExit(15000)
if (-not $game2.HasExited) { $game2.Kill() }

# --- 3c. Run 3: Progress locks & perks (Player Lv 4, Assault Rifle Lv 4) ------
$out3 = Join-Path $out 'run3'
New-Item -ItemType Directory -Force $out3 | Out-Null
$save3 = Join-Path $out3 'save.toml'
@'
version = 1
player_xp = 25000
seed = 4242

[weapons.assault_rifle]
xp = 14000
kills = 130
camos = []
'@ | Set-Content -Encoding UTF8 $save3
$hashBefore3 = (Get-FileHash $save3).Hash
$regionsFile = Join-Path $out3 'workbench_regions.txt'
$args3 = @('--scene', 'range', '--esc-quits', '--fullscreen', '--mute', '--record', '--build', '-',
           '--builds', "`"$(Join-Path $out3 'builds.toml')`"", '--save', "`"$save3`"", '--today', '2026-11-21',
           '--settings', "`"$settings`"", '--output', "`"$out3`"", '--duration', '40', '--test-workbench-regions')
$game3 = Start-Process -FilePath $milly -ArgumentList $args3 -PassThru -WorkingDirectory $root
Start-Sleep -Milliseconds 3500
if (-not (FocusGameWindow $game3)) {
    Write-Host 'ERROR: Could not focus game window for Run 3. No inputs were sent.'
    if (-not $game3.HasExited) { $game3.Kill() }
    exit 2
}
Start-Sleep -Milliseconds 800
[WinInput]::Key(0x42, 60) # B -> Loadout Dashboard
Start-Sleep -Milliseconds 700
$before3 = $clicked.Count
ClickRegion 'primaer_umbauen'
ClickRegion 'slot_optic'
ClickRegion 'teil_scope_8x'         # locked (weapon level 16): must be ignored
ClickRegion 'teil_holo'             # unlocked (weapon level 4)
ClickRegion 'zurueck_loadout'
ClickRegion 'slot_tactical'         # open tactical picker
ClickRegion 'smoke'                 # locked (player level 11): must be ignored
ClickRegion 'auswahl_schliessen'    # close picker
ClickRegion 'perk_1'                # expand Perk Slot 1
ClickRegion 'perkwahl_sprint_reflex'
ClickRegion 'weiter'                # BACK [ESC] -> apply loadout
$clicks3 = $clicked.Count - $before3
Start-Sleep -Milliseconds 900
[WinInput]::Key(0x1B, 60) # Esc
$null = $game3.WaitForExit(15000)
if (-not $game3.HasExited) { $game3.Kill() }

# --- 4. Evaluate results -------------------------------------------------------
$passed = 0; $total = 0
$lines = New-Object System.Collections.Generic.List[string]
function Report([string]$name, [bool]$ok, [string]$detail) {
    $script:total++
    if ($ok) { $script:passed++ }
    $text = "$(if ($ok) { '[ OK ]' } else { '[FAIL]' }) $name"
    if ($detail) { $text += "  ->  $detail" }
    Write-Host $text
    $script:lines.Add($text)
}

$log1 = if (Test-Path (Join-Path $out 'protokoll.txt')) { Get-Content (Join-Path $out 'protokoll.txt') -Raw -Encoding UTF8 } else { '' }
$rec1 = Join-Path $out 'recording.txt'
$head1 = if (Test-Path $rec1) { (Get-Content $rec1 -TotalCount 12) -join "`n" } else { '' }
$expected1 = 'primary=assault_rifle;tactical=smoke;assault_rifle:optic=red_dot,muzzle=silencer,underbarrel=grenade_launcher;pistol:muzzle=silencer'

Report 'Key B opens workbench' ($log1 -match 'Workbench opened') ''
Report 'All 15 workbench regions found and clicked in Run 1' ($before2 -eq 15) (($clicked | Select-Object -First 15) -join ', ')
$newBuild1 = ''
if ($log1 -match 'New loadout from tick (\d+): (\S+)') { $newBuild1 = $Matches[2] }
Report '4-view workbench clicks produce expected loadout' ($newBuild1 -eq $expected1) "Loadout: $newBuild1"
Report 'Loadout change recorded in recording.txt' ($head1 -match "build_change \d+ $([regex]::Escape($expected1))") ''
$buildsRaw1 = if (Test-Path $builds) { Get-Content $builds -Raw } else { '' }
Report 'Loadout persisted as current and slot_1 in builds.toml' (($buildsRaw1 -match "current = `"$([regex]::Escape($expected1))`"") -and ($buildsRaw1 -match "slot_1 = `"$([regex]::Escape($expected1))`"")) ''

$shots1 = 0
if ($log1 -match 'Round: \d+ XP, \d+ kills, \d+ headshots, (\d+) shots') { $shots1 = [int]$Matches[1] }
Report 'In-game shots and underbarrel grenade (X) fired after closing workbench' ($shots1 -ge 3) "$shots1 shots"
# Bit 18 (262144) = key 2 (secondary), Bit 19 (524288) = mouse wheel weapon swap.
$key2 = $false; $wheel = $false
if (Test-Path $rec1) {
    foreach ($z in (Get-Content $rec1)) {
        if ($z -match '^(\d+) ') { $t = [uint32]$Matches[1]; if ($t -band 262144) { $key2 = $true }; if ($t -band 524288) { $wheel = $true } }
    }
}
Report 'Key 2 and mouse wheel recorded in input stream' ($key2 -and $wheel) "Key2: $key2, Wheel: $wheel"

$sumLive1 = ''
if ($log1 -match 'Core checksum: ([0-9a-f]{16})') { $sumLive1 = $Matches[1] }
$replay1 = & $milly --replay $rec1 --hidden --fast --mute --resolution 1280x720 --output (Join-Path $out 'replay1') 2>&1 | Out-String
$sumReplay1 = ''
if ($replay1 -match 'Core checksum: ([0-9a-f]{16})') { $sumReplay1 = $Matches[1] }
Report 'Run 1 replay matches live core checksum bit-identically' ($sumLive1 -ne '' -and $sumLive1 -eq $sumReplay1) "$sumLive1 / $sumReplay1"

# Run 2
$log2 = if (Test-Path (Join-Path $out2 'protokoll.txt')) { Get-Content (Join-Path $out2 'protokoll.txt') -Raw -Encoding UTF8 } else { '' }
Report 'Run 2 restores previous loadout on startup' ($log2 -match "Loadout: $([regex]::Escape($expected1))") ''
Report 'Test Map button switches scene with same loadout' ($testmapClicked -and ($log2 -match "Scene switch: game \(Loadout: $([regex]::Escape($expected1))\)")) ''
$rec2 = Join-Path $out2 'recording.txt'
$head2 = if (Test-Path $rec2) { (Get-Content $rec2 -TotalCount 8) -join "`n" } else { '' }
$sumLive2 = ''
if ($log2 -match 'Core checksum: ([0-9a-f]{16})') { $sumLive2 = $Matches[1] }
$replay2 = & $milly --replay $rec2 --hidden --fast --mute --resolution 1280x720 --output (Join-Path $out2 'replay2') 2>&1 | Out-String
$sumReplay2 = ''
if ($replay2 -match 'Core checksum: ([0-9a-f]{16})') { $sumReplay2 = $Matches[1] }
Report 'Run 2 recording uses game scene and replays deterministically' (($head2 -match 'scene game') -and $sumLive2 -ne '' -and $sumLive2 -eq $sumReplay2) "$sumLive2 / $sumReplay2"

# Run 3
$log3 = if (Test-Path (Join-Path $out3 'protokoll.txt')) { Get-Content (Join-Path $out3 'protokoll.txt') -Raw -Encoding UTF8 } else { '' }
$expected3 = 'primary=assault_rifle;perks=sprint_reflex;assault_rifle:optic=holo'
Report 'Run 3 loads test save (Player level 4)' ($log3 -match 'Progress: .*save\.toml, player level 4 \(25000 XP\)') ''
Report 'Run 3 found and clicked all 11 regions (parts, back, perk picker, close)' ($clicks3 -eq 11) (($clicked | Select-Object -Skip $before3) -join ', ')
$build3 = ''
if ($log3 -match 'New loadout from tick (\d+): (\S+)') { $build3 = $Matches[2] }
Report 'Locked parts stay blocked while unlocked holo and perk apply' ($build3 -eq $expected3) "Loadout: $build3"
$buildsRaw3 = if (Test-Path (Join-Path $out3 'builds.toml')) { Get-Content (Join-Path $out3 'builds.toml') -Raw } else { '' }
Report 'Run 3 loadout with perk saved in builds.toml' ($buildsRaw3 -match "current = `"$([regex]::Escape($expected3))`"") ''
$rec3 = Join-Path $out3 'recording.txt'
$head3 = if (Test-Path $rec3) { (Get-Content $rec3 -TotalCount 12) -join "`n" } else { '' }
Report 'Run 3 build change with perk recorded in recording.txt' ($head3 -match "build_change \d+ $([regex]::Escape($expected3))") ''
$saved3 = (Test-Path $save3) -and ((Get-Content $save3 -Raw) -match 'player_xp = 25000') -and ((Get-FileHash $save3).Hash -ne $hashBefore3)
Report 'Run 3 save written on exit (challenges drawn, XP unchanged)' $saved3 ''

$summary = "$passed of $total real-input workbench checks passed"
Write-Host ''
Write-Host $summary
(@("Milly - Workbench real-input checks - $(Get-Date -Format 'dd.MM.yyyy HH:mm:ss')", "Screen: $screenW x $screenH", '') + $lines + @('', $summary)) |
    Set-Content -Encoding UTF8 (Join-Path $out 'result.txt')
if ($passed -eq $total) { exit 0 } else { exit 1 }
