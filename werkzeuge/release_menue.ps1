# Einfaches Tastatur-Menue fuer release.bat (ohne Argumente gestartet).
# Hier werden nur die Optionen ausgewaehlt; die eigentliche Arbeit macht weiterhin
# werkzeuge\release.ps1. Vor dem Start wird die genaue Befehlszeile gezeigt und
# muss mit der Taste J bestaetigt werden.
#
# Bedienung: Pfeil hoch/runter = Zeile, Leertaste/Enter = umschalten bzw. Text eingeben,
#            Pfeil links/rechts = Test-Umfang, Esc oder Q = abbrechen (es passiert nichts).
#
# Die Datei bleibt bewusst reines ASCII (Windows PowerShell 5.1 liest UTF-8 ohne BOM falsch).
#
# Parameter nur fuer automatische Pruefungen:
#   -ReleaseSkript <pfad>   anderes Zielskript (Attrappe) statt werkzeuge\release.ps1
#   -BauSkript <pfad>       anderes Bau-Skript (Attrappe) statt werkzeuge\bauen.bat
#   -TestTasten "a|b|c"     Tastenfolge statt echter Tastatur, z. B. "DownArrow|Spacebar|Text:Hallo"

param(
    [string]$ReleaseSkript = '',
    [string]$BauSkript = '',
    [string]$TestTasten = ''
)

$ErrorActionPreference = 'Stop'
try { [Console]::OutputEncoding = [System.Text.Encoding]::UTF8 } catch {}

$wurzel = Split-Path -Parent $PSScriptRoot
if ($ReleaseSkript -eq '') { $ReleaseSkript = Join-Path $PSScriptRoot 'release.ps1' }
if ($BauSkript -eq '') { $BauSkript = Join-Path $PSScriptRoot 'bauen.bat' }

$testModus = ($TestTasten -ne '')
$tastenSchlange = New-Object System.Collections.Generic.Queue[string]
if ($testModus) {
    foreach ($t in $TestTasten.Split('|')) { $tastenSchlange.Enqueue($t) }
}

# Ohne echte Tastatur (Skript/Agent/Umleitung) kein Menue: wie bisher direkt release.ps1.
$ohneTastatur = $false
try { $ohneTastatur = [Console]::IsInputRedirected } catch { $ohneTastatur = $true }
if (-not $testModus -and ($ohneTastatur -or -not [Environment]::UserInteractive)) {
    & $ReleaseSkript
    exit $LASTEXITCODE
}

# --- Tastatur ---------------------------------------------------------------
function LiesTaste {
    if ($script:testModus) {
        if ($script:tastenSchlange.Count -eq 0) {
            Write-Host 'TEST: Tastenfolge zu Ende, es wurde nichts gestartet.'
            exit 3
        }
        return $script:tastenSchlange.Dequeue()
    }
    return [Console]::ReadKey($true).Key.ToString()
}

function LiesText([string]$frage) {
    if ($script:testModus) {
        if ($script:tastenSchlange.Count -eq 0) {
            Write-Host 'TEST: Tastenfolge zu Ende, es wurde nichts gestartet.'
            exit 3
        }
        $t = $script:tastenSchlange.Dequeue()
        if ($t.StartsWith('Text:')) { return $t.Substring(5) }
        return ''
    }
    return (Read-Host $frage)
}

function Leeren {
    if ($script:testModus) { Write-Host '----------------------------------------'; return }
    try { [Console]::Clear() } catch {}
}

# --- Stand des Projekts (nur lesen, kein git fetch) --------------------------
function VersionAusTag([string]$tag) {
    if ($tag -match '^v?(\d+)\.(\d+)(?:\.(\d+))?$') {
        $patch = 0
        if ($Matches[3]) { $patch = [int]$Matches[3] }
        return New-Object System.Version ([int]$Matches[1]), ([int]$Matches[2]), $patch
    }
    return $null
}

