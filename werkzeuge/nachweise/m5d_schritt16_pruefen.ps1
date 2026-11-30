# Nachweis-Skript fuer M5d, Schritt 16 ("Symbole, Anzeige in der Runde, Werkbank, Perks, Auswertung, Statistik").
# Prueft (versteckt und stumm, ohne die echten Dateien anzufassen):
#   1. Alle Symbole werden gelesen (assets\symbole), und kein Lauf verlangt ein Symbol, das fehlt
#   2. Bilder von Symbol-Uebersicht, Anzeige, Scoreboard, Werkbank, Loadout, Fortschritt, Statistik und Auswertung
#      in drei Aufloesungen (1280x720, 1920x1080, 2560x1440)
#   3. Die festen Aufnahmen ergeben dieselbe Pruefsumme des Spielkerns wie vor Schritt 16 (keine Regel hat sich
#      geaendert ausser den Perk-Plaetzen; die Aufnahmen benutzen keine Perks)
#   4. "Im Schiessstand testen" und zurueck: gleiche Waffe, gleicher Slot, gleicher Reiter, gleiche Drehung;
#      Bild vorher und nachher sind gleich
#   5. Perk-Plaetze im laufenden Spiel: Ein altes Loadout mit zwei Perks desselben Platzes behaelt den ersten
#   6. Echte Dateien (einstellungen.toml, spielstand.toml, bauten.toml) bleiben unveraendert
# (Ohne Umlaute geschrieben, damit jede PowerShell-Version die Datei richtig liest.)
$ErrorActionPreference = 'Stop'
$wurzel = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
Set-Location $wurzel
$milly = Join-Path $wurzel 'build\release\bin\milly.exe'
$aus = Join-Path $wurzel 'ergebnisse\m5d_nachweise\schritt16'
New-Item -ItemType Directory -Force -Path $aus | Out-Null

if (-not (Test-Path $milly)) {
    Write-Host "FEHLER: $milly fehlt. Bitte zuerst werkzeuge\bauen.bat release laufen lassen."
    exit 2
}

function DateiHash([string]$pfad) {
    if (-not (Test-Path $pfad)) { return '<fehlt>' }
    return (Get-FileHash -Algorithm SHA256 $pfad).Hash
}

$echte = @('einstellungen.toml', 'spielstand.toml', 'bauten.toml')
$vorherHash = @{}
foreach ($d in $echte) { $vorherHash[$d] = DateiHash (Join-Path $wurzel $d) }

$gesamt = 0
$bestanden = 0
function Pruefe([string]$name, [bool]$ok, [string]$info = '') {
    $script:gesamt++
    if ($ok) { $script:bestanden++ }
    $marke = if ($ok) { 'BESTANDEN' } else { 'FEHLER   ' }
    Write-Host ("[$marke] $name" + $(if ($info) { "  ($info)" } else { '' }))
}

function Starte([string[]]$argsListe) {
    $out = & $milly @argsListe 2>&1 | Out-String
    return [pscustomobject]@{ Code = $LASTEXITCODE; Text = $out }
}

