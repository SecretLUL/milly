# Minimal interactive release TUI for release.bat (when started without arguments).
# Three modes only:
#   1. FAST       - Windows build + quick smoke tests (~5s) + server deploy + public GitHub release
#   2. SAFE       - Windows build + ALL Windows & Linux tests + server deploy + public GitHub release
#   3. BUILD ONLY - Local Windows build only (no server deploy, no commit, no push)
#
# All releases launched through this menu are always public GitHub releases (--version vX.Y.Z).
# Keep this file pure ASCII (Windows PowerShell 5.1 misreads UTF-8 without BOM).
#
# Parameters for automated testing only:
#   -ReleaseSkript <path>    Mock target script instead of tools\release.ps1
#   -BauSkript <path>        Mock build script instead of tools\build.bat
#   -TestTasten "a|b|c"      Simulated key sequence instead of real keyboard input
#   -BranchOverride <name>   Override detected git branch for branch-guard tests

param(
    [string]$ReleaseSkript = '',
    [string]$BauSkript = '',
    [string]$TestTasten = '',
    [string]$BranchOverride = ''
)

$ErrorActionPreference = 'Stop'
try { [Console]::OutputEncoding = [System.Text.Encoding]::UTF8 } catch {}

$rootDir = Split-Path -Parent $PSScriptRoot
if ($ReleaseSkript -eq '') { $ReleaseSkript = Join-Path $PSScriptRoot 'release.ps1' }
if ($BauSkript -eq '') { $BauSkript = Join-Path $PSScriptRoot 'build.bat' }

$testMode = ($TestTasten -ne '')
$keyQueue = New-Object System.Collections.Generic.Queue[string]
if ($testMode) {
    foreach ($k in $TestTasten.Split('|')) { $keyQueue.Enqueue($k) }
}

# Non-interactive invocation (scripts/agents/redirected stdin): fall back to release.ps1 directly.
$noKeyboard = $false
try { $noKeyboard = [Console]::IsInputRedirected } catch { $noKeyboard = $true }
if (-not $testMode -and ($noKeyboard -or -not [Environment]::UserInteractive)) {
    & $ReleaseSkript
    exit $LASTEXITCODE
}

# --- Input & screen helpers --------------------------------------------------
function Read-MenuKey {
    if ($script:testMode) {
        if ($script:keyQueue.Count -eq 0) {
            Write-Host 'TEST: Key sequence exhausted, nothing was started.'
            exit 3
        }
        return $script:keyQueue.Dequeue()
    }
    return [Console]::ReadKey($true).Key.ToString()
}

function Read-MenuText([string]$prompt) {
    if ($script:testMode) {
        if ($script:keyQueue.Count -eq 0) {
            Write-Host 'TEST: Key sequence exhausted, nothing was started.'
            exit 3
        }
        $entry = $script:keyQueue.Dequeue()
        if ($entry.StartsWith('Text:')) { return $entry.Substring(5) }
        return ''
    }
    return (Read-Host $prompt)
}

function Clear-Screen {
    if ($script:testMode) { Write-Host '----------------------------------------'; return }
    try { [Console]::Clear() } catch {}
}

# --- Repository status (read-only, no git fetch) -----------------------------
function Parse-SemVer([string]$tag) {
    if ($tag -match '^v?(\d+)\.(\d+)(?:\.(\d+))?$') {
        $patch = 0
        if ($Matches[3]) { $patch = [int]$Matches[3] }
        return New-Object System.Version ([int]$Matches[1]), ([int]$Matches[2]), $patch
    }
    return $null
}

$info = @{
    Branch        = '?'
    Changed       = 0
    Ahead         = '?'
    LatestVersion = ''
    LatestSemVer  = $null
    Protocol      = '?'
    Patch         = 'v1.0.0'
    Minor         = ''
    Major         = ''
}