$info = @{ Branch = '?'; Geaendert = 0; Voraus = '?'; LetzteVersion = ''; Protokoll = '?'; Patch = ''; Minor = '' }
Push-Location $wurzel
# Git schreibt Hinweise auf den Fehlerkanal; die duerfen hier nichts abbrechen.
$ErrorActionPreference = 'Continue'
try {
    $b = & git branch --show-current 2>$null
    if ($LASTEXITCODE -eq 0 -and $b) { $info.Branch = ([string]$b).Trim() }
    $st = @(& git status --porcelain=v1 2>$null)
    if ($LASTEXITCODE -eq 0) { $info.Geaendert = $st.Count }
    $v = & git rev-list --count 'origin/main..HEAD' 2>$null
    if ($LASTEXITCODE -eq 0 -and $v) { $info.Voraus = ([string]$v).Trim() }
    $hoechste = $null
    foreach ($t in @(& git tag --list 'v*' 2>$null)) {
        $ver = VersionAusTag ([string]$t)
        if ($null -ne $ver -and ($null -eq $hoechste -or $ver -gt $hoechste)) {
            $hoechste = $ver
            $info.LetzteVersion = [string]$t
        }
    }
    if ($null -ne $hoechste) {
        $info.Patch = "v$($hoechste.Major).$($hoechste.Minor).$($hoechste.Build + 1)"
        $info.Minor = "v$($hoechste.Major).$($hoechste.Minor + 1).0"
    }
    $netzH = Join-Path $wurzel 'kern\netz.h'
    if (Test-Path $netzH) {
        $inhalt = Get-Content -Raw -Encoding UTF8 $netzH
        if ($inhalt -match 'NETZ_PROTOKOLL_VERSION\s*=\s*(\d+)') { $info.Protokoll = "v$($Matches[1])" }
    }
} catch {
} finally {
    Pop-Location
    $ErrorActionPreference = 'Stop'
}

# --- Auswahl (Startwerte = bisheriges "release.bat" ohne Argumente) ----------
$wahl = @{
    Bauen       = $true    # aus -> --kein-bau
    Tests       = 0        # 0 schnell (Standard), 1 alle (--volle-tests), 2 keine (--ohne-tests)
    Pushen      = $true    # aus -> --ohne-push
    AllesStagen = $false   # an  -> --alles-stagen
    AllesFrei   = $false   # an  -> --alles-frei
    Nachricht   = ''
    Version     = ''
}
$testNamen = @('Schnell (Smoke-Tests, Standard)', 'Alle (Windows + Linux, dauert laenger)', 'Keine (nicht empfohlen)')
$zeilen = @('Bauen', 'Tests', 'Pushen', 'AllesStagen', 'AllesFrei', 'Nachricht', 'Version', 'Start', 'NurBauen', 'Abbruch')
$zeiger = 0

function BaueArgumente {
    $liste = New-Object System.Collections.Generic.List[string]
    if (-not $wahl.Bauen) { $liste.Add('--kein-bau') }
    if ($wahl.Tests -eq 1) { $liste.Add('--volle-tests') }
    if ($wahl.Tests -eq 2) { $liste.Add('--ohne-tests') }
    if (-not $wahl.Pushen) { $liste.Add('--ohne-push') }
    # --alles-stagen wirkt in release.ps1 nur zusammen mit Commit/Push.
    if ($wahl.AllesStagen -and $wahl.Pushen) { $liste.Add('--alles-stagen') }
    if ($wahl.AllesFrei) { $liste.Add('--alles-frei') }
    if ($wahl.Version -ne '') { $liste.Add('--version'); $liste.Add($wahl.Version) }
    if ($wahl.Nachricht -ne '') { $liste.Add('--nachricht'); $liste.Add($wahl.Nachricht) }
    return $liste.ToArray()
}

# Gruende, warum der Start gesperrt ist (leer = alles in Ordnung).
function Sperren {
    $s = New-Object System.Collections.Generic.List[string]
    if ($info.Branch -ne 'main') { $s.Add("Du bist auf Branch '$($info.Branch)'. Ein Release geht nur auf 'main'.") }
    if ($wahl.Version -ne '') {
        if ($wahl.Version -notmatch '^v?\d+\.\d+\.\d+$') { $s.Add("Version '$($wahl.Version)' ist ungueltig. Erwartet: drei Zahlen, z. B. v1.0.1.") }
        if (-not $wahl.Pushen) { $s.Add('Eine oeffentliche Version braucht den GitHub-Push.') }
        if (-not $wahl.Bauen) { $s.Add('Eine oeffentliche Version braucht einen frischen Windows-Bau.') }
    }
    return $s.ToArray()
}