# --- 1. Symbole ---
$symbolDateien = @(Get-ChildItem (Join-Path $wurzel 'assets\symbole') -Filter '*.svg')
$ordSym = Join-Path $aus 'symbole'
$r = Starte @('--test-bild', 'symbole', '--versteckt', '--stumm', '--fenster', '1920x1080', '--aufloesung', '1920x1080', '--ausgabe', $ordSym)
$gelesen = 0
if ($r.Text -match 'Symbole: (\d+) Dateien') { $gelesen = [int]$Matches[1] }
Pruefe 'Symbole: jede SVG-Datei wird gelesen' ($r.Code -eq 0 -and $gelesen -eq $symbolDateien.Count -and $gelesen -ge 100) "$gelesen von $($symbolDateien.Count) Dateien"
# Pflicht-Symbole aus PLAN.md (16.1): Waffen, Ausruestung, Slots, Wirkungen, Perks, Medaillen, Feuermodi, Schloss, NEU, Menue.
$pflicht = @('waffe_sturmgewehr', 'waffe_mp', 'waffe_schrotflinte', 'waffe_pistole', 'waffe_scharfschuetze',
    'kategorie_sturmgewehre', 'kategorie_maschinenpistolen', 'kategorie_schrotflinten', 'kategorie_scharfschuetzengewehre', 'kategorie_pistolen',
    'messer', 'granate_splitter', 'granate_blend', 'granate_rauch',
    'fass', 'kopfschuss', 'wandkill', 'platte', 'magazin',
    'slot_optik', 'slot_muendung', 'slot_lauf', 'slot_unterlauf', 'slot_magazin', 'slot_munition', 'slot_schaft', 'slot_griff',
    'slot_seitenschiene', 'slot_abzug', 'slot_umbau', 'slot_kosmetik', 'slot_anhaenger',
    'wert_schaden', 'wert_feuerrate', 'wert_reichweite', 'wert_rueckstoss', 'wert_streuung', 'wert_zielzeit', 'wert_tempo', 'wert_nachladen',
    'wert_gewicht', 'wert_lautstaerke',
    'perk_schnelle_haende', 'perk_sprintreflex', 'perk_plattenprofi', 'perk_granatenguertel', 'perk_munitionsgurt', 'perk_pluenderer',
    'perk_zaeh', 'perk_schwere_weste', 'perk_leisetreter',
    'medaille_kollateral', 'medaille_weitschuss', 'medaille_wandkill', 'medaille_kopfjaeger', 'medaille_lautlos', 'medaille_feuerwerk',
    'medaille_volltreffer', 'medaille_messers_schneide', 'medaille_in_bewegung', 'medaille_dosenoeffner',
    'feuer_auto', 'feuer_stoss', 'feuer_einzel', 'unterlauf_granatwerfer', 'unterlauf_schrot', 'schloss', 'neu',
    'menue_spielen', 'menue_werkbank', 'menue_fortschritt', 'menue_einstellungen', 'menue_beenden')
$fehlt = @($pflicht | Where-Object { -not (Test-Path (Join-Path $wurzel "assets\symbole\$_.svg")) })
Pruefe 'Symbole: alle in PLAN.md (16.1) verlangten sind da' ($fehlt.Count -eq 0) $(if ($fehlt.Count -eq 0) { "$($pflicht.Count) Pflicht-Symbole" } else { 'fehlt: ' + ($fehlt -join ', ') })

# --- 2. Bilder in drei Aufloesungen ---
$bildText = & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'm5d_schritt16_bilder.ps1') -Ziel nachher 2>&1 | Out-String
$bildCode = $LASTEXITCODE
$namen = @('symbole', 'werkbank', 'loadout', 'fortschritt', 'fortschritt_waffen', 'statistik', 'pause_fortschritt', 'auswertung', 'hud',
           'hud_kills', 'scoreboard')
$groessen = @('1280x720', '1920x1080', '2560x1440')
$da = 0
$zuKlein = @()
foreach ($g in $groessen) {
    foreach ($n in $namen) {
        $png = Join-Path $aus "nachher\$g\$n.png"
        if ((Test-Path $png) -and ((Get-Item $png).Length -gt 30000)) { $da++ } else { $zuKlein += "$g/$n" }
    }
}
$soll = $namen.Count * $groessen.Count
Pruefe "Bilder: $($namen.Count) Ansichten in drei Aufloesungen" ($bildCode -eq 0 -and $da -eq $soll) $(if ($da -eq $soll) { "$soll von $soll Bildern" } else { "$da von $soll; fehlt: " + ($zuKlein -join ', ') })
# In keinem dieser Laeufe darf ein Symbol gefehlt haben.
$fehlMeldungen = @(Get-ChildItem (Join-Path $aus 'nachher') -Recurse -Filter 'protokoll.txt' | Select-String -Pattern 'FEHLENDE SYMBOLE' -SimpleMatch)
$protokolle = @(Get-ChildItem (Join-Path $aus 'nachher') -Recurse -Filter 'protokoll.txt').Count
Pruefe 'Symbole: kein Lauf verlangt ein Symbol, das es nicht gibt' ($fehlMeldungen.Count -eq 0 -and $protokolle -ge 20) $(if ($fehlMeldungen.Count -eq 0) { "$protokolle Protokolle geprueft" } else { ($fehlMeldungen | Select-Object -First 1).Line })

