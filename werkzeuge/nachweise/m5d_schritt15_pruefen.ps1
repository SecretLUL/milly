# Nachweis-Skript für M5d, Schritt 15 („Einstellungen“).
# Prüft (versteckt und stumm, ohne die echten Dateien anzufassen):
#   1. Bilder aller vier Reiter (Steuerung, Bild, Ton, Anzeige), Tastenkonflikt-Warnung und Standard-Rückfrage
#   2. 15-Sekunden-Rückkehr nach Auflösungs-/Fensterwechsel als Bildfolge (5 Bilder)
#   3. Einstellungen überstehen Speichern + Neustart; eine alte einstellungen.toml wird weiter gelesen
#   4. Eine umbelegte Taste wirkt im Spiel (Gegenprobe: alte Taste wirkt nicht mehr); Aufnahmen behalten dieselbe Prüfsumme
#   5. Echte Dateien (einstellungen.toml, spielstand.toml, bauten.toml) bleiben unverändert
$ErrorActionPreference = 'Stop'
$wurzel = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$milly = Join-Path $wurzel 'build\release\bin\milly.exe'
$aus = Join-Path $wurzel 'ergebnisse\m5d_nachweise\schritt15'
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

# --- 1. Bilder aller vier Reiter + Konflikt + Standard-Rückfrage ---
$bilder = @(
    'einstellungen_steuerung',
    'einstellungen_bild',
    'einstellungen_ton',
    'einstellungen_anzeige',
    'einstellungen_konflikt',
    'einstellungen_standard'
)
foreach ($b in $bilder) {
    $ord = Join-Path $aus $b
    $r = Starte @('--test-bild', $b, '--versteckt', '--stumm', '--fenster', '1280x720', '--aufloesung', '1280x720',
                  '--saat', '7', '--test-bild-nach', '0.8', '--ausgabe', $ord)
    $png = Join-Path $ord "$b.png"
    $ok = ($r.Code -eq 0) -and (Test-Path $png) -and ((Get-Item $png).Length -gt 40000)
    Pruefe "Bild: $b" $ok $(if ($ok) { "$([math]::Round((Get-Item $png).Length / 1024)) KB" } else { "Code $($r.Code)" })
}

# --- 2. 15-Sekunden-Rückkehr als Bildfolge ---
$rkOrd = Join-Path $aus 'rueckkehr'
$rk = Starte @('--test-bild', 'rueckkehr', '--versteckt', '--stumm', '--fenster', '1280x720', '--aufloesung', '1280x720',
               '--saat', '7', '--ausgabe', $rkOrd)
$rkBilder = @(Get-ChildItem (Join-Path $rkOrd 'rueckkehr_*.png') -ErrorAction SilentlyContinue)
$rkStartOk = $rk.Text -match 'Bild der 15-s-R.ckkehr 0 \(direkt nach Umstellen, Modus=Fenster, 1920x1080'
$rkEndeOk = $rk.Text -match 'Bild der 15-s-R.ckkehr 4 \(automatisch zur.ckgesetzt, Modus=Randloses Fenster, 0x0, Rest=0\.0s\)'
Pruefe '15-Sekunden-Rückkehr: 5 Bilder und automatische Rückkehr auf Ausgangswert' ($rk.Code -eq 0 -and $rkBilder.Count -eq 5 -and $rkStartOk -and $rkEndeOk) "$($rkBilder.Count) Bilder"

# --- 3. Einstellungen überstehen Neustart + alte Datei wird weiter gelesen ---
$neuDatei = Join-Path $aus 'test_einstellungen_neu.toml'
@"
maus_empfindlichkeit = 1.75
ziel_empfindlichkeit = 0.85
maus_umkehren = true
zielen_umschalten = true
ducken_umschalten = true
sprinten_umschalten = true
taste_nachladen = "T"
taste_feuern = "K"
fenster_modus = "randlos"
aufloesung_breite = 1920
aufloesung_hoehe = 1080
helligkeit = 1.25
stumm_im_hintergrund = false
fadenkreuz_form = "t_form"
fadenkreuz_farbe = 7
fadenkreuz_groesse = 1.4
fadenkreuz_luecke = 0.6
fadenkreuz_punkt = false
fadenkreuz_dynamisch = false
fadenkreuz_umriss = false
fadenkreuz_umriss_dicke = 2.5
hitmarker = false
schadenszahlen = true
kill_feed = false
fortschrittsring = false
kamera_wackeln = 0.75
anzeige_groesse = 1.25
leistungs_anzeige = 2
"@ | Set-Content -Encoding UTF8 $neuDatei

# Lauf 1: liest und schreibt (beim Schließen des Menüs wird gespeichert)
$l1 = Starte @('--test-bild', 'einstellungen_anzeige', '--versteckt', '--stumm', '--fenster', '1280x720',
               '--aufloesung', '1280x720', '--test-bild-nach', '0.5', '--einstellungen', $neuDatei,
               '--ausgabe', (Join-Path $aus 'neustart_1'))
# Lauf 2: liest die gespeicherte Datei neu ein
$l2 = Starte @('--szene', 'schiessstand', '--versteckt', '--schnell', '--stumm', '--ende-takt', '5',
               '--einstellungen', $neuDatei, '--ausgabe', (Join-Path $aus 'neustart_2'))
