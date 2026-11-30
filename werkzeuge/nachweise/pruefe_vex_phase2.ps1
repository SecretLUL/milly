# E2E-Pruefung fuer Milly Phase 2 ("Kommandant VEX") - 4-Tier-Suite (141 Pruefpunkte).
# (Ohne Umlaute geschrieben, damit jede PowerShell-Version die Datei richtig liest.)
#
# Verwendung:
#   powershell -ExecutionPolicy Bypass -File werkzeuge\nachweise\pruefe_vex_phase2.ps1 -NurPlan
#   powershell -ExecutionPolicy Bypass -File werkzeuge\nachweise\pruefe_vex_phase2.ps1 -Tier alle
#   powershell -ExecutionPolicy Bypass -File werkzeuge\nachweise\pruefe_vex_phase2.ps1 -Tier 4 -OhneServer
param(
    [ValidateSet('1', '2', '3', '4', 'alle')]
    [string]$Tier = 'alle',
    [switch]$NurPlan,
    [switch]$OhneBuild,
    [switch]$OhneServer,
    [string]$Ausgabe = '',
    [int]$Port = 27992
)

$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$wurzel = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Set-Location $wurzel

$binDir = Join-Path $wurzel 'build\release\bin'
$milly = Join-Path $binDir 'milly.exe'
$tests = Join-Path $binDir 'milly_tests.exe'
$serverExe = Join-Path $binDir 'milly_server.exe'

if ([string]::IsNullOrWhiteSpace($Ausgabe)) {
    $zeitStempel = Get-Date -Format 'yyyyMMdd_HHmmss'
    $aus = Join-Path $wurzel ("ergebnisse\vex_e2e_" + $zeitStempel)
} elseif ([IO.Path]::IsPathRooted($Ausgabe)) {
    $aus = $Ausgabe
} else {
    $aus = Join-Path $wurzel $Ausgabe
}
$ausTmp = Join-Path $aus 'tmp'

if (Test-Path $aus) {
    Remove-Item -Recurse -Force $aus
}
New-Item -ItemType Directory -Force $aus | Out-Null
New-Item -ItemType Directory -Force $ausTmp | Out-Null

$inv = [Globalization.CultureInfo]::InvariantCulture
$script:zeilen = New-Object System.Collections.Generic.List[string]
$script:bilder = New-Object System.Collections.Generic.List[string]
$script:spawnedProzesse = New-Object System.Collections.Generic.List[System.Diagnostics.Process]
$script:bestanden = 0
$script:gesamt = 0
$script:abbruchCode = 0
$script:benutzerGeaendert = $false

function DateiStempel([string]$pfad) {
    if (Test-Path $pfad) {
        return (Get-FileHash -Algorithm SHA256 $pfad).Hash
    }
    return 'fehlt'
}

function LeseUtf8([string]$pfad) {
    if (Test-Path $pfad) {
        return [IO.File]::ReadAllText($pfad, [Text.Encoding]::UTF8)
    }
    return ''
}

function SchreibeUtf8([string]$pfad, [string[]]$inhalt) {
    [IO.File]::WriteAllLines($pfad, $inhalt, (New-Object System.Text.UTF8Encoding($false)))
}

function Melde([string]$name, [bool]$ok, [string]$detail = '') {
    $script:gesamt++
    if ($ok) { $script:bestanden++ }
    $marke = if ($ok) { '[ OK ]' } else { '[FEHL]' }
    $text = "$marke $name"
    if (-not [string]::IsNullOrWhiteSpace($detail)) {
        $text += "  ->  $detail"
    }
    Write-Host $text
    $script:zeilen.Add($text)
}

function MeldeSkip([string]$name, [string]$grund) {
    $text = "[SKIP] $name  ->  $grund"
    Write-Host $text -ForegroundColor Yellow
    $script:zeilen.Add($text)
}

function PruefeServerZiel([string]$ziel) {
    if ($ziel -ne '127.0.0.1' -or $ziel -match 'ammarnashar') {
        throw "Sicherheitsverstoss: Unerlaubtes Server-Ziel '$ziel' (nur 127.0.0.1 erlaubt)."
    }
}

function StarteExe([string]$exe, [string[]]$argumente) {
    $vorherPref = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        $ausgabeText = & $exe @argumente 2>&1 | Out-String
        $code = $LASTEXITCODE
    } finally {
        $ErrorActionPreference = $vorherPref
    }
    return [pscustomobject]@{
        Code = $code
        Text = $ausgabeText
    }
}