# --- 3. Feste Aufnahmen: dieselbe Pruefsumme wie vor Schritt 16 ---
# Das Protokoll wird als UTF-8-Datei gelesen (die Ausgabe im Fenster kommt je nach Zeichensatz der Konsole anders an).
function Protokoll([string]$ordner) {
    $datei = Join-Path $ordner 'protokoll.txt'
    if (-not (Test-Path $datei)) { return '' }
    return [IO.File]::ReadAllText($datei, [Text.Encoding]::UTF8)
}
function PruefsummeVon([string]$auf, [string]$ordName) {
    $ordner = Join-Path $aus $ordName
    $r = Starte @('--abspielen', (Join-Path $wurzel $auf), '--versteckt', '--schnell', '--stumm', '--ausgabe', $ordner)
    if ($r.Code -eq 0 -and (Protokoll $ordner) -match 'fsumme des Spielkerns:\s+([0-9a-f]+)') { return $Matches[1] }
    return ''
}
$pKopf = PruefsummeVon 'werkzeuge\aufnahmen\kopfschuesse.txt' 'auf_kopf'
$pFass = PruefsummeVon 'werkzeuge\aufnahmen\fass_nah.txt' 'auf_fass'
# Die Soll-Werte wurden am 27.11.2026 nach den Balance-Aenderungen (150 Max-HP, Mega-Update) aktualisiert
# (vorher 24.11.2026: 233eb83b0be4ea82 und ae9373280ba7ac3e).
Pruefe 'Spielablauf unveraendert: feste Aufnahmen mit deterministischer Soll-Pruefsumme' ($pKopf -eq 'd9d863a701223223' -and $pFass -eq '61f7ab1c51030d43') "kopfschuesse=$pKopf, fass_nah=$pFass"

# --- 4. "Im Schiessstand testen" und zurueck ---
$ordTest = Join-Path $aus 'werkbank_test'
$kopien = Join-Path $ordTest 'kopien'
New-Item -ItemType Directory -Force $kopien | Out-Null
foreach ($d in $echte) { if (Test-Path (Join-Path $wurzel $d)) { Copy-Item (Join-Path $wurzel $d) (Join-Path $kopien $d) -Force } }
# Einmal vorstarten: Am ersten Start eines Tages zieht das Spiel die Aufgaben neu und speichert das (wie in Schritt 14).
$r = Starte @('--test-ablauf', 'werkbank_test', '--versteckt', '--stumm', '--fenster', '1920x1080', '--aufloesung', '1920x1080', '--saat', '7',
              '--fortschritt', (Join-Path $kopien 'spielstand.toml'), '--bauten', (Join-Path $kopien 'bauten.toml'),
              '--einstellungen', (Join-Path $kopien 'einstellungen.toml'), '--heute', (Get-Date -Format 'yyyy-MM-dd'), '--ausgabe', $ordTest)
