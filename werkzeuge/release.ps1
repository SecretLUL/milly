# Baut Milly, prueft schnelle Release-Smoke-Tests (volle Windows- & Linux-Tests nur mit
# --volle-tests bzw. in werkzeuge\pruefungen.ps1), committet sauber vor dem Live-Deploy,
# veroeffentlicht das unterschriebene Update-Paket samt Server auf dem konfigurierten NAS/Server
# (Zugangsdaten aus werkzeuge\nas_lokal.psd1), prueft die Online-API hart (Abbruch vor Push bei Fehler)
# und pusht den Stand auf GitHub (origin/main).
# Mit --version vX.Y.Z zusaetzlich: oeffentlicher Installer (ohne private Server-Adresse),
# Git-Tag und GitHub-Release (startet automatisch den Docker-Bau).
#
# Aufruf (normalerweise ueber release.bat):
#   release.bat
#   release.bat "Kurze Commit-Nachricht"
#   release.bat --version v1.1.0 "Kurze Commit-Nachricht"
#   release.bat --kein-bau
#   release.bat --ohne-push
#   release.bat --volle-tests
#   release.bat --ohne-tests
#   release.bat --alles-stagen
#   release.bat --hilfe

$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$keinBau = $false
$ohnePush = $false
$ohneTests = $false
$volleTests = $false
$allesFrei = $false
$allesStagen = $false
$zeigeHilfe = $false
$nachricht = ''
$versionTag = ''

for ($i = 0; $i -lt $args.Count; $i++) {
    $a = [string]$args[$i]
    switch -Regex ($a.ToLowerInvariant()) {
        '^(--hilfe|-hilfe|-h|-\?|/\?|--help|-help)$' { $zeigeHilfe = $true }
        '^(--ohne-menue|-ohnemenue)$'                 { }   # nur fuer release.bat: Menue ueberspringen
        '^(--kein-bau|-keinbau)$'                     { $keinBau = $true }
        '^(--ohne-push|-ohnepush)$'                   { $ohnePush = $true }
        '^(--ohne-tests|-ohnetests)$'                 { $ohneTests = $true }
        '^(--volle-tests|-volletests)$'               { $volleTests = $true }
        '^(--alles-frei|-allesfrei)$'                 { $allesFrei = $true }
        '^(--alles-stagen|-allesstagen)$'             { $allesStagen = $true }
        '^(--nachricht|-nachricht|-m)$' {
            if ($i + 1 -ge $args.Count) {
                Write-Host 'FEHLER: Nach --nachricht fehlt der Text.' -ForegroundColor Red
                exit 2
            }
            $i++
            $nachricht = [string]$args[$i]
        }
        '^(--version|-version)$' {
            if ($i + 1 -ge $args.Count -or ([string]$args[$i + 1]).StartsWith('-')) {
                Write-Host 'FEHLER: Nach --version fehlt die Versionsnummer (z. B. --version v1.1.0).' -ForegroundColor Red
                exit 2
            }
            $i++
            $versionTag = ([string]$args[$i]).Trim()
        }
        default {
            if ($a.StartsWith('-')) {
                Write-Host "FEHLER: Unbekannte Option '$a'. Nutze 'release.bat --hilfe'." -ForegroundColor Red
                exit 2
            }
            if ($nachricht -eq '') { $nachricht = $a } else { $nachricht = "$nachricht $a" }
        }
    }
}