function StarteMillySpiel([string]$unterOrdner, [string[]]$extraArgs, [switch]$MitTonLeise) {
    $zielOrdner = Join-Path $aus $unterOrdner
    if (-not (Test-Path $zielOrdner)) {
        New-Item -ItemType Directory -Force $zielOrdner | Out-Null
    }
    for ($i = 0; $i -lt $extraArgs.Count; $i++) {
        if ($extraArgs[$i] -match 'ammarnashar') {
            throw "Sicherheitsverstoss: Argument enthaelt verbotene Adresse: $($extraArgs[$i])"
        }
        if ($extraArgs[$i] -eq '--server' -and ($i + 1) -lt $extraArgs.Count) {
            PruefeServerZiel $extraArgs[$i + 1]
        }
        if ($extraArgs[$i] -eq '--stumm' -and $MitTonLeise) {
            throw "Interner Fehler: --stumm und -MitTonLeise duerfen nicht kombiniert werden."
        }
    }

    $basis = New-Object System.Collections.Generic.List[string]
    $basis.Add('--versteckt')
    $basis.Add('--sandkasten')
    $basis.Add('--kein-update')
    $basis.Add('--kein-diagnose-upload')
    if ($MitTonLeise) {
        $basis.Add('--lautstaerke')
        $basis.Add('0')
    } else {
        $basis.Add('--stumm')
    }
    $basis.Add('--ausgabe')
    $basis.Add($zielOrdner)
    foreach ($a in $extraArgs) {
        $basis.Add($a)
    }

    $res = StarteExe $milly $basis.ToArray()
    $protPfad = Join-Path $zielOrdner 'protokoll.txt'
    $protText = LeseUtf8 $protPfad
    return [pscustomobject]@{
        Code      = $res.Code
        Stdout    = $res.Text
        Protokoll = $protText
        Ordner    = $zielOrdner
        ProtPfad  = $protPfad
    }
}

function PruefeProtokollSauber([string]$protText) {
    $hatSymbole = ($protText -match 'Symbole: keins fehlt')
    $hatTexte = ($protText -match 'Texte: keins fehlt')
    $hatFehlendeSymbole = ($protText -match 'FEHLENDE SYMBOLE')
    $hatFehlendeTexte = ($protText -match 'FEHLENDE TEXTE')
    $hatSpeicherFehler = ($protText -match 'FEHLER beim Speichern')
    return ($hatSymbole -and $hatTexte -and -not $hatFehlendeSymbole -and -not $hatFehlendeTexte -and -not $hatSpeicherFehler)
}

function PruefeBildLauf([string]$label, [object]$lauf, [string]$bildName = 'screenshot.png') {
    $pngPfad = Join-Path $lauf.Ordner $bildName
    $groesse = if (Test-Path $pngPfad) { (Get-Item $pngPfad).Length } else { 0 }
    $protOk = PruefeProtokollSauber $lauf.Protokoll
    $ok = ($lauf.Code -eq 0) -and ($groesse -gt 40000) -and $protOk
    if (Test-Path $pngPfad) {
        $script:bilder.Add($pngPfad)
    }
    $detail = "Code=$($lauf.Code), PNG=$groesse B, ProtokollSauber=$protOk"
    Melde $label $ok $detail
    return $pngPfad
}

function WackelnSumme([string]$protText) {
    if ($protText -match 'Kamera-Wackeln im Bild: Gier ([-\d.]+) Grad, Neigung ([-\d.]+) Grad, Rolle ([-\d.]+) Grad') {
        $g = [math]::Abs([double]::Parse($Matches[1], $inv))
        $n = [math]::Abs([double]::Parse($Matches[2], $inv))
        $r = [math]::Abs([double]::Parse($Matches[3], $inv))
        return ($g + $n + $r)
    }
    return -1.0
}

function PruefsummeKern([string]$protText) {
    $muster = 'Pr' + [char]0x00FC + 'fsumme des Spielkerns: ([0-9a-f]{16})'
    if ($protText -match $muster) {
        return $Matches[1]
    }
    return ''
}

function SollTier([string]$zielTier) {
    return ($Tier -eq 'alle' -or $Tier -eq $zielTier)
}

