# Packages a standalone, ready-to-play client archive (output\Milly_Coop.zip)
# for sharing — without local saves, builds, or settings.
# Launches directly into the main menu via Milly.exe (with first-run onboarding on first open).
# With -KeyFile, the package is also signed for the self-updater (paket\manifest.txt + .sig).
param(
    [string]$DefaultServer = '',
    [int]$DefaultPort = 27015,
    [string]$KeyFile = '',
    [UInt64]$BuildNumber = 0,
    [string]$Version = '',
    [string]$OutputDir = '',
    [string]$ZipPath = ''
)

$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

$launcherExe = Join-Path $root 'build\release\start\Milly.exe'
if (-not (Test-Path $launcherExe)) {
    $launcherExe = Join-Path $root 'Milly.exe'
}
if (-not (Test-Path $launcherExe)) {
    throw 'Milly.exe is missing. Please run tools\build.bat first.'
}
$toolExe = Join-Path $root 'build\release\bin\milly.exe'

$packageDir = if ($OutputDir -ne '') { $OutputDir } else { Join-Path $root 'output\Milly_Coop' }
$zipOut = if ($ZipPath -ne '') { $ZipPath } else { Join-Path $root 'output\Milly_Coop.zip' }
if (Test-Path $packageDir) { Remove-Item -Recurse -Force $packageDir }
if (Test-Path $zipOut) { Remove-Item -Force $zipOut }

New-Item -ItemType Directory -Force $packageDir | Out-Null
Copy-Item $launcherExe (Join-Path $packageDir 'Milly.exe')

# Bundle MSVC runtime DLLs so the game starts immediately on any Windows 10/11 PC.
foreach ($dll in @('msvcp140.dll', 'vcruntime140.dll', 'vcruntime140_1.dll')) {
    $src = Join-Path $env:SystemRoot "System32\$dll"
    if (Test-Path $src) { Copy-Item $src (Join-Path $packageDir $dll) }
}

Copy-Item -Recurse (Join-Path $root 'config') (Join-Path $packageDir 'config')
Copy-Item -Recurse (Join-Path $root 'assets') (Join-Path $packageDir 'assets')

# Self-updater source (paket\quelle.toml, only when a server is configured).
# Do not bundle settings.toml so the first-run onboarding step appears automatically.
if ($DefaultServer -ne '') {
    $pkgMeta = Join-Path $packageDir 'paket'
    New-Item -ItemType Directory -Force $pkgMeta | Out-Null
    @"
# Server for automatic updates (queried when Milly.exe starts).
server = "$DefaultServer"
port = $DefaultPort
"@ | Set-Content -Encoding UTF8 (Join-Path $pkgMeta 'quelle.toml')
}

$coopHint = if ($DefaultServer -ne '') {
    "   For co-op, Official Server ($DefaultServer`:$DefaultPort) is selected by default; switch to Self-Hosted in the Co-op dropdown for your own server."
} else {
    "   For co-op, Official Server is selected by default; switch to Self-Hosted in the Co-op dropdown for your own server (see docs/SELF_HOSTING.md)."
}

@"
Milly
=====

How to start:
1. Extract this entire folder or install via Milly_Setup.exe (do not launch directly from inside a ZIP!).
2. Double-click "Milly.exe".
   (If Windows SmartScreen warns: "More info" -> "Run anyway".)
3. On first launch, configure mouse sensitivity, FOV, and your player name.
4. In the main menu under "PLAY", choose Solo (Waves), Join Co-op, Shooting Range, or Sandbox.
$coopHint

Automatic updates:
If an update server is configured in paket\quelle.toml, Milly.exe checks for a new version at startup.
Your save data, builds, and settings are always preserved. (Esc skips an update.)

In-game controls (rebindable in Settings):
- WASD: Move | Shift: Sprint / Hold Breath | Space: Jump & Mantle | Ctrl: Crouch / Slide
- Left Click: Fire | Right Click: Aim | R: Reload | V: Fire Mode | X: Underbarrel | 1/2/Scroll: Switch Weapon
- E: Insert Armor Plate OR hold (3s) to revive a downed teammate
- F: Melee | G: Frag Grenade | Q: Flashbang or Smoke | I: Inspect Weapon | Tab: Scoreboard
- B: Workbench (in lobby and before Wave 1) | F1: Settings | F12: Screenshot | Esc: Pause Menu

Tip for lower-end GPUs:
In Settings -> Display, set the Graphics preset to "Medium" or "Low".
"@ | Set-Content -Encoding UTF8 (Join-Path $packageDir 'README.txt')

if ($KeyFile -ne '') {
    if (-not (Test-Path $toolExe)) {
        throw 'build\release\bin\milly.exe is missing (needed for signing). Please run tools\build.bat first.'
    }
    if ($BuildNumber -eq 0) { $BuildNumber = [UInt64](Get-Date -Format 'yyyyMMddHHmm') }
    if ($Version -eq '') { $Version = Get-Date -Format 'yyyy-MM-dd HH:mm' }
    & $toolExe --update-package $packageDir --update-key $KeyFile --update-build $BuildNumber --update-version $Version
    if ($LASTEXITCODE -ne 0) { throw "Package signing failed (exit code $LASTEXITCODE)." }
}

$zipDir = Split-Path -Parent $zipOut
if ($zipDir -ne '' -and -not (Test-Path $zipDir)) { New-Item -ItemType Directory -Force $zipDir | Out-Null }
Compress-Archive -Path (Join-Path $packageDir '*') -DestinationPath $zipOut -CompressionLevel Optimal
$sizeMB = [math]::Round((Get-Item $zipOut).Length / 1MB, 2)
Write-Host "DONE: $zipOut ($sizeMB MB)"