function Kasten([bool]$an) { if ($an) { return '[x]' } else { return '[ ]' } }

function ZeileText([string]$name) {
    switch ($name) {
        'Bauen'       { return "$(Kasten $wahl.Bauen) Windows-Spiel neu bauen" }
        'Tests'       { return "Tests: < $($testNamen[$wahl.Tests]) >" }
        'Pushen'      { return "$(Kasten $wahl.Pushen) Auf GitHub pushen (origin/main)" }
        'AllesStagen' {
            $zusatz = ''
            if (-not $wahl.Pushen) { $zusatz = ' (wirkungslos ohne Push)' }
            return "$(Kasten $wahl.AllesStagen) Alle geaenderten Dateien ohne Rueckfrage in den Commit nehmen$zusatz"
        }
        'AllesFrei'   { return "$(Kasten $wahl.AllesFrei) Server mit --alles-frei starten (alles freigeschaltet)" }
        'Nachricht'   {
            if ($wahl.Nachricht -eq '') { return 'Commit-Nachricht: (leer - wird beim Start abgefragt)' }
            return "Commit-Nachricht: $($wahl.Nachricht)"
        }
        'Version'     {
            if ($wahl.Version -eq '') { return 'Oeffentliche Version: (keine - nur Freunde-Release)' }
            return "Oeffentliche Version: $($wahl.Version) (Installer + GitHub-Release + Docker)"
        }
        'Start'       { return '>> RELEASE STARTEN' }
        'NurBauen'    { return 'Nur bauen (Windows, nichts geht live, kein Commit)' }
        'Abbruch'     { return 'Abbrechen' }
    }
    return $name
}

function Zeichne {
    Leeren
    Write-Host '=== Milly Release ===' -ForegroundColor Cyan
    $letzte = $info.LetzteVersion
    if ($letzte -eq '') { $letzte = 'keine' }
    Write-Host "Branch: $($info.Branch)   Geaenderte Dateien: $($info.Geaendert)   Noch nicht gepushte Commits: $($info.Voraus)"
    Write-Host "Protokoll: $($info.Protokoll)   Letzte oeffentliche Version: $letzte"
    Write-Host ''
    for ($i = 0; $i -lt $zeilen.Count; $i++) {
        if ($zeilen[$i] -eq 'Start') { Write-Host '' }
        $text = ZeileText $zeilen[$i]
        if ($i -eq $zeiger) {
            Write-Host " > $text" -ForegroundColor Black -BackgroundColor Gray
        } else {
            Write-Host "   $text"
        }
    }
    Write-Host ''
    foreach ($s in @(Sperren)) { Write-Host "! $s" -ForegroundColor Red }
    if ($wahl.Tests -eq 2) { Write-Host '! Ohne Tests geht ein ungepruefter Stand live.' -ForegroundColor Yellow }
    Write-Host ''
    Write-Host 'Pfeile = bewegen   Leertaste/Enter = aendern   Esc/Q = abbrechen' -ForegroundColor DarkGray
}