Push-Location $rootDir
$ErrorActionPreference = 'Continue'
try {
    $b = & git branch --show-current 2>$null
    if ($LASTEXITCODE -eq 0 -and $b) { $info.Branch = ([string]$b).Trim() }

    $st = @(& git status --porcelain=v1 2>$null)
    if ($LASTEXITCODE -eq 0) { $info.Changed = $st.Count }

    $ahead = & git rev-list --count 'origin/main..HEAD' 2>$null
    if ($LASTEXITCODE -eq 0 -and $ahead) { $info.Ahead = ([string]$ahead).Trim() }

    $highest = $null
    foreach ($t in @(& git tag --list 'v*' 2>$null)) {
        $ver = Parse-SemVer ([string]$t)
        if ($null -ne $ver -and ($null -eq $highest -or $ver -gt $highest)) {
            $highest = $ver
            $info.LatestVersion = [string]$t
        }
    }
    if ($null -ne $highest) {
        $info.LatestSemVer = $highest
        $info.Patch = "v$($highest.Major).$($highest.Minor).$($highest.Build + 1)"
        $info.Minor = "v$($highest.Major).$($highest.Minor + 1).0"
        $info.Major = "v$($highest.Major + 1).0.0"
    }

    $netHeader = Join-Path $rootDir 'core\net.h'
    if (Test-Path $netHeader) {
        $content = Get-Content -Raw -Encoding UTF8 $netHeader
        if ($content -match 'NET_PROTOCOL_VERSION\s*=\s*(\d+)') { $info.Protocol = "v$($Matches[1])" }
    }
} catch {
} finally {
    Pop-Location
    $ErrorActionPreference = 'Stop'
}

if ($BranchOverride -ne '') {
    $info.Branch = $BranchOverride
}

# --- Main menu rendering -----------------------------------------------------
$modes = @(
    @{ Id = 'FAST';  Label = '[1] FAST        Bauen + Smoke-Tests (~5s) + Server + GitHub-Release' },
    @{ Id = 'SAFE';  Label = '[2] SAFE        Bauen + ALLE Tests (Win + Linux) + Server + GitHub-Release' },
    @{ Id = 'BUILD'; Label = '[3] BUILD ONLY  Nur lokal fuer Windows bauen (nichts geht live)' }
)

function Show-MainMenu([int]$cursor, [string]$errorMsg) {
    Clear-Screen
    $latest = if ($info.LatestVersion -ne '') { $info.LatestVersion } else { 'keine' }
    Write-Host '=== Milly Release ===' -ForegroundColor Cyan
    Write-Host "Branch: $($info.Branch)  |  Geaendert: $($info.Changed)  |  Ungepusht: $($info.Ahead)"
    Write-Host "Protokoll: $($info.Protocol)  |  Letzte Version: $latest"
    Write-Host ''

    for ($i = 0; $i -lt $modes.Count; $i++) {
        $label = $modes[$i].Label
        $blocked = ($info.Branch -ne 'main' -and $modes[$i].Id -ne 'BUILD')
        if ($i -eq $cursor) {
            if ($blocked) {
                Write-Host " > $label" -ForegroundColor DarkRed -BackgroundColor Gray
            } else {
                Write-Host " > $label" -ForegroundColor Black -BackgroundColor Gray
            }
        } else {
            if ($blocked) {
                Write-Host "   $label" -ForegroundColor DarkGray
            } else {
                Write-Host "   $label"
            }
        }
    }

    Write-Host ''
    if ($info.Branch -ne 'main') {
        Write-Host "! Du bist auf Branch '$($info.Branch)'. FAST und SAFE gehen nur auf 'main' (BUILD ONLY geht immer)." -ForegroundColor Red
    }
    if ($errorMsg -ne '') {
        Write-Host "! $errorMsg" -ForegroundColor Red
    }
    Write-Host 'Pfeile + Enter  oder  1 / 2 / 3  |  Esc / Q = Abbrechen' -ForegroundColor DarkGray
}