if ($zeigeHilfe) {
    Write-Host @'
Milly Release-Werkzeug (release.bat)

Ablauf:
  1. Sicherheitspruefungen (Branch main, NAS-SSH & Signaturschluessel, Git-Stand ohne blindes git add -A)
  2. Windows-Release bauen (werkzeuge\bauen.bat release --ohne-linux --ohne-nas)
  3. Schnelle Release-Smoke-Tests ausfuehren (Werte, Signatur/Update, Takt/Welt, Loadout, Trophaeen/Hardcore, 16-Waffen-Geometrie)
  4. Geprueften Stand lokal committen (VOR dem Live-Deploy auf das NAS)
  5. Update-Paket packen & unterschreiben, Linux-Server bauen (ohne Linux-Tests), NAS-Deploy (mit Backup & Auto-Rollback)
  6. Harter HTTPS-Gesundheitscheck (/api/gesund + Protokoll-Pruefung; bricht bei Fehler vor Push ab)
  7. Commit auf GitHub (origin/main) pushen
  8. Nur mit --version: Git-Tag + GitHub-Release mit Milly_Setup.exe (startet den Docker-Bau)
     (der oeffentliche Installer wird schon nach Schritt 3 gebaut und auf private Adressen geprueft)

Ohne Argumente oeffnet release.bat ein Auswahl-Menue (werkzeuge\release_menue.ps1).

Optionen:
  --ohne-menue                  Schneller Release ohne Menue und ohne weitere Optionen
  "Text" / --nachricht "Text"   Commit-Nachricht (sonst kurze Abfrage oder Standard)
  --version vX.Y.Z              Zusaetzlich oeffentliches GitHub-Release mit dieser Versionsnummer
                                (Patch vX.Y.Z+1: nur Fehlerbehebungen, gleiches Protokoll;
                                 Minor vX.Y+1.0: neue Inhalte oder Protokoll-Wechsel)
  --kein-bau                    Windows-Bau ueberspringen (z. B. reine Werte-Aenderung)
  --ohne-push                   Kein Git-Commit und kein GitHub-Push
  --volle-tests                 Alle Windows- & Linux-Kern-Tests vor dem Deploy ausfuehren
  --ohne-tests                  Auch die schnellen Windows-Smoke-Tests ueberspringen
  --alles-stagen                Alle vorab geprueften Aenderungen im Arbeitsverzeichnis ohne Rueckfrage stagen
  --alles-frei                  Server auf NAS mit --alles-frei starten
  --hilfe                       Diese Hilfe anzeigen

Hinweis: Alle vollständigen Windows- und Linux-Tests laufen in werkzeuge\pruefungen.ps1 ("Pruefungen starten.bat").
'@
    exit 0
}

# --version: Format & unvertraegliche Optionen sofort pruefen (noch ohne jede Nebenwirkung).
if ($versionTag -ne '') {
    if ($versionTag -notmatch '^v?(\d+)\.(\d+)\.(\d+)$') {
        Write-Host "FEHLER: Ungueltige Version '$versionTag'. Erwartet wird z. B. v1.0.1 oder v1.1.0 (drei Zahlen)." -ForegroundColor Red
        exit 2
    }
    if (-not $versionTag.StartsWith('v')) { $versionTag = "v$versionTag" }
    if ($ohnePush) {
        Write-Host 'FEHLER: --version braucht den GitHub-Push und passt nicht zu --ohne-push.' -ForegroundColor Red
        exit 2
    }
    if ($keinBau) {
        Write-Host 'FEHLER: --version braucht einen frischen Bau (sonst landet evtl. eine alte Milly.exe im oeffentlichen Installer). Bitte ohne --kein-bau starten.' -ForegroundColor Red
        exit 2
    }
}

$wurzel = Split-Path -Parent $PSScriptRoot
Set-Location $wurzel
. (Join-Path $PSScriptRoot 'nas_konfig.ps1')
$nasKonfig = LadeNasKonfig

function Schritt([string]$text) {
    Write-Host ''
    Write-Host "=== $text ===" -ForegroundColor Cyan
}

function LeseLokalesProtokoll([string]$wurzelPfad) {
    $netzH = Join-Path $wurzelPfad 'kern\netz.h'
    if (-not (Test-Path $netzH)) { return $null }
    $inhalt = Get-Content -Raw -Encoding UTF8 $netzH
    if ($inhalt -match 'NETZ_PROTOKOLL_VERSION\s*=\s*(\d+)') {
        return [int]$Matches[1]
    }
    return $null
}

function PruefeVerboteneDateien([string[]]$pfade) {
    $verboten = @(
        '^spielstand(\..+)?\.toml$',
        '^bauten\.toml$',
        '^einstellungen\.toml$',
        '^sitzung\.toml$',
        '^Milly\.exe(\.alt)?$',
        '\.(pem|key|pfx|p12)$',
        '(^|/)\.env(\..+)?$',
        '(^|/)werkzeuge/nas_lokal\.psd1$'
    )
    foreach ($p in $pfade) {
        $norm = ($p -replace '\\', '/').Trim()
        if ($norm -eq '') { continue }
        foreach ($muster in $verboten) {
            if ($norm -match $muster) {
                throw "VERBOTENE DATEI IM GIT-STAND ENTDECKT: '$norm' (darf niemals committet werden!)."
            }
        }
    }
}