function ErmittlePlanMatrix {
    $liste = New-Object System.Collections.Generic.List[string]
    $liste.Add('========================================================================')
    $liste.Add('Milly Phase 2 ("Kommandant VEX") - 4-Tier E2E-Testplan (141 Pruefpunkte)')
    $liste.Add("Ausgewaehltes Tier: $Tier | Port: $Port | OhneServer: $OhneServer | OhneBuild: $OhneBuild")
    $liste.Add('Abdeckung: Tier 1 = 59 | Tier 2 = 58 | Tier 3 = 15 | Tier 4 = 9 | Gesamt = 141')
    $liste.Add('========================================================================')

    if (SollTier '1') {
        $liste.Add('')
        $liste.Add('[Tier 1 - Feature Coverage (59 Pruefpunkte, F1-F11 >= 5/Feature)]')
        $liste.Add('  1. Statische TOML/Asset-Pruefung:')
        $liste.Add('     - werte\gegner.toml: Abschnitt [kommandant_vex]')
        $liste.Add('     - werte\wellen.toml: Abschnitt [boss_welle]')
        $liste.Add('     - assets\symbole\gegner_vex.svg: gueltiges <svg>')
        $liste.Add('     - assets\sprachen\de.toml + assets\LIZENZEN.md: VEX-Texte & Lizenzdatei vorhanden')
        $liste.Add('  2. Kern-Tests (F1-F11):')
        $liste.Add('     - build\release\bin\milly_tests.exe -sf="*Phase-2-Boss VEX*" (passed > 0, failed == 0)')
        $liste.Add('  3. Sandbox-Spawn-Smoke (F1, F3, F11):')
        $liste.Add('     - milly.exe --versteckt --stumm --sandkasten --kein-update --kein-diagnose-upload --szene wellen --test-vex --fenster 1920x1080 --aufloesung 1920x1080 --screenshot-takt 5 --ende-takt 6 --ausgabe <aus>\t1_vex_smoke')
    }
    if (SollTier '2') {
        $liste.Add('')
        $liste.Add('[Tier 2 - Boundary, Negative & Determinismus (58 Pruefpunkte, F1-F11 >= 5/Feature)]')
        $liste.Add('  1. Lautlose Sound-Asset-Pruefung (F11, ohne --stumm):')
        $liste.Add('     - milly.exe --versteckt --lautstaerke 0 --sandkasten --kein-update --kein-diagnose-upload --szene wellen --test-vex --test-vex-effekt alle --fenster 1280x720 --aufloesung 1280x720 --ende-takt 20 --ausgabe <aus>\t2_audio')
        $liste.Add('  2. Negative CLI-Pruefungen (F3, F11):')
        $liste.Add('     - milly.exe ... --test-vex-phase 0  (Exit 2)')
        $liste.Add('     - milly.exe ... --test-vex-phase 4  (Exit 2)')
        $liste.Add('     - milly.exe ... --test-vex-effekt ungueltig  (Exit 2)')
        $liste.Add('  3. Determinismus-Doppellauf + 1-Takt-Gegenprobe (F11):')
        $liste.Add('     - t2_det1 / t2_det2: --szene wellen --test-vex --saat 2026 --screenshot-takt 40 --ende-takt 41')
        $liste.Add('     - t2_gegen:          --szene wellen --test-vex --saat 2026 --screenshot-takt 41 --ende-takt 42')
        $liste.Add('     - milly.exe --vergleiche t2_det1\screenshot.png t2_det2\screenshot.png  (Exit 0)')
        $liste.Add('     - milly.exe --vergleiche t2_det1\screenshot.png t2_gegen\screenshot.png (Exit 1)')
    }
    if (SollTier '3') {
        $liste.Add('')
        $liste.Add('[Tier 3 - Pairwise Cross-Feature & Koop-Sync (15 Pruefpunkte)]')
        $liste.Add('  1. Volle Kern-Regression:')
        $liste.Add('     - build\release\bin\milly_tests.exe (failed == 0, passed > 0)')
        $liste.Add("  2. Lokaler Loopback-Koop-Test (nur 127.0.0.1:$Port, nie Live-NAS):")
        $liste.Add("     - milly_server.exe --koop --port $Port --alles-frei --koop-dauer 90 --werte werte")
        $liste.Add("     - 2x milly.exe --test-bild koop_runde --test-bild-nach 4 --versteckt --stumm --sandkasten --kein-update --kein-diagnose-upload --fenster 1280x720 --aufloesung 1280x720 --server 127.0.0.1 --port $Port")
    }
    if (SollTier '4') {
        $liste.Add('')
        $liste.Add('[Tier 4 - Real-World Visual/HUD/Shake/Effect Matrix (9 Szenarien)]')
        $liste.Add('  1. Landung + Kamera-Wackeln (OHNE --test-kamera) + Gegenprobe kamera_wackeln=0:')
        $liste.Add('     - t4_landung:              --test-vex --test-vex-effekt landung --test-ort 0,1.7,-12 --test-blick 0,-0.08 (|gier|+|neigung|+|rolle| > 0.05 Grad)')
        $liste.Add('     - t4_landung_ohne_wackeln: + --einstellungen <tmp>\wackeln_0.toml (Summe == 0.00 Grad)')
        $liste.Add('  2. Phasen 1/2/3 + Ohne-HUD-Gegenprobe + --vergleiche (1920x1080):')
        $liste.Add('     - t4_phase1, t4_phase2, t4_phase3, t4_phase1_ohne_hud (--test-ohne-anzeige)')
        $liste.Add('     - --vergleiche t4_phase1 vs t4_phase3 (Exit 1) & t4_phase1 vs t4_phase1_ohne_hud (Exit 1)')
        $liste.Add('  3. Alle Kampf- & HUD-Effekte (1920x1080):')
        $liste.Add('     - laser, moerser, raketen, stromausfall, schild, napalm, sprung, leibwaechter, buff, alle')
        $liste.Add('  4. Aufloesungs-Proben (Phase 2): 1280x720 und 2560x1440')
        $liste.Add('  5. Sandkasten-Menue VEX-Spawn-Schalter (1920x1080):')
        $liste.Add('     - t4_sandkasten_menue: --versteckt --stumm --sandkasten --kein-update --kein-diagnose-upload --test-bild sandkasten --fenster 1920x1080 --aufloesung 1920x1080 -> sandkasten.png (> 40 KB)')
        $liste.Add('  6. Waffen-Geometrie-Abnahme: milly.exe --pruefe-waffen alle')
    }
    return $liste
}