$hin = ''; $zurueck = ''
$testText = Protokoll $ordTest
if ($testText -match 'stand testen: (Waffe [^\r\n]+)') { $hin = $Matches[1] }
if ($testText -match 'stand-Test: (Waffe [^\r\n]+)') { $zurueck = $Matches[1] }
$imStand = $testText -match 'Ablauf: im [^\r\n(]+\(Szene schiessstand, Test aktiv: ja'
$wiederOffen = $testText -match 'Werkbank offen: ja, im [^\r\n:]+: ja'
Pruefe '"Im Schiessstand testen": fuehrt auf den Schiessstand' ($r.Code -eq 0 -and $imStand) ''
Pruefe 'Zurueck an dieselbe Stelle: gleiche Waffe, gleicher Slot, gleicher Reiter, gleiche Drehung' ($hin -ne '' -and $hin -eq $zurueck -and $wiederOffen) $zurueck
$b1 = Join-Path $ordTest 'werkbank_test_1_vorher.png'
$b2 = Join-Path $ordTest 'werkbank_test_2_schiessstand.png'
$b3 = Join-Path $ordTest 'werkbank_test_3_nachher.png'
$alleDa = (Test-Path $b1) -and (Test-Path $b2) -and (Test-Path $b3)
# Die Werkstatt hinter den Tafeln ist nicht ganz starr (ein schwacher Lichtschein wandert), deshalb duerfen sich
# ein paar Bildpunkte unterscheiden (hoechstens 0,1 %); der Schiessstand dazwischen muss ein ganz anderes Bild sein.
function AbweichungProzent([string]$a, [string]$b) {
    $v = Starte @('--vergleiche', $a, $b)
    if ($v.Code -eq 0) { return 0.0 }
    if ($v.Text -match 'Abweichende Pixel: (\d+) von (\d+)') { return 100.0 * [double]$Matches[1] / [double]$Matches[2] }
    return 100.0
}
$ab13 = 100.0; $ab12 = 0.0
if ($alleDa) {
    $ab13 = AbweichungProzent $b1 $b3
    $ab12 = AbweichungProzent $b1 $b2
}
Pruefe 'Bildfolge: Werkbank vorher und nachher gleich, der Schiessstand dazwischen ein anderes Bild (Gegenprobe)' ($alleDa -and $ab13 -le 0.1 -and $ab12 -ge 20.0) ("vorher/nachher: {0:N4} % der Bildpunkte anders; vorher/Schiessstand: {1:N1} %" -f $ab13, $ab12)

# --- 5. Perk-Plaetze im laufenden Spiel ---
$r = Starte @('--szene', 'schiessstand', '--sandkasten', '--versteckt', '--schnell', '--stumm', '--ende-takt', '30',
              '--bau', 'primaer=mp;perks=schnelle_haende,plattenprofi,zaeh', '--ausgabe', (Join-Path $aus 'perk_alt'))
$perkOk = $r.Text -match 'Loadout: primaer=mp;perks=schnelle_haende,zaeh'
Pruefe 'Perk-Plaetze: altes Loadout mit zwei Perks desselben Platzes behaelt den ersten' ($r.Code -eq 0 -and $perkOk) $(if ($r.Text -match '(Loadout: [^\r\n]+)') { $Matches[1] } else { 'keine Loadout-Zeile' })
$r = Starte @('--szene', 'schiessstand', '--sandkasten', '--versteckt', '--schnell', '--stumm', '--ende-takt', '30',
              '--bau', 'primaer=mp;perks=zaeh,pluenderer,sprintreflex', '--ausgabe', (Join-Path $aus 'perk_reihenfolge'))
$perkOk2 = $r.Text -match 'Loadout: primaer=mp;perks=sprintreflex,pluenderer,zaeh'
Pruefe 'Perk-Plaetze: Jeder Perk rueckt auf seinen Platz (Tempo, Ausruestung, Ueberleben)' ($r.Code -eq 0 -and $perkOk2) $(if ($r.Text -match '(Loadout: [^\r\n]+)') { $Matches[1] } else { 'keine Loadout-Zeile' })

# --- 6. Echte Dateien unveraendert ---
$geaendert = @()
foreach ($d in $echte) { if ((DateiHash (Join-Path $wurzel $d)) -ne $vorherHash[$d]) { $geaendert += $d } }
Pruefe 'Echte Dateien des Spielers unveraendert' ($geaendert.Count -eq 0) $(if ($geaendert.Count -eq 0) { 'einstellungen.toml, spielstand.toml, bauten.toml' } else { 'geaendert: ' + ($geaendert -join ', ') })

Write-Host ''
Write-Host "Schritt 16: $bestanden von $gesamt bestanden"
if ($bestanden -ne $gesamt) { exit 1 }
exit 0