# --- Version picker (every release is always public) -------------------------
function Validate-ReleaseVersion([string]$raw) {
    $v = $raw.Trim().ToLowerInvariant()
    if ($v -match '^\d') { $v = "v$v" }
    if ($v -notmatch '^v\d+\.\d+\.\d+$') {
        return @{ Ok = $false; Version = ''; Error = "Ungueltige Version '$raw'. Erwartet: drei Zahlen, z. B. $($info.Patch)." }
    }
    $parsed = Parse-SemVer $v
    if ($null -ne $info.LatestSemVer -and $parsed -le $info.LatestSemVer) {
        return @{ Ok = $false; Version = ''; Error = "Version $v ist nicht hoeher als $($info.LatestVersion)." }
    }
    return @{ Ok = $true; Version = $v; Error = '' }
}

function Pick-PublicVersion([string]$modeId) {
    $options = New-Object System.Collections.Generic.List[hashtable]
    if ($null -ne $info.LatestSemVer) {
        $options.Add(@{ Kind = 'preset'; Version = $info.Patch; Label = "[1] $($info.Patch)   Patch  (Fehlerbehebungen / kleine Updates)" })
        $options.Add(@{ Kind = 'preset'; Version = $info.Minor; Label = "[2] $($info.Minor)   Minor  (neue Inhalte / Protokoll-Wechsel)" })
        $options.Add(@{ Kind = 'preset'; Version = $info.Major; Label = "[3] $($info.Major)   Major  (grosses Release)" })
        $options.Add(@{ Kind = 'custom'; Version = '';          Label = '[4] Eigene Version eingeben' })
    } else {
        $options.Add(@{ Kind = 'preset'; Version = 'v1.0.0'; Label = '[1] v1.0.0   Erste Version' })
        $options.Add(@{ Kind = 'custom'; Version = '';       Label = '[2] Eigene Version eingeben' })
    }

    $cursor = 0
    $errorMsg = ''
    while ($true) {
        Clear-Screen
        $latest = if ($info.LatestVersion -ne '') { $info.LatestVersion } else { 'keine' }
        Write-Host "=== Version waehlen ($modeId - Public Release) ===" -ForegroundColor Cyan
        Write-Host "Letzte Version: $latest  |  Protokoll: $($info.Protocol)"
        Write-Host ''
        for ($i = 0; $i -lt $options.Count; $i++) {
            $label = $options[$i].Label
            if ($i -eq $cursor) {
                Write-Host " > $label" -ForegroundColor Black -BackgroundColor Gray
            } else {
                Write-Host "   $label"
            }
        }
        Write-Host ''
        if ($errorMsg -ne '') {
            Write-Host "! $errorMsg" -ForegroundColor Red
            Write-Host ''
        }
        Write-Host "Pfeile + Enter  oder  1-$($options.Count)  |  Esc / B = Zurueck  |  Q = Abbrechen" -ForegroundColor DarkGray

        $key = Read-MenuKey
        $errorMsg = ''

        if ($key -eq 'Q') {
            Write-Host 'Abgebrochen. Es wurde nichts gestartet.'
            exit 0
        }
        if ($key -eq 'Escape' -or $key -eq 'B') { return '' }
        if ($key -eq 'UpArrow')   { $cursor = ($cursor - 1 + $options.Count) % $options.Count; continue }
        if ($key -eq 'DownArrow') { $cursor = ($cursor + 1) % $options.Count; continue }

        $pickedIndex = -1
        if ($key -eq 'Enter' -or $key -eq 'Spacebar') {
            $pickedIndex = $cursor
        } elseif ($key -match '^(?:D|NumPad)?([1-9])$') {
            $num = [int]$Matches[1]
            if ($num -ge 1 -and $num -le $options.Count) {
                $pickedIndex = $num - 1
            }
        }

        if ($pickedIndex -lt 0) { continue }
        $choice = $options[$pickedIndex]
        if ($choice.Kind -eq 'preset') {
            return $choice.Version
        }

        Write-Host ''
        $raw = [string](Read-MenuText "Eigene Version (z. B. $($info.Patch), leer = abbrechen)")
        if ($raw.Trim() -eq '') { continue }
        $check = Validate-ReleaseVersion $raw
        if ($check.Ok) {
            return $check.Version
        }
        $errorMsg = $check.Error
    }
}