function Bestaetige([string[]]$argListe = @()) {
    Leeren
    Write-Host '=== Bitte pruefen ===' -ForegroundColor Cyan
    Write-Host ''
    if ($wahl.Bauen) { Write-Host '  - Windows-Spiel wird neu gebaut' } else { Write-Host '  - KEIN Windows-Neubau' }
    Write-Host "  - Tests: $($testNamen[$wahl.Tests])"
    Write-Host '  - Update-Paket + Server gehen LIVE auf das NAS (fuer Freunde)' -ForegroundColor Yellow
    if ($wahl.AllesFrei) { Write-Host '  - Server startet mit --alles-frei' -ForegroundColor Yellow }
    if ($wahl.Pushen) { Write-Host '  - Commit + Push auf GitHub (origin/main)' } else { Write-Host '  - KEIN Commit, KEIN GitHub-Push' }
    if ($wahl.AllesStagen -and $wahl.Pushen) { Write-Host "  - Alle $($info.Geaendert) geaenderten Dateien kommen ohne Rueckfrage in den Commit" -ForegroundColor Yellow }
    if ($wahl.Version -ne '') { Write-Host "  - OEFFENTLICHES GitHub-Release $($wahl.Version) (Installer + Docker)" -ForegroundColor Yellow }
    Write-Host ''
    $anzeige = @($argListe | ForEach-Object { if ($_ -match '\s') { "`"$_`"" } else { $_ } }) -join ' '
    if ($anzeige -eq '') { $anzeige = '--ohne-menue' }
    Write-Host "Befehl: release.bat $anzeige" -ForegroundColor Gray
    Write-Host ''
    Write-Host 'Wirklich starten?  J = ja   jede andere Taste = zurueck' -ForegroundColor Green
    return ((LiesTaste) -eq 'J')
}

# --- Hauptschleife ----------------------------------------------------------
while ($true) {
    Zeichne
    $taste = LiesTaste
    $name = $zeilen[$zeiger]

    if ($taste -eq 'Escape' -or $taste -eq 'Q') {
        Write-Host 'Abgebrochen. Es wurde nichts gestartet.'
        exit 0
    }
    if ($taste -eq 'UpArrow') { $zeiger = ($zeiger - 1 + $zeilen.Count) % $zeilen.Count; continue }
    if ($taste -eq 'DownArrow') { $zeiger = ($zeiger + 1) % $zeilen.Count; continue }

    if ($name -eq 'Tests' -and $taste -eq 'LeftArrow') { $wahl.Tests = ($wahl.Tests + 2) % 3; continue }
    if ($name -eq 'Tests' -and $taste -eq 'RightArrow') { $wahl.Tests = ($wahl.Tests + 1) % 3; continue }

    if ($taste -ne 'Spacebar' -and $taste -ne 'Enter') { continue }

    switch ($name) {
        'Bauen'       { $wahl.Bauen = -not $wahl.Bauen }
        'Tests'       { $wahl.Tests = ($wahl.Tests + 1) % 3 }
        'Pushen'      { $wahl.Pushen = -not $wahl.Pushen }
        'AllesStagen' { $wahl.AllesStagen = -not $wahl.AllesStagen }
        'AllesFrei'   { $wahl.AllesFrei = -not $wahl.AllesFrei }
        'Nachricht'   {
            Write-Host ''
            $wahl.Nachricht = ([string](LiesText 'Commit-Nachricht (leer lassen = spaeter abfragen)')).Trim()
        }
        'Version'     {
            Write-Host ''
            if ($info.Patch -ne '') {
                Write-Host "Vorschlag: $($info.Patch) (nur Fehlerbehebungen) oder $($info.Minor) (neue Inhalte / Protokoll-Wechsel)"
            }
            $eingabe = ([string](LiesText 'Oeffentliche Version (leer lassen = keine)')).Trim().ToLowerInvariant()
            if ($eingabe -match '^\d') { $eingabe = "v$eingabe" }
            $wahl.Version = $eingabe
        }
        'Abbruch'     {
            Write-Host 'Abgebrochen. Es wurde nichts gestartet.'
            exit 0
        }
        'NurBauen'    {
            # Rein lokaler Windows-Bau: kein Linux, kein NAS, kein Commit, kein Push.
            # Die Schalter oben gelten nur fuer das Release und spielen hier keine Rolle.
            Leeren
            Write-Host '=== Nur bauen (lokal, nichts geht live) ===' -ForegroundColor Cyan
            & $BauSkript release --ohne-linux --ohne-nas
            exit $LASTEXITCODE
        }
        'Start'       {
            if (@(Sperren).Count -gt 0) { continue }
            $argListe = @(BaueArgumente)
            if (Bestaetige $argListe) {
                Leeren
                & $ReleaseSkript @argListe
                exit $LASTEXITCODE
            }
        }
    }
}