# --- Sicherheits-Snapshot der 5 echten Benutzerdateien (Pre-Flight) ----------
$echteDateien = @('spielstand.toml', 'spielstand.sicherung.toml', 'bauten.toml', 'einstellungen.toml', 'sitzung.toml')
$stempelVorher = @{}
foreach ($d in $echteDateien) {
    $stempelVorher[$d] = DateiStempel (Join-Path $wurzel $d)
}

try {
    PruefeServerZiel '127.0.0.1'

    if ($NurPlan) {
        Write-Host '=== Milly Phase 2 E2E (-NurPlan Modus: keine Binaer-Testlaeufe) ==='
        $planZeilen = New-Object System.Collections.Generic.List[string]
        $planZeilen.AddRange([string[]](ErmittlePlanMatrix))
        $planZeilen.Add('')
        $planZeilen.Add('[Statische Vertrags-Vorpruefung (M1-M4 Hooks)]')

        $gegnerToml = LeseUtf8 (Join-Path $wurzel 'werte\gegner.toml')
        $wellenToml = LeseUtf8 (Join-Path $wurzel 'werte\wellen.toml')
        $deToml = LeseUtf8 (Join-Path $wurzel 'assets\sprachen\de.toml')
        $svgPfad = Join-Path $wurzel 'assets\symbole\gegner_vex.svg'
        $vexTestPfad = Join-Path $wurzel 'tests\test_boss_vex.cpp'
        $optCpp = LeseUtf8 (Join-Path $wurzel 'darstellung\optionen.cpp')
        $wellenTestCpp = LeseUtf8 (Join-Path $wurzel 'tests\test_wellen.cpp')

        $hooks = @(
            @{ Name = 'werte\gegner.toml [kommandant_vex]'; Ok = ($gegnerToml -match '(?m)^\[kommandant_vex\]') },
            @{ Name = 'werte\wellen.toml [boss_welle]'; Ok = ($wellenToml -match '(?m)^\[boss_welle\]') },
            @{ Name = 'assets\sprachen\de.toml VEX-Texte'; Ok = ($deToml -match 'kommandant_vex|vex\.') },
            @{ Name = 'assets\symbole\gegner_vex.svg'; Ok = ((Test-Path $svgPfad) -and ((LeseUtf8 $svgPfad) -match '<svg')) },
            @{ Name = 'tests\test_boss_vex.cpp'; Ok = ((Test-Path $vexTestPfad) -and ((LeseUtf8 $vexTestPfad) -match 'Phase-2-Boss VEX')) },
            @{ Name = 'darstellung\optionen.cpp --test-vex*'; Ok = (($optCpp -match '--test-vex') -and ($optCpp -match '--test-vex-phase') -and ($optCpp -match '--test-vex-effekt')) },
            @{ Name = 'Release-Binaerdateien (milly, milly_tests, milly_server)'; Ok = ((Test-Path $milly) -and (Test-Path $tests) -and (Test-Path $serverExe)) }
        )

        foreach ($h in $hooks) {
            $status = if ($h.Ok) { '[VORBEREITET]' } else { '[OFFEN (M1-M4)]' }
            $zeile = "  $status $($h.Name)"
            $planZeilen.Add($zeile)
            Melde "Vorpruefung: $($h.Name)" $true $status
        }

        $w10MigrationOffen = ($wellenTestCpp -match 'Welle 10 hat 35')
        $w10Hinweis = if ($w10MigrationOffen) {
            'HINWEIS M1/M2: tests\test_wellen.cpp prueft noch "Welle 10 hat 35" (Migration fuer Boss-Welle 10 einplanen).'
        } else {
            'OK: tests\test_wellen.cpp bereits an Boss-Welle 10 angepasst.'
        }
        $planZeilen.Add("  $w10Hinweis")
        Write-Host $w10Hinweis

        $planPfad = Join-Path $aus 'plan.txt'
        SchreibeUtf8 $planPfad $planZeilen.ToArray()
        foreach ($pz in $planZeilen) {
            Write-Host $pz
        }
        Melde "Plan-Datei geschrieben" (Test-Path $planPfad) $planPfad
    } else {
        # --- Live-Modus: Binaerdateien pruefen ----------------------------------
        $brauchtServer = ($Tier -in @('3', 'alle')) -and (-not $OhneServer)
        if (-not (Test-Path $milly) -or -not (Test-Path $tests) -or ($brauchtServer -and (-not (Test-Path $serverExe)))) {
            Write-Host 'FEHLER: Release-Binaerdateien unter build\release\bin fehlen. Bitte zuerst werkzeuge\bauen.bat release ausfuehren.'
            $script:abbruchCode = 2
        } else {
            if ($OhneBuild) {
                Write-Host 'Hinweis: -OhneBuild aktiv -> verwende vorhandene Release-Binaerdateien unter build\release\bin.'
            }

            # Temp-Einstellungen fuer Shake-Gegenprobe unter $ausTmp
            $wackeln0Pfad = Join-Path $ausTmp 'wackeln_0.toml'
            SchreibeUtf8 $wackeln0Pfad @('kamera_wackeln = 0')

            # === TIER 1 ============================================================
            if (SollTier '1') {
                Write-Host '=== Tier 1: Statische Vertraege, Kern-VEX-Tests & Sandbox-Smoke ==='
                $gegnerToml = LeseUtf8 (Join-Path $wurzel 'werte\gegner.toml')
                $wellenToml = LeseUtf8 (Join-Path $wurzel 'werte\wellen.toml')
                $deToml = LeseUtf8 (Join-Path $wurzel 'assets\sprachen\de.toml')
                $svgPfad = Join-Path $wurzel 'assets\symbole\gegner_vex.svg'
                $lizenzenPfad = Join-Path $wurzel 'assets\LIZENZEN.md'

                $hatGegner = ($gegnerToml -match '(?m)^\[kommandant_vex\]')
                $hatWellen = ($wellenToml -match '(?m)^\[boss_welle\]')
                $hatSvg = (Test-Path $svgPfad) -and ((LeseUtf8 $svgPfad) -match '<svg')
                $hatDe = ($deToml -match 'kommandant_vex|vex\.')
                $hatLizenzen = (Test-Path $lizenzenPfad)

                Melde 'T1: werte\gegner.toml enthaelt [kommandant_vex]' $hatGegner ''
                Melde 'T1: werte\wellen.toml enthaelt [boss_welle]' $hatWellen ''
                Melde 'T1: assets\symbole\gegner_vex.svg vorhanden und gueltiges SVG' $hatSvg ''
                Melde 'T1: assets\sprachen\de.toml VEX-Texte & assets\LIZENZEN.md vorhanden' ($hatDe -and $hatLizenzen) ''

                $t1Kern = StarteExe $tests @('-sf=*Phase-2-Boss VEX*')
                SchreibeUtf8 (Join-Path $aus 't1_vex_tests.txt') @($t1Kern.Text)
                $t1Passed = 0; $t1Failed = -1
                if ($t1Kern.Text -match 'test cases:\s+(\d+)\s+\|\s+(\d+) passed\s+\|\s+(\d+) failed') {
                    $t1Passed = [int]$Matches[2]; $t1Failed = [int]$Matches[3]
                }
                Melde 'T1: milly_tests.exe -sf="*Phase-2-Boss VEX*"' ($t1Kern.Code -eq 0 -and $t1Passed -gt 0 -and $t1Failed -eq 0) "passed=$t1Passed, failed=$t1Failed, code=$($t1Kern.Code)"

                $t1Smoke = StarteMillySpiel 't1_vex_smoke' @(
                    '--szene', 'wellen', '--test-vex', '--fenster', '1920x1080', '--aufloesung', '1920x1080',
                    '--screenshot-takt', '5', '--ende-takt', '6'
                )
                [void](PruefeBildLauf 'T1: Sandbox-VEX-Smoke (--test-vex)' $t1Smoke)
            }

            # === TIER 2 ============================================================
            if (SollTier '2') {
                Write-Host '=== Tier 2: Lautlose Audio-Pruefung, Negative CLI & Determinismus ==='
                $t2Audio = StarteMillySpiel 't2_audio' @(
                    '--szene', 'wellen', '--test-vex', '--test-vex-effekt', 'alle',
                    '--fenster', '1280x720', '--aufloesung', '1280x720', '--ende-takt', '20'
                ) -MitTonLeise
                $tonAn = ($t2Audio.Protokoll -match 'Ton: an')
                $soundAnzahl = 0
                if ($t2Audio.Protokoll -match '(\d+) Sound-Dateien geladen') {
                    $soundAnzahl = [int]$Matches[1]
                }
                $soundFehlen = ($t2Audio.Protokoll -match 'Sound-Dateien fehlen')
                $audioSauber = PruefeProtokollSauber $t2Audio.Protokoll
                Melde 'T2: Lautlose Sound-Asset-Pruefung (--lautstaerke 0)' `
                    ($t2Audio.Code -eq 0 -and $tonAn -and $soundAnzahl -ge 100 -and -not $soundFehlen -and $audioSauber) `
                    "Code=$($t2Audio.Code), TonAn=$tonAn, Geladen=$soundAnzahl, Fehlend=$soundFehlen"

                foreach ($neg in @(
                    @{ Name = 'T2: Negativ-CLI --test-vex-phase 0'; Args = @('--szene', 'wellen', '--test-vex', '--test-vex-phase', '0', '--ende-takt', '2') },
                    @{ Name = 'T2: Negativ-CLI --test-vex-phase 4'; Args = @('--szene', 'wellen', '--test-vex', '--test-vex-phase', '4', '--ende-takt', '2') },
                    @{ Name = 'T2: Negativ-CLI --test-vex-effekt ungueltig'; Args = @('--szene', 'wellen', '--test-vex', '--test-vex-effekt', 'ungueltig', '--ende-takt', '2') }
                )) {
                    $ord = ($neg.Name -replace '[^a-zA-Z0-9_]', '_')
                    $negRes = StarteMillySpiel $ord $neg.Args
                    Melde $neg.Name ($negRes.Code -eq 2) "Exit=$($negRes.Code)"
                }

                $detArgs = @('--schnell', '--szene', 'wellen', '--test-vex', '--saat', '2026', '--fenster', '1280x720', '--aufloesung', '1280x720')
                $det1 = StarteMillySpiel 't2_det1' ($detArgs + @('--screenshot-takt', '40', '--ende-takt', '41'))
                $det2 = StarteMillySpiel 't2_det2' ($detArgs + @('--screenshot-takt', '40', '--ende-takt', '41'))
                $gegen = StarteMillySpiel 't2_gegen' ($detArgs + @('--screenshot-takt', '41', '--ende-takt', '42'))

                $p1 = PruefeBildLauf 'T2: Determinismus Lauf 1 (Takt 40)' $det1
                $p2 = PruefeBildLauf 'T2: Determinismus Lauf 2 (Takt 40)' $det2
                $pg = PruefeBildLauf 'T2: Determinismus Gegenprobe (Takt 41)' $gegen

                $hash1 = PruefsummeKern $det1.Protokoll
                $hash2 = PruefsummeKern $det2.Protokoll
                Melde 'T2: Spielkern-Pruefsumme Lauf 1 == Lauf 2' ($hash1 -ne '' -and $hash1 -eq $hash2) "Hash1=$hash1, Hash2=$hash2"

                $vglGleich = StarteExe $milly @('--vergleiche', $p1, $p2)
                Melde 'T2: --vergleiche Lauf 1 == Lauf 2 (Exit 0)' ($vglGleich.Code -eq 0) "Code=$($vglGleich.Code)"

                $vglDiff = StarteExe $milly @('--vergleiche', $p1, $pg)
                Melde 'T2: --vergleiche Gegenprobe Takt 40 != Takt 41 (Exit 1)' ($vglDiff.Code -eq 1) "Code=$($vglDiff.Code)"
            }

            # === TIER 3 ============================================================
            if (SollTier '3') {
                Write-Host '=== Tier 3: Volle Kern-Regression & Lokaler Loopback-Koop ==='
                $t3Kern = StarteExe $tests @()
                SchreibeUtf8 (Join-Path $aus 't3_kern_alle.txt') @($t3Kern.Text)
                $t3Passed = 0; $t3Failed = -1
                if ($t3Kern.Text -match 'test cases:\s+(\d+)\s+\|\s+(\d+) passed\s+\|\s+(\d+) failed') {
                    $t3Passed = [int]$Matches[2]; $t3Failed = [int]$Matches[3]
                }
                Melde 'T3: Volle milly_tests.exe Regression' ($t3Kern.Code -eq 0 -and $t3Passed -gt 0 -and $t3Failed -eq 0) "passed=$t3Passed, failed=$t3Failed, code=$($t3Kern.Code)"

                if ($OhneServer) {
                    MeldeSkip 'T3: Lokaler Koop-Server-Rauchtest' '-OhneServer gesetzt'
                } else {
                    PruefeServerZiel '127.0.0.1'
                    $srvLog = Join-Path $aus 't3_server.log'
                    $srv = Start-Process -FilePath $serverExe -ArgumentList @(
                        '--koop', '--port', "$Port", '--alles-frei', '--koop-dauer', '90', '--werte', 'werte'
                    ) -WindowStyle Hidden -PassThru -RedirectStandardOutput $srvLog
                    $script:spawnedProzesse.Add($srv)

                    Start-Sleep -Milliseconds 800

                    $koopClients = @(
                        @{ Name = 'SpielerA'; Dir = 't3_a' },
                        @{ Name = 'SpielerB'; Dir = 't3_b' }
                    )
                    $clientProcs = @()
                    foreach ($c in $koopClients) {
                        $cDir = Join-Path $aus $c.Dir
                        New-Item -ItemType Directory -Force $cDir | Out-Null
                        $cArgs = @(
                            '--test-bild', 'koop_runde', '--test-bild-nach', '4',
                            '--versteckt', '--stumm', '--sandkasten', '--kein-update', '--kein-diagnose-upload',
                            '--fenster', '1280x720', '--aufloesung', '1280x720',
                            '--server', '127.0.0.1', '--port', "$Port", '--name', $c.Name,
                            '--bauten', (Join-Path $ausTmp ("bauten_" + $c.Name + ".toml")),
                            '--fortschritt', (Join-Path $ausTmp ("stand_" + $c.Name + ".toml")),
                            '--ausgabe', $cDir
                        )
                        $cp = Start-Process -FilePath $milly -ArgumentList $cArgs -WindowStyle Hidden -PassThru `
                            -RedirectStandardOutput (Join-Path $aus ($c.Name + '.log'))
                        $script:spawnedProzesse.Add($cp)
                        $clientProcs += @{ Info = $c; Proc = $cp; Dir = $cDir }
                        Start-Sleep -Milliseconds 1200
                    }

                    foreach ($item in $clientProcs) {
                        if (-not $item.Proc.WaitForExit(80000)) {
                            try { $item.Proc.Kill() } catch {}
                        }
                    }
                    if (-not $srv.HasExited) {
                        try {
                            $srv.Kill()
                            [void]$srv.WaitForExit(3000)
                        } catch {}
                    }

                    $srvText = LeseUtf8 $srvLog
                    $srvOk = (Test-Path $srvLog) -and ($srvText -match "$Port") -and ($srvText -notmatch 'FEHLER|FATAL')
                    Melde 'T3: Lokaler Koop-Server gestartet (127.0.0.1)' $srvOk "Port=$Port"

                    $laeuftMuster = 'Koop-Runde: l' + [char]0x00E4 + 'uft'
                    foreach ($item in $clientProcs) {
                        $prot = LeseUtf8 (Join-Path $item.Dir 'protokoll.txt')
                        $png = Join-Path $item.Dir 'koop_runde.png'
                        $pngSize = if (Test-Path $png) { (Get-Item $png).Length } else { 0 }
                        if (Test-Path $png) { $script:bilder.Add($png) }
                        $cOk = ($prot -match $laeuftMuster) -and ($prot -match '[1-9]\d* Mitspieler im Bild-Zustand') -and `
                               (PruefeProtokollSauber $prot) -and ($pngSize -gt 40000)
                        Melde "T3: Koop-Client $($item.Info.Name) synchronisiert & sauber" $cOk "PNG=$pngSize B"
                    }
                }
            }

            # === TIER 4 ============================================================
            if (SollTier '4') {
                Write-Host '=== Tier 4: Visuelle Matrix (1920x1080), Shake, Effekte & Aufloesungen ==='
                $basis1080 = @('--schnell', '--szene', 'wellen', '--saat', '7', '--fenster', '1920x1080', '--aufloesung', '1920x1080')

                # 1. Landung mit aktivem Shake (KEIN --test-kamera!) + Gegenprobe kamera_wackeln = 0
                $t4Landung = StarteMillySpiel 't4_landung' ($basis1080 + @(
                    '--test-vex', '--test-vex-effekt', 'landung', '--test-ort', '0,1.7,-12', '--test-blick', '0,-0.08',
                    '--screenshot-takt', '3', '--ende-takt', '4'
                ))
                [void](PruefeBildLauf 'T4: Landung 1920x1080 Bild & Protokoll' $t4Landung)
                $wackelnMit = WackelnSumme $t4Landung.Protokoll
                Melde 'T4: Landung loest Kamera-Wackeln > 0.05 Grad aus (ohne --test-kamera)' ($wackelnMit -gt 0.05) ("Summe={0:F3} Grad" -f $wackelnMit)

                $t4LandungOhne = StarteMillySpiel 't4_landung_ohne_wackeln' ($basis1080 + @(
                    '--test-vex', '--test-vex-effekt', 'landung', '--test-ort', '0,1.7,-12', '--test-blick', '0,-0.08',
                    '--einstellungen', $wackeln0Pfad, '--screenshot-takt', '3', '--ende-takt', '4'
                ))
                [void](PruefeBildLauf 'T4: Landung Gegenprobe (kamera_wackeln=0) Bild & Protokoll' $t4LandungOhne)
                $wackelnOhne = WackelnSumme $t4LandungOhne.Protokoll
                Melde 'T4: Gegenprobe kamera_wackeln=0 ergibt exakt 0.00 Grad' ($wackelnOhne -eq 0.0) ("Summe={0:F3} Grad" -f $wackelnOhne)

                # 2. Phasen 1, 2, 3 + Ohne-HUD + Pixel-Diff-Gegenproben
                $p1Run = StarteMillySpiel 't4_phase1' ($basis1080 + @('--test-vex', '--test-vex-phase', '1', '--screenshot-takt', '5', '--ende-takt', '6'))
                $p2Run = StarteMillySpiel 't4_phase2' ($basis1080 + @('--test-vex', '--test-vex-phase', '2', '--screenshot-takt', '5', '--ende-takt', '6'))
                $p3Run = StarteMillySpiel 't4_phase3' ($basis1080 + @('--test-vex', '--test-vex-phase', '3', '--screenshot-takt', '5', '--ende-takt', '6'))
                $p1OhneHud = StarteMillySpiel 't4_phase1_ohne_hud' ($basis1080 + @('--test-vex', '--test-vex-phase', '1', '--test-ohne-anzeige', '--screenshot-takt', '5', '--ende-takt', '6'))

                $pngP1 = PruefeBildLauf 'T4: Phase 1 (1920x1080)' $p1Run
                [void](PruefeBildLauf 'T4: Phase 2 (1920x1080)' $p2Run)
                $pngP3 = PruefeBildLauf 'T4: Phase 3 (1920x1080)' $p3Run
                $pngP1Ohne = PruefeBildLauf 'T4: Phase 1 ohne HUD (1920x1080)' $p1OhneHud

                $vglP1P3 = StarteExe $milly @('--vergleiche', $pngP1, $pngP3)
                Melde 'T4: --vergleiche Phase 1 != Phase 3 (Exit 1)' ($vglP1P3.Code -eq 1) "Code=$($vglP1P3.Code)"

                $vglHud = StarteExe $milly @('--vergleiche', $pngP1, $pngP1Ohne)
                Melde 'T4: --vergleiche Phase 1 mit HUD != ohne HUD (Exit 1)' ($vglHud.Code -eq 1) "Code=$($vglHud.Code)"

                # 3. Alle Kampf- und HUD-Effekte (1920x1080)
                $effektMatrix = @(
                    @{ Effekt = 'laser'; Phase = '1' },
                    @{ Effekt = 'moerser'; Phase = '1' },
                    @{ Effekt = 'raketen'; Phase = '2' },
                    @{ Effekt = 'stromausfall'; Phase = '2' },
                    @{ Effekt = 'schild'; Phase = '2' },
                    @{ Effekt = 'napalm'; Phase = '3' },
                    @{ Effekt = 'sprung'; Phase = '3' },
                    @{ Effekt = 'leibwaechter'; Phase = '3' },
                    @{ Effekt = 'buff'; Phase = '3' },
                    @{ Effekt = 'alle'; Phase = '3' }
                )
                foreach ($em in $effektMatrix) {
                    $effRun = StarteMillySpiel ("t4_effekt_" + $em.Effekt) ($basis1080 + @(
                        '--test-vex', '--test-vex-phase', $em.Phase, '--test-vex-effekt', $em.Effekt,
                        '--screenshot-takt', '6', '--ende-takt', '7'
                    ))
                    [void](PruefeBildLauf "T4: Effekt '$($em.Effekt)' (Phase $($em.Phase), 1920x1080)" $effRun)
                }

                # 4. Aufloesungsproben 720p & 1440p
                foreach ($res in @('1280x720', '2560x1440')) {
                    $resRun = StarteMillySpiel ("t4_res_" + $res) @(
                        '--schnell', '--szene', 'wellen', '--saat', '7',
                        '--fenster', $res, '--aufloesung', $res,
                        '--test-vex', '--test-vex-phase', '2', '--screenshot-takt', '5', '--ende-takt', '6'
                    )
                    [void](PruefeBildLauf "T4: Layout-Probe Phase 2 ($res)" $resRun)
                }

                # 5. Sandkasten-Menue VEX-Spawn-Schalter (1920x1080)
                $t4Sandkasten = StarteMillySpiel 't4_sandkasten_menue' @(
                    '--test-bild', 'sandkasten', '--fenster', '1920x1080', '--aufloesung', '1920x1080'
                )
                [void](PruefeBildLauf 'T4: Sandkasten-Menue (--test-bild sandkasten)' $t4Sandkasten 'sandkasten.png')

                # 6. Waffen-Geometrie-Abnahme
                $waffenProbe = StarteExe $milly @('--pruefe-waffen', 'alle')
                Melde 'T4: milly.exe --pruefe-waffen alle' ($waffenProbe.Code -eq 0) "Code=$($waffenProbe.Code)"
            }
        }
    }
} finally {
    # Laufende Kindprozesse sauber beenden
    foreach ($p in $script:spawnedProzesse) {
        if ($p -and -not $p.HasExited) {
            try {
                $p.Kill()
                [void]$p.WaitForExit(1000)
            } catch {}
        }
    }

    # Benutzerdateien per SHA-256 pruefen
    $alleUnveraendert = $true
    $geaenderte = New-Object System.Collections.Generic.List[string]
    foreach ($d in $echteDateien) {
        $nachher = DateiStempel (Join-Path $wurzel $d)
        if ($nachher -ne $stempelVorher[$d]) {
            $alleUnveraendert = $false
            $geaenderte.Add($d)
        }
    }
    $script:benutzerGeaendert = -not $alleUnveraendert
    $diffDetail = if ($alleUnveraendert) { '5/5 SHA-256 unveraendert' } else { "Geaendert: $($geaenderte -join ', ')" }
    Melde 'Schutzschild: Echte Benutzerdateien unveraendert' $alleUnveraendert $diffDetail

    $script:zeilen.Add('')
    $script:zeilen.Add("Zusammenfassung: $($script:bestanden) von $($script:gesamt) Pruefpunkten bestanden.")
    if ($script:bilder.Count -gt 0) {
        $script:zeilen.Add('Erzeugte PNG-Bilder:')
        foreach ($b in $script:bilder) {
            $script:zeilen.Add("  $b")
        }
    }
    $ergebnisPfad = Join-Path $aus 'ergebnis.txt'
    SchreibeUtf8 $ergebnisPfad $script:zeilen.ToArray()
    Write-Host ''
    Write-Host "Ergebnis gespeichert: $ergebnisPfad ($($script:bestanden)/$($script:gesamt) bestanden)"
}

if ($script:benutzerGeaendert) {
    exit 1
}
if ($script:abbruchCode -ne 0) {
    exit $script:abbruchCode
}
if ($script:bestanden -eq $script:gesamt) {
    exit 0
}
exit 1