function ParsePorcelainPfad([string]$zeile) {
    if ($zeile.Length -lt 4) { return '' }
    $rest = $zeile.Substring(3).Trim()
    if ($rest -match '^.+ -> (.+)$') { $rest = $Matches[1].Trim() }
    return $rest.Trim('"')
}

# 'v1.0' / 'v1.0.1' -> [version] mit immer drei Stellen (damit v1.0 == v1.0.0 verglichen wird).
function VersionAusTag([string]$tag) {
    if ($tag -match '^v?(\d+)\.(\d+)(?:\.(\d+))?$') {
        $patch = if ($Matches[3]) { [int]$Matches[3] } else { 0 }
        return New-Object System.Version ([int]$Matches[1]), ([int]$Matches[2]), $patch
    }
    return $null
}

function FindeIscc {
    $cmd = Get-Command iscc -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    foreach ($k in @(
            (Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 6\ISCC.exe'),
            'C:\Program Files (x86)\Inno Setup 6\ISCC.exe',
            'C:\Program Files\Inno Setup 6\ISCC.exe')) {
        if (Test-Path $k) { return $k }
    }
    return $null
}

# Bricht ab, wenn im oeffentlichen Paket (inkl. Milly.exe als Rohbytes) private Server-Daten stecken.
function PruefeOeffentlichesPaket([string]$ordner, [string[]]$geheim) {
    if (Test-Path (Join-Path $ordner 'paket\quelle.toml')) {
        throw "Oeffentliches Paket enthaelt paket\quelle.toml (private Update-Quelle). Release abgebrochen!"
    }
    $latin1 = [System.Text.Encoding]::GetEncoding(28591)
    foreach ($datei in Get-ChildItem -Path $ordner -Recurse -File) {
        $inhalt = $latin1.GetString([System.IO.File]::ReadAllBytes($datei.FullName))
        foreach ($g in $geheim) {
            $breit = (($g.ToCharArray() | ForEach-Object { "$_`0" }) -join '')
            if ($inhalt.IndexOf($g, [System.StringComparison]::OrdinalIgnoreCase) -ge 0 -or
                $inhalt.IndexOf($breit, [System.StringComparison]::OrdinalIgnoreCase) -ge 0) {
                throw "Private Server-Angabe im oeffentlichen Paket gefunden: $($datei.FullName). Release abgebrochen!"
            }
        }
    }
}

try {
    # --- 1. Sicherheits- und Vorpruefungen -----------------------------------
    Schritt '1. Vorpruefungen (Branch, Schluessel, NAS-Zugang, Git)'

    $branch = (& git branch --show-current).Trim()
    if ($LASTEXITCODE -ne 0 -or $branch -ne 'main') {
        throw "release.bat darf nur auf dem Branch 'main' laufen (aktuell: '$branch')."
    }

    $signaturSchluessel = Join-Path $env:USERPROFILE '.milly\update_schluessel.key'
    $sshSchluessel = Join-Path $env:USERPROFILE '.ssh\id_ed25519'
    $nasHost = WertOderKonfig '' $nasKonfig 'Nas' ''
    $nasKonto = WertOderKonfig '' $nasKonfig 'Konto' ''
    $kontoApiUrl = (WertOderKonfig '' $nasKonfig 'KontoApiUrl' '').TrimEnd('/')
    $hatNas = ($nasHost -ne '') -and ($nasKonto -ne '') -and (Test-Path $sshSchluessel)

    if (-not $hatNas) {
        throw 'Keine lokale NAS-Konfig (werkzeuge\nas_lokal.psd1) bzw. kein SSH-Schluessel gefunden. release.bat ist fuer den Server-Deploy gedacht.'
    }
    if (-not (Test-Path $signaturSchluessel)) {
        throw "Geheimer Signaturschluessel fehlt: $signaturSchluessel"
    }

    if (-not $keinBau) {
        $laufend = Get-Process milly -ErrorAction SilentlyContinue | Where-Object {
            $_.Path -eq (Join-Path $wurzel 'Milly.exe') -or
            $_.Path -like '*\build\release\bin\milly.exe' -or
            $_.Path -like '*\build\release\start\Milly.exe'
        }
        if ($laufend) {
            throw 'Milly.exe laeuft gerade. Bitte das Spiel zuerst schliessen (oder mit --kein-bau starten, wenn nur Werte geaendert wurden).'
        }
    }

    if (-not $ohnePush) {
        Write-Host 'Pruefe GitHub (git fetch origin)...'
        & git fetch origin
        if ($LASTEXITCODE -ne 0) { throw 'git fetch origin fehlgeschlagen.' }

        $hinter = [int](& git rev-list --count 'HEAD..origin/main').Trim()
        if ($LASTEXITCODE -ne 0) { throw 'Konnte Git-Stand gegen origin/main nicht pruefen.' }
        if ($hinter -gt 0) {
            throw "origin/main hat $hinter neuere(n) Commit(s). Bitte zuerst 'git pull' ausfuehren, bevor du veroeffentlichst."
        }
    }

    # Private Server-Angaben, die nie im oeffentlichen Installer landen duerfen.
    $privateAngaben = New-Object System.Collections.Generic.List[string]
    foreach ($k in @('Nas', 'StandardServer', 'TailscaleIp', 'ShimIp')) {
        $w = (WertOderKonfig '' $nasKonfig $k '').Trim()
        if ($w.Length -ge 4) { $privateAngaben.Add($w) }
    }
    if ($kontoApiUrl -ne '') {
        try { $apiHost = ([uri]$kontoApiUrl).Host } catch { $apiHost = '' }
        if ($apiHost.Length -ge 4) { $privateAngaben.Add($apiHost) }
    }

    $setupExe = Join-Path $wurzel 'ergebnisse\Milly_Setup.exe'
    $oeffentlichOrdner = Join-Path $wurzel 'ergebnisse\Milly_Oeffentlich'
    if ($versionTag -ne '') {
        Write-Host "Pruefe oeffentliches Release $versionTag (Tag, GitHub-CLI, Inno Setup)..."
        if (-not (Get-Command gh -ErrorAction SilentlyContinue)) {
            throw 'GitHub-CLI (gh) nicht gefunden. Installieren mit: winget install --id GitHub.cli --exact'
        }
        & gh auth status | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "GitHub-CLI ist nicht angemeldet. Bitte 'gh auth login' ausfuehren." }
        if (-not (FindeIscc)) {
            throw 'Inno Setup 6 (ISCC.exe) nicht gefunden, wird fuer Milly_Setup.exe gebraucht. Installieren mit: winget install --id JRSoftware.InnoSetup --exact'
        }

        $lokaleTags = @(& git tag --list 'v*')
        if ($LASTEXITCODE -ne 0) { throw 'Konnte lokale Git-Tags nicht lesen.' }
        $entfernteTags = @(& git ls-remote --tags --refs origin | ForEach-Object { ($_ -split '\s+')[1] -replace '^refs/tags/', '' })
        if ($LASTEXITCODE -ne 0) { throw 'Konnte Git-Tags auf GitHub nicht lesen.' }
        $alleTags = @($lokaleTags + $entfernteTags | Where-Object { $_ } | Sort-Object -Unique)
        if ($alleTags -contains $versionTag) {
            throw "Version $versionTag gibt es schon (Git-Tag existiert). Bitte eine hoehere Versionsnummer waehlen."
        }
        $neu = VersionAusTag $versionTag
        $hoechste = $null
        $hoechsterTag = ''
        foreach ($t in $alleTags) {
            $v = VersionAusTag $t
            if ($null -ne $v -and ($null -eq $hoechste -or $v -gt $hoechste)) { $hoechste = $v; $hoechsterTag = $t }
        }
        if ($null -ne $hoechste -and $neu -le $hoechste) {
            throw "Version $versionTag ist nicht hoeher als die bisher hoechste Version $hoechsterTag."
        }
        $bisher = if ($hoechsterTag -ne '') { $hoechsterTag } else { 'keine' }
        Write-Host "Neue oeffentliche Version: $versionTag (bisher: $bisher)" -ForegroundColor Green
    }

    $stand = [UInt64](Get-Date -Format 'yyyyMMddHHmm')
    $version = Get-Date -Format 'dd.MM.yyyy HH:mm'
    $lokalesProtokoll = LeseLokalesProtokoll $wurzel

    $statusZeilen = @(& git status --porcelain=v1)
    if ($LASTEXITCODE -ne 0) { throw 'git status fehlgeschlagen.' }

    $gestagtePfade = New-Object System.Collections.Generic.List[string]
    $ungestagtePfade = New-Object System.Collections.Generic.List[string]
    $untrackedPfade = New-Object System.Collections.Generic.List[string]
    $allePfade = New-Object System.Collections.Generic.List[string]

    foreach ($z in $statusZeilen) {
        if ($z.Length -lt 4) { continue }
        $x = $z[0]
        $y = $z[1]
        $pfad = ParsePorcelainPfad $z
        if ($pfad -eq '') { continue }
        $allePfade.Add($pfad)
        if ($x -eq '?' -and $y -eq '?') {
            $untrackedPfade.Add($pfad)
        } else {
            if ($x -ne ' ') { $gestagtePfade.Add($pfad) }
            if ($y -ne ' ') { $ungestagtePfade.Add($pfad) }
        }
    }

    $sollCommitten = $false
    $zuStagendePfade = New-Object System.Collections.Generic.List[string]

    if (-not $ohnePush -and $statusZeilen.Count -gt 0) {
        PruefeVerboteneDateien $allePfade.ToArray()

        if ($gestagtePfade.Count -gt 0) {
            Write-Host 'Bereits gestagte Dateien (im Git-Index):' -ForegroundColor Green
            foreach ($p in $gestagtePfade) { Write-Host "  [staged]    $p" }
        }
        if ($ungestagtePfade.Count -gt 0) {
            Write-Host 'Geaenderte, aber NICHT gestagte Dateien:' -ForegroundColor Yellow
            foreach ($p in $ungestagtePfade) { Write-Host "  [modified]  $p" -ForegroundColor Yellow }
        }
        if ($untrackedPfade.Count -gt 0) {
            Write-Host 'Neue, ungetrackte Dateien (untracked):' -ForegroundColor Yellow
            foreach ($p in $untrackedPfade) { Write-Host "  [untracked] $p" -ForegroundColor Yellow }
        }

        if ($ungestagtePfade.Count -gt 0 -or $untrackedPfade.Count -gt 0) {
            # Kein blindes git add -A! Fremde/halbfertige Dateien aus anderen Sitzungen duerfen nie
            # unbemerkt mit in den Release-Commit rutschen.
            if ($allesStagen) {
                Write-Host 'Hinweis: --alles-stagen gesetzt -> oben angezeigte Dateien werden gezielt gestagt.' -ForegroundColor Yellow
                foreach ($p in $ungestagtePfade) { if (-not $zuStagendePfade.Contains($p)) { $zuStagendePfade.Add($p) } }
                foreach ($p in $untrackedPfade) { if (-not $zuStagendePfade.Contains($p)) { $zuStagendePfade.Add($p) } }
            } elseif ([Environment]::UserInteractive -and -not [Console]::IsInputRedirected) {
                $antwort = (Read-Host 'Alle oben aufgelisteten nicht-gestagten/neuen Dateien wirklich in diesen Release-Commit aufnehmen? [j/N]').Trim().ToLowerInvariant()
                if ($antwort -notin @('j', 'ja', 'y', 'yes')) {
                    throw "Abgebrochen: Bitte zuerst nur die gewuenschten Dateien mit 'git add <datei>' stagen oder fremde Aenderungen aufraeumen."
                }
                foreach ($p in $ungestagtePfade) { if (-not $zuStagendePfade.Contains($p)) { $zuStagendePfade.Add($p) } }
                foreach ($p in $untrackedPfade) { if (-not $zuStagendePfade.Contains($p)) { $zuStagendePfade.Add($p) } }
            } else {
                throw "Im Arbeitsverzeichnis liegen ungestagte/ungetrackte Dateien (kein blindes 'git add -A'). Bitte gewuenschte Dateien vorher explizit per 'git add <dateien>' stagen oder committen (oder nach Pruefung '--alles-stagen' uebergeben)."
            }
        }

        $sollCommitten = $true
        if ($nachricht -eq '') {
            if ([Environment]::UserInteractive -and -not [Console]::IsInputRedirected) {
                $eingabe = Read-Host "Commit-Nachricht (Enter fuer 'Release Stand $stand')"
                $nachricht = $eingabe.Trim()
            }
            if ($nachricht -eq '') { $nachricht = "Release Stand $stand" }
        }
        Write-Host "Commit-Nachricht: $nachricht"
    }

    # --- 2. Windows-Release bauen --------------------------------------------
    if (-not $keinBau) {
        Schritt '2. Windows-Release bauen (werkzeuge\bauen.bat release --ohne-linux --ohne-nas)'
        & (Join-Path $wurzel 'werkzeuge\bauen.bat') release --ohne-linux --ohne-nas
        if ($LASTEXITCODE -ne 0) { throw "Windows-Release-Bau fehlgeschlagen (Exit $LASTEXITCODE)." }
    } else {
        Schritt '2. Windows-Release-Bau uebersprungen (--kein-bau)'
    }

    # --- 3. Windows-Tests (Standard: schnelle Smoke-Tests; --volle-tests: alle) ---
    $testExe = Join-Path $wurzel 'build\release\bin\milly_tests.exe'
    $releaseSmokeFilter = '*test_werte*,*test_update*,*test_welt*,*test_takt*,*test_eingabe*,*test_werkbank_praxis*,*test_trophaeen_hardcore*,*test_waffen_geometrie*'
    if ($ohneTests) {
        Schritt '3. Windows-Tests uebersprungen (--ohne-tests)'
    } elseif ($volleTests) {
        Schritt '3. Alle Windows-Kern-Tests ausfuehren (--volle-tests)'
        if (-not (Test-Path $testExe)) {
            throw "milly_tests.exe fehlt: $testExe (bitte ohne --kein-bau starten)."
        }
        & $testExe
        if ($LASTEXITCODE -ne 0) {
            throw "Windows-Kern-Tests fehlgeschlagen (Exit $LASTEXITCODE). Release, Commit und Push abgebrochen!"
        }
    } else {
        Schritt '3. Schnelle Release-Smoke-Tests ausfuehren (volle Tests: pruefungen.ps1 oder --volle-tests)'
        if (-not (Test-Path $testExe)) {
            throw "milly_tests.exe fehlt: $testExe (bitte ohne --kein-bau starten)."
        }
        & $testExe "-sf=$releaseSmokeFilter"
        if ($LASTEXITCODE -ne 0) {
            throw "Release-Smoke-Tests fehlgeschlagen (Exit $LASTEXITCODE). Release, Commit und Push abgebrochen!"
        }
    }

    # --- 3b. Oeffentlichen Installer bauen (nur --version, VOR Commit & NAS) --
    if ($versionTag -ne '') {
        Schritt "3b. Oeffentlichen Installer $versionTag bauen (ohne private Server-Adresse)"
        if (Test-Path $setupExe) { Remove-Item -Force $setupExe }
        # Eigener Ordner + eigenes ZIP: das Freunde-Paket (ergebnisse\Milly_Koop) bleibt unberuehrt.
        & (Join-Path $PSScriptRoot 'koop_paket_bauen.ps1') `
            -StandardServer '' `
            -ZielOrdner $oeffentlichOrdner `
            -ZipZiel (Join-Path $wurzel 'ergebnisse\Milly_Oeffentlich.zip')
        PruefeOeffentlichesPaket $oeffentlichOrdner $privateAngaben.ToArray()
        Write-Host 'Oeffentliches Paket geprueft: keine privaten Server-Angaben enthalten.' -ForegroundColor Green

        & (Join-Path $PSScriptRoot 'installer_bauen.ps1') `
            -QuellOrdner $oeffentlichOrdner `
            -Version $versionTag.Substring(1)
        if (-not (Test-Path $setupExe)) { throw "Installer fehlt: $setupExe. Release abgebrochen!" }
    }

    # --- 4. Geprueften Stand VOR dem Live-NAS-Deploy committen (Bug 1e) ------
    if (-not $ohnePush -and $sollCommitten) {
        Schritt '4. Geprueften Stand lokal committen (vor NAS-Deploy)'
        if ($zuStagendePfade.Count -gt 0) {
            # Nur die vorab gepruefte und bestaetigte Dateiliste stagen (niemals blindes git add -A).
            & git add -- @($zuStagendePfade.ToArray())
            if ($LASTEXITCODE -ne 0) { throw 'git add fuer die geprueften Dateien fehlgeschlagen.' }
        }

        $gestagt = @(& git diff --cached --name-only)
        if ($LASTEXITCODE -ne 0) { throw 'Konnte gestagte Dateien nicht pruefen.' }
        if ($gestagt.Count -gt 0) {
            PruefeVerboteneDateien $gestagt
            if ($nachricht -eq '') { $nachricht = "Release Stand $stand" }
            & git commit -m $nachricht
            if ($LASTEXITCODE -ne 0) { throw 'git commit fehlgeschlagen.' }
            $commitHash = (& git rev-parse --short HEAD).Trim()
            Write-Host "Lokaler Release-Commit erstellt: $commitHash ($($gestagt.Count) Datei(en))" -ForegroundColor Green
        }
    } else {
        Schritt '4. Kein neuer lokaler Commit noetig (oder --ohne-push)'
    }

    # --- 5. Update-Paket packen, unterschreiben, Linux-Server & NAS-Deploy ----
    $pdbQuelle = Join-Path $wurzel 'build\release\start\Milly.pdb'
    if (Test-Path $pdbQuelle) {
        $symDir = Join-Path $wurzel 'ergebnisse\symbole'
        New-Item -ItemType Directory -Force $symDir | Out-Null
        $pdbZiel = Join-Path $symDir "Milly_Stand_$stand.pdb"
        Copy-Item $pdbQuelle $pdbZiel -Force
        Write-Host "Symboldatei archiviert: $pdbZiel" -ForegroundColor Gray
    }
    if ($volleTests) {
        Schritt "5. Release Stand $stand packen, Linux-Tests pruefen & auf NAS aufspielen"
    } else {
        Schritt "5. Release Stand $stand packen, Linux-Server bauen (ohne Linux-Tests) & auf NAS aufspielen"
    }
    $veroeffArgs = @{
        AufNas  = $true
        KeinBau = $true
        Stand   = $stand
        Version = $version
    }
    if (-not $volleTests) { $veroeffArgs['OhneTests'] = $true }
    if ($allesFrei) { $veroeffArgs['AllesFrei'] = $true }
    & (Join-Path $PSScriptRoot 'veroeffentlichen.ps1') @veroeffArgs
    if ($LASTEXITCODE -ne 0) { throw "Veroeffentlichen / NAS-Deploy fehlgeschlagen (Exit $LASTEXITCODE). Git-Push abgebrochen!" }

    # --- 6. Harter Online-Gesundheitscheck (Bug 1b: Abbruch vor Push!) -------
    if ($kontoApiUrl -ne '') {
        Schritt '6. Harter HTTPS-Gesundheitscheck der Live-API'
        $apiGesundUrl = "$kontoApiUrl/api/gesund"
        $gesund = $null
        $letzterFehler = ''
        for ($versuch = 1; $versuch -le 3; $versuch++) {
            try {
                $gesund = Invoke-RestMethod -Uri $apiGesundUrl -TimeoutSec 8
                if ($null -ne $gesund -and $gesund.ok -eq $true) { break }
                $letzterFehler = "API lieferte ok=$($gesund.ok)"
                $gesund = $null
            } catch {
                $letzterFehler = $_.Exception.Message
                $gesund = $null
            }
            if ($versuch -lt 3) {
                Write-Host "Gesundheitscheck Versuch $versuch/3 fehlgeschlagen ($letzterFehler) - warte 2 s ..." -ForegroundColor Yellow
                Start-Sleep -Seconds 2
            }
        }
        if ($null -eq $gesund -or $gesund.ok -ne $true) {
            throw "HTTPS-Gesundheitscheck ($apiGesundUrl) fehlgeschlagen: $letzterFehler. Git-Push wird abgebrochen!"
        }
        if ($null -ne $lokalesProtokoll -and [int]$gesund.protokoll -ne $lokalesProtokoll) {
            throw "Live-API meldet Protokoll v$($gesund.protokoll), erwartet wurde lokal v$lokalesProtokoll. Git-Push wird abgebrochen!"
        }
        Write-Host ("API-Status OK: ok=$($gesund.ok), protokoll=$($gesund.protokoll), udp_port=$($gesund.udp_port)") -ForegroundColor Green
    } else {
        Schritt '6. HTTPS-Gesundheitscheck uebersprungen (keine KontoApiUrl in werkzeuge\nas_lokal.psd1)'
    }

    # --- 7. Auf GitHub pushen (erst nach erfolgreichem Deploy & Health-Check) -
    if (-not $ohnePush) {
        Schritt '7. Auf GitHub pushen (origin/main)'
        $voraus = [int](& git rev-list --count 'origin/main..HEAD').Trim()
        if ($LASTEXITCODE -ne 0) { throw 'Konnte lokale Commits gegen origin/main nicht pruefen.' }
        if ($voraus -gt 0) {
            & git push origin main
            if ($LASTEXITCODE -ne 0) { throw 'git push origin main fehlgeschlagen.' }
            Write-Host "GitHub aktualisiert: $voraus Commit(s) nach origin/main gepusht." -ForegroundColor Green
        } else {
            Write-Host 'GitHub (origin/main) ist bereits auf dem aktuellen Stand.' -ForegroundColor Green
        }
    } else {
        Schritt '7. GitHub-Push uebersprungen (--ohne-push)'
    }

    # --- 8. Oeffentliches GitHub-Release (nur --version) ---------------------
    if ($versionTag -ne '') {
        Schritt "8. GitHub-Release $versionTag anlegen (Tag + Milly_Setup.exe, startet Docker-Bau)"
        $nochmal = "NAS & Push sind schon erledigt. Release von Hand nachholen:`n" +
            "  git tag -a $versionTag -m `"Milly $versionTag`"   (falls noch nicht vorhanden)`n" +
            "  git push origin refs/tags/$versionTag`n" +
            "  gh release create $versionTag `"$setupExe`" --verify-tag --title `"Milly $versionTag`" --generate-notes"

        & git tag -a $versionTag -m "Milly $versionTag"
        if ($LASTEXITCODE -ne 0) { throw "git tag $versionTag fehlgeschlagen.`n$nochmal" }
        & git push origin "refs/tags/$versionTag"
        if ($LASTEXITCODE -ne 0) { throw "Tag-Push $versionTag fehlgeschlagen.`n$nochmal" }
        & gh release create $versionTag $setupExe --verify-tag --title "Milly $versionTag" --generate-notes
        if ($LASTEXITCODE -ne 0) { throw "gh release create $versionTag fehlgeschlagen.`n$nochmal" }
        Write-Host "GitHub-Release $versionTag veroeffentlicht (Docker-Image wird jetzt automatisch gebaut)." -ForegroundColor Green
    }

    Write-Host ''
    Write-Host "============================================================" -ForegroundColor Green
    Write-Host "  RELEASE FERTIG: Stand $stand ($version)" -ForegroundColor Green
    Write-Host "  Paket fuer Freunde: ergebnisse\Milly_Koop.zip" -ForegroundColor Green
    Write-Host "  NAS-Server, Health-Check & Update-Paket sind aktiv." -ForegroundColor Green
    if (-not $ohnePush) {
        Write-Host "  GitHub (origin/main) ist aktuell." -ForegroundColor Green
    }
    if ($versionTag -ne '') {
        Write-Host "  Oeffentliches Release: $versionTag (Milly_Setup.exe + Docker-Image)" -ForegroundColor Green
    }
    Write-Host "============================================================" -ForegroundColor Green
    exit 0
} catch {
    Write-Host ''
    Write-Host "FEHLER: $($_.Exception.Message)" -ForegroundColor Red
    exit 1
}