# --- Confirmation screen -----------------------------------------------------
function Confirm-Release([string]$modeId, [string]$versionTag, [string[]]$argList) {
    Clear-Screen
    Write-Host '=== Bitte pruefen ===' -ForegroundColor Cyan
    Write-Host ''
    if ($modeId -eq 'SAFE') {
        Write-Host '  Modus:   SAFE (Windows-Bau + ALLE Windows- & Linux-Tests)' -ForegroundColor Yellow
    } else {
        Write-Host '  Modus:   FAST (Windows-Bau + schnelle Smoke-Tests ~5s)'
    }
    Write-Host "  Version: $versionTag (oeffentliches GitHub-Release + Installer + Docker)" -ForegroundColor Yellow
    Write-Host '  Ziel:    Server-Deploy + GitHub-Push (origin/main)'
    Write-Host ''
    $cmdPreview = @($argList | ForEach-Object { if ($_ -match '\s') { "`"$_`"" } else { $_ } }) -join ' '
    Write-Host "Befehl: release.bat $cmdPreview" -ForegroundColor Gray
    Write-Host ''
    Write-Host 'Wirklich starten?  J = starten   jede andere Taste = zurueck' -ForegroundColor Green
    $k = Read-MenuKey
    return ($k -eq 'J' -or $k -eq 'Y')
}

# --- Main loop ---------------------------------------------------------------
$mainCursor = 0
$mainError = ''

while ($true) {
    Show-MainMenu $mainCursor $mainError
    $key = Read-MenuKey
    $mainError = ''

    if ($key -eq 'Escape' -or $key -eq 'Q') {
        Write-Host 'Abgebrochen. Es wurde nichts gestartet.'
        exit 0
    }
    if ($key -eq 'UpArrow')   { $mainCursor = ($mainCursor - 1 + $modes.Count) % $modes.Count; continue }
    if ($key -eq 'DownArrow') { $mainCursor = ($mainCursor + 1) % $modes.Count; continue }

    $selectedMode = ''
    if ($key -eq 'Enter' -or $key -eq 'Spacebar') {
        $selectedMode = $modes[$mainCursor].Id
    } elseif ($key -eq 'D1' -or $key -eq 'NumPad1' -or $key -eq '1') {
        $mainCursor = 0
        $selectedMode = 'FAST'
    } elseif ($key -eq 'D2' -or $key -eq 'NumPad2' -or $key -eq '2') {
        $mainCursor = 1
        $selectedMode = 'SAFE'
    } elseif ($key -eq 'D3' -or $key -eq 'NumPad3' -or $key -eq '3') {
        $mainCursor = 2
        $selectedMode = 'BUILD'
    }

    if ($selectedMode -eq '') { continue }

    if ($selectedMode -eq 'BUILD') {
        Clear-Screen
        Write-Host '=== BUILD ONLY (lokal fuer Windows, nichts geht live) ===' -ForegroundColor Cyan
        & $BauSkript release --no-linux --no-nas
        exit $LASTEXITCODE
    }

    if ($info.Branch -ne 'main') {
        $mainError = "Bitte zuerst auf 'main' wechseln, bevor du ein Release startest."
        continue
    }

    $chosenVersion = Pick-PublicVersion $selectedMode
    if ($chosenVersion -eq '') { continue }

    $argList = New-Object System.Collections.Generic.List[string]
    if ($selectedMode -eq 'SAFE') {
        $argList.Add('--full-tests')
    }
    $argList.Add('--version')
    $argList.Add($chosenVersion)

    $argArray = $argList.ToArray()
    if (Confirm-Release $selectedMode $chosenVersion $argArray) {
        Clear-Screen
        & $ReleaseSkript @argArray
        exit $LASTEXITCODE
    }
}