$musterNeu = 'Einstellungen: Fenster=Randloses Fenster \(1920x1080\), Helligkeit=125%, MausUmk=an, Umschalt=\(an/an/an\), Nachladen=T, Fadenkreuz=T-Form/Magenta/140%/L60%/P0/D0/U0\(2\.5\), Hit=aus, Schaden=an, Feed=aus, Ring=aus, Wackeln=75%, HUD=125%, Leistung=FPS \+ Bildzeit \+ Ping, StummHG=aus'
Pruefe 'Neustart behält alle neuen Einstellungen (alle 4 Reiter)' ($l1.Code -eq 0 -and $l2.Code -eq 0 -and ($l2.Text -match $musterNeu)) ''

$altDatei = Join-Path $aus 'test_einstellungen_alt.toml'
@"
maus_empfindlichkeit = 0.5
sichtfeld = 105
fps_limit = 144
grafik_stufe = mittel
"@ | Set-Content -Encoding UTF8 $altDatei
$lAlt = Starte @('--szene', 'schiessstand', '--versteckt', '--schnell', '--stumm', '--ende-takt', '5',
                 '--einstellungen', $altDatei, '--ausgabe', (Join-Path $aus 'alt_datei'))
$altOk = ($lAlt.Code -eq 0) -and ($lAlt.Text -match 'Grafik: Stufe Mittel') -and
         ($lAlt.Text -match 'Nachladen=R, Fadenkreuz=Kreuz/Wei./100%/L100%/P1/D1/U1\(1\.0\), Hit=an, Schaden=aus, Feed=an, Ring=an, Wackeln=100%, HUD=100%, Leistung=Aus, StummHG=an')
Pruefe 'Alte einstellungen.toml wird weiter gelesen (neue Felder auf Standard)' $altOk ''

# --- 4. Umbelegte Taste wirkt im Spiel + Aufnahme behält dieselbe Prüfsumme ---
# Standardbelegung: Taste K (75) feuert NICHT.
$tStdK = Starte @('--szene', 'schiessstand', '--versteckt', '--schnell', '--stumm', '--ende-takt', '12',
                  '--test-taste-code', '75', '--ausgabe', (Join-Path $aus 'taste_std_k'))
# Umbelegte Datei (taste_feuern = "K"): Taste K (75) feuert!
$tNeuK = Starte @('--szene', 'schiessstand', '--versteckt', '--schnell', '--stumm', '--ende-takt', '12',
                  '--einstellungen', $neuDatei, '--test-taste-code', '75', '--ausgabe', (Join-Path $aus 'taste_neu_k'))
# Gegenprobe: Linksklick (1000) feuert mit der umbelegten Datei NICHT mehr!
$tNeuLmb = Starte @('--szene', 'schiessstand', '--versteckt', '--schnell', '--stumm', '--ende-takt', '12',
                    '--einstellungen', $neuDatei, '--test-taste-code', '1000', '--ausgabe', (Join-Path $aus 'taste_neu_lmb'))

function SchuesseAus([string]$txt) {
    if ($txt -match '(\d+) Sch.sse') { return [int]$Matches[1] }
    return -1
}
$sStdK = SchuesseAus $tStdK.Text
$sNeuK = SchuesseAus $tNeuK.Text
$sNeuLmb = SchuesseAus $tNeuLmb.Text
Pruefe 'Umbelegte Taste wirkt im Spiel (Feuern auf K: K feuert, Linksklick nicht mehr)' ($sStdK -eq 0 -and $sNeuK -gt 0 -and $sNeuLmb -eq 0) "Standard+K: $sStdK, Umbelegt+K: $sNeuK, Umbelegt+Linksklick: $sNeuLmb Schüsse"

# Aufnahme mit Standard-Tasten vs. umbelegten Tasten -> exakt dieselbe Prüfsumme!
$aufKopf = Join-Path $wurzel 'werkzeuge\aufnahmen\kopfschuesse.txt'
$aufFass = Join-Path $wurzel 'werkzeuge\aufnahmen\fass_nah.txt'
function PruefsummeVon([string]$auf, [string[]]$extra, [string]$ordName) {
    $r = Starte (@('--abspielen', $auf, '--versteckt', '--schnell', '--stumm', '--ausgabe', (Join-Path $aus $ordName)) + $extra)
    if ($r.Code -eq 0 -and $r.Text -match 'Pr.fsumme des Spielkerns:\s+([0-9a-f]+)') { return $Matches[1] }
    return ''
}
$pKopfStd = PruefsummeVon $aufKopf @() 'auf_kopf_std'
$pKopfNeu = PruefsummeVon $aufKopf @('--einstellungen', $neuDatei) 'auf_kopf_neu'
$pFassStd = PruefsummeVon $aufFass @() 'auf_fass_std'
$pFassNeu = PruefsummeVon $aufFass @('--einstellungen', $neuDatei) 'auf_fass_neu'
Pruefe 'Aufnahmen laufen mit umbelegten Tasten mit derselben Prüfsumme ab' ($pKopfStd -ne '' -and $pKopfStd -eq $pKopfNeu -and $pFassStd -ne '' -and $pFassStd -eq $pFassNeu) "kopfschuesse=$pKopfNeu, fass_nah=$pFassNeu"

# --- 5. Echte Dateien unverändert ---
$geaendert = @()
foreach ($d in $echte) {
    if ((DateiHash (Join-Path $wurzel $d)) -ne $vorherHash[$d]) { $geaendert += $d }
}
Pruefe 'Echte einstellungen.toml, spielstand.toml und bauten.toml unverändert' ($geaendert.Count -eq 0) $(if ($geaendert.Count -eq 0) { 'unverändert' } else { 'geändert: ' + ($geaendert -join ', ') })

Write-Host ''
Write-Host "$bestanden von $gesamt Schritt-15-Prüfungen bestanden"
if ($bestanden -eq $gesamt) { exit 0 } else { exit 1 }
