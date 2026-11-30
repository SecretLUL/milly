# Baut Milly, prueft schnelle Release-Smoke-Tests (volle Windows- & Linux-Tests nur mit
# --volle-tests bzw. in werkzeuge\pruefungen.ps1), committet sauber vor dem Live-Deploy,
# veroeffentlicht das unterschriebene Update-Paket samt Server auf dem konfigurierten NAS/Server
# (Zugangsdaten aus werkzeuge\nas_lokal.psd1), prueft die Online-API hart (Abbruch vor Push bei Fehler)
# und pusht den Stand auf GitHub (origin/main).
#
# Aufruf (normalerweise ueber release.bat):
#   release.bat
#   release.bat "Kurze Commit-Nachricht"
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

for ($i = 0; $i -lt $args.Count; $i++) {
    $a = [string]$args[$i]
    switch -Regex ($a.ToLowerInvariant()) {
        '^(--hilfe|-hilfe|-h|-\?|/\?|--help|-help)$' { $zeigeHilfe = $true }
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
  2. Windows-Release bauen (bauen.bat release --ohne-linux --ohne-nas)
  3. Schnelle Release-Smoke-Tests ausfuehren (Werte, Signatur/Update, Takt/Welt, Loadout, Trophaeen/Hardcore, 16-Waffen-Geometrie)
  4. Geprueften Stand lokal committen (VOR dem Live-Deploy auf das NAS)
  5. Update-Paket packen & unterschreiben, Linux-Server bauen (ohne Linux-Tests), NAS-Deploy (mit Backup & Auto-Rollback)
  6. Harter HTTPS-Gesundheitscheck (/api/gesund + Protokoll-Pruefung; bricht bei Fehler vor Push ab)
  7. Commit auf GitHub (origin/main) pushen

Optionen:
  "Text" / --nachricht "Text"   Commit-Nachricht (sonst kurze Abfrage oder Standard)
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
        Schritt '2. Windows-Release bauen (bauen.bat release --ohne-linux --ohne-nas)'
        & (Join-Path $wurzel 'bauen.bat') release --ohne-linux --ohne-nas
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

    Write-Host ''
    Write-Host "============================================================" -ForegroundColor Green
    Write-Host "  RELEASE FERTIG: Stand $stand ($version)" -ForegroundColor Green
    Write-Host "  Paket fuer Freunde: ergebnisse\Milly_Koop.zip" -ForegroundColor Green
    Write-Host "  NAS-Server, Health-Check & Update-Paket sind aktiv." -ForegroundColor Green
    if (-not $ohnePush) {
        Write-Host "  GitHub (origin/main) ist aktuell." -ForegroundColor Green
    }
    Write-Host "============================================================" -ForegroundColor Green
    exit 0
} catch {
    Write-Host ''
    Write-Host "FEHLER: $($_.Exception.Message)" -ForegroundColor Red
    exit 1
}
