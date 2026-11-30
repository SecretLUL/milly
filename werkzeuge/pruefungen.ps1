# Automatische Pruefungen fuer Milly (wird von "Pruefungen starten.bat" aufgerufen).
#
#   1. Tests des Spielkerns (doctest, Windows).
#  1b. Linux-Bau & Linux-Kern-Tests (Docker, Debian 12; optional mit -OhneLinux ueberspringbar).
#   2. Testmodus: dieselbe Aufnahme zweimal abgespielt ergibt denselben Screenshot
#      (Probe, Belastungsszene, Testmap, Schiessstand mit Attachments, Wellen-Modus).
#      Dazu jeweils eine Gegenprobe: ein anderer Takt MUSS ein anderes Bild ergeben,
#      sonst wuerde der Vergleich nichts beweisen.
#   3. Wellen-Modus (M3): Ein Bot spielt Welle 1 und 2; der Server (Spielkern ohne
#      Grafik) rechnet 50 Gegner gleichzeitig schnell genug.
#   4. Waffen (M4): Jedes Teil ist an jeder Waffe in der Hand sichtbar; ein Bot
#      wechselt die Waffen, und die Aufnahme laeuft pixelgleich ab.
#   5. Fortschritt (M4b): Der Spielstand bleibt nach einem Neustart erhalten, eine
#      kaputte Datei wird aus der Sicherung gerettet, der Sandkasten speichert nichts,
#      Perks laufen pixelgleich ab, und der echte Spielstand bleibt unberuehrt.
#   6. Effekte (M5a): Einschussloecher, Staub, Funken und Huelsen sind wirklich im Bild
#      (ohne sie sieht es anders aus) und laufen beim Abspielen pixelgleich ab, auch in
#      Echtzeit gegenueber dem Schnelldurchlauf.
#   7. Explosionen, Feuer, Rauch (M5a, Schritt 5): ein Fass geht hoch, Feuer und Rauch sind als
#      weiche Teilchen im Bild und laufen pixelgleich ab (auch in Echtzeit); das Bild wackelt, mit dem
#      Regler auf 0 % nicht; die Rauchwolke verdeckt die Gegner, die der Spielkern als verdeckt meldet.
#   8. Anzeigen und Toene (M5a, Schritt 6): Kill-Feed, Serie, Medaille und XP-Kette im Bild (pixelgleich);
#      Ruck beim Kopfschuss-Kill (mit dem Regler auf 0 % nicht); Herzschlag und Daempfung bei wenig
#      Gesundheit (mit Platten nicht); die erzeugten Toene lassen sich als WAV-Dateien schreiben.
#
# Ergebnis: ergebnisse\pruefungen\ergebnis.txt
# (Ohne Umlaute geschrieben, damit jede PowerShell-Version die Datei richtig liest.)
param(
    [switch]$OhneLinux
)

$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$wurzel = Split-Path -Parent $PSScriptRoot
Set-Location $wurzel

$milly = Join-Path $wurzel 'build\release\bin\milly.exe'
$tests = Join-Path $wurzel 'build\release\bin\milly_tests.exe'
$aus = Join-Path $wurzel 'ergebnisse\pruefungen'

if (-not (Test-Path $milly) -or -not (Test-Path $tests)) {
    Write-Host 'FEHLER: Das Spiel ist nicht gebaut. Bitte zuerst werkzeuge\bauen.bat ausfuehren.'
    exit 2
}

# Nur unseren eigenen Ausgabe-Ordner leeren.
if (Test-Path $aus) { Remove-Item -Recurse -Force $aus }
New-Item -ItemType Directory -Force $aus | Out-Null

# Der echte Spielstand und die echten Bauten duerfen sich durch die Pruefungen nicht aendern (M4b).
function DateiStempel([string]$datei) {
    if (Test-Path $datei) { return (Get-FileHash -Algorithm SHA256 $datei).Hash }
    return 'fehlt'
}
$echteDateien = @('spielstand.toml', 'spielstand.sicherung.toml', 'bauten.toml')
$stempelVorher = @{}
foreach ($d in $echteDateien) { $stempelVorher[$d] = DateiStempel (Join-Path $wurzel $d) }

$zeilen = New-Object System.Collections.Generic.List[string]
$bestanden = 0
$gesamt = 0

function Melde([string]$name, [bool]$ok, [string]$detail) {
    $script:gesamt++
    if ($ok) { $script:bestanden++ }
    $marke = if ($ok) { '[ OK ]' } else { '[FEHL]' }
    $text = "$marke $name"
    if ($detail) { $text += "  ->  $detail" }
    Write-Host $text
    $script:zeilen.Add($text)
}

function Starte([string[]]$argumente) {
    $ausgabe = & $milly @argumente 2>&1 | Out-String
    return [pscustomobject]@{ Code = $LASTEXITCODE; Text = $ausgabe }
}

function Pruefsumme([string]$text) {
    if ($text -match 'summe des Spielkerns: ([0-9a-f]{16})') { return $Matches[1] }
    return ''
}

function AbweichendePixel([string]$text) {
    if ($text -match 'Abweichende Pixel: (\d+) von (\d+) \(([0-9.,]+) %') { return "$($Matches[1]) von $($Matches[2]) Pixeln weichen ab ($($Matches[3]) %)" }
    return 'kein Vergleich moeglich'
}

# --- 1. Tests des Spielkerns --------------------------------------------------
$testText = & $tests 2>&1 | Out-String
$testCode = $LASTEXITCODE
$testText | Set-Content -Encoding UTF8 (Join-Path $aus 'kern_tests.txt')
$faelle = ''
$einzel = ''
if ($testText -match 'test cases:\s+(\d+)\s+\|\s+(\d+) passed\s+\|\s+(\d+) failed') { $faelle = "$($Matches[2]) von $($Matches[1]) Tests bestanden" }
if ($testText -match 'assertions:\s+(\d+)\s+\|\s+(\d+) passed') { $einzel = "$($Matches[2]) von $($Matches[1]) Einzelpruefungen" }
Melde 'Tests des Spielkerns' ($testCode -eq 0) "$faelle, $einzel"

# --- 1b. Linux-Kern-Tests (Docker, Debian 12) -----------------------------------
if ($OhneLinux) {
    Write-Host '[SKIP] Linux-Kern-Tests uebersprungen (-OhneLinux)' -ForegroundColor Yellow
} elseif (-not (Get-Command docker -ErrorAction SilentlyContinue)) {
    Write-Host '[SKIP] Linux-Kern-Tests: Docker ist auf diesem PC nicht installiert' -ForegroundColor Yellow
} else {
    $linuxBat = Join-Path $wurzel 'werkzeuge\linux_pruefen.bat'
    $linuxText = & $linuxBat 2>&1 | Out-String
    $linuxCode = $LASTEXITCODE
    $linuxText | Set-Content -Encoding UTF8 (Join-Path $aus 'linux_tests.txt')
    $lFaelle = ''
    $lEinzel = ''
    if ($linuxText -match 'test cases:\s+(\d+)\s+\|\s+(\d+) passed\s+\|\s+(\d+) failed') { $lFaelle = "$($Matches[2]) von $($Matches[1]) Tests bestanden" }
    if ($linuxText -match 'assertions:\s+(\d+)\s+\|\s+(\d+) passed') { $lEinzel = "$($Matches[2]) von $($Matches[1]) Einzelpruefungen" }
    $lDetail = if ($lFaelle -ne '') { "$lFaelle, $lEinzel" } else { "Exit-Code $linuxCode" }
    Melde 'Linux-Kern-Tests (Docker, Debian 12)' ($linuxCode -eq 0) $lDetail
}

# --- 2. Testmodus: Probe ------------------------------------------------------
$bot = Join-Path $aus 'bot_aufnahme.txt'
$r = Starte @('--erzeuge-aufnahme', $bot, '--saat', '2026', '--takte', '600')
Melde 'Bot-Aufnahme erzeugt (600 Takte, feste Saat 2026)' ($r.Code -eq 0 -and (Test-Path $bot)) ''

$gemeinsam = @('--versteckt', '--schnell', '--stumm', '--aufloesung', '2560x1440')
$a = Starte (@('--abspielen', $bot, '--screenshot-takt', '600', '--ausgabe', (Join-Path $aus 'probe_lauf1')) + $gemeinsam)
$b = Starte (@('--abspielen', $bot, '--screenshot-takt', '600', '--ausgabe', (Join-Path $aus 'probe_lauf2')) + $gemeinsam)
$c = Starte (@('--abspielen', $bot, '--screenshot-takt', '599', '--ende-takt', '599', '--ausgabe', (Join-Path $aus 'probe_gegenprobe')) + $gemeinsam)

$bildA = Join-Path $aus 'probe_lauf1\screenshot.png'
$bildB = Join-Path $aus 'probe_lauf2\screenshot.png'
$bildC = Join-Path $aus 'probe_gegenprobe\screenshot.png'

$summeA = Pruefsumme $a.Text
$summeB = Pruefsumme $b.Text
Melde 'Probe: zwei Laeufe, gleiche Pruefsumme im Spielkern' ($summeA -ne '' -and $summeA -eq $summeB) "$summeA / $summeB"

$v = Starte @('--vergleiche', $bildA, $bildB)
Melde 'Probe: zwei Laeufe, gleicher Screenshot' ($v.Code -eq 0) (AbweichendePixel $v.Text)

$g = Starte @('--vergleiche', $bildA, $bildC)
Melde 'Probe: Gegenprobe (ein Takt frueher) wird als verschieden erkannt' ($g.Code -eq 1) (AbweichendePixel $g.Text)

# --- 3. Testmodus: Belastungsszene (50 laufende Figuren) ----------------------
$bel = @('--szene', 'belastung', '--saat', '7')
$d = Starte ($bel + @('--screenshot-takt', '300', '--ende-takt', '300', '--ausgabe', (Join-Path $aus 'belastung_lauf1')) + $gemeinsam)
$e = Starte ($bel + @('--screenshot-takt', '300', '--ende-takt', '300', '--ausgabe', (Join-Path $aus 'belastung_lauf2')) + $gemeinsam)
$f = Starte ($bel + @('--screenshot-takt', '299', '--ende-takt', '299', '--ausgabe', (Join-Path $aus 'belastung_gegenprobe')) + $gemeinsam)

$summeD = Pruefsumme $d.Text
$summeE = Pruefsumme $e.Text
Melde 'Belastungsszene: zwei Laeufe, gleiche Pruefsumme im Spielkern' ($summeD -ne '' -and $summeD -eq $summeE) "$summeD / $summeE"

$v2 = Starte @('--vergleiche', (Join-Path $aus 'belastung_lauf1\screenshot.png'), (Join-Path $aus 'belastung_lauf2\screenshot.png'))
Melde 'Belastungsszene: zwei Laeufe, gleicher Screenshot' ($v2.Code -eq 0) (AbweichendePixel $v2.Text)

$g2 = Starte @('--vergleiche', (Join-Path $aus 'belastung_lauf1\screenshot.png'), (Join-Path $aus 'belastung_gegenprobe\screenshot.png'))
Melde 'Belastungsszene: Gegenprobe (ein Takt frueher) wird als verschieden erkannt' ($g2.Code -eq 1) (AbweichendePixel $g2.Text)

# --- 4. Testmodus: Szene Spiel (ein Bot kaempft 60 Sekunden auf der Testmap) ---
$kampf = Join-Path $aus 'kampf_aufnahme.txt'
$r = Starte @('--erzeuge-aufnahme', $kampf, '--szene', 'spiel', '--saat', '2026', '--takte', '3600')
Melde 'Kampf-Aufnahme erzeugt (Bot spielt 60 Sekunden, feste Saat 2026)' ($r.Code -eq 0 -and (Test-Path $kampf)) ''

$h = Starte (@('--abspielen', $kampf, '--screenshot-takt', '3600', '--ausgabe', (Join-Path $aus 'spiel_lauf1')) + $gemeinsam)
$i = Starte (@('--abspielen', $kampf, '--screenshot-takt', '3600', '--ausgabe', (Join-Path $aus 'spiel_lauf2')) + $gemeinsam)
$j = Starte (@('--abspielen', $kampf, '--screenshot-takt', '3599', '--ende-takt', '3599', '--ausgabe', (Join-Path $aus 'spiel_gegenprobe')) + $gemeinsam)

$kills = 0
$schuesse = 0
if ($h.Text -match 'Runde: (\d+) XP, (\d+) Kills, (\d+) Kopfsch\S+, (\d+) Sch') { $kills = [int]$Matches[2]; $schuesse = [int]$Matches[4] }
Melde 'Spiel: der Bot hat wirklich gekaempft' ($kills -gt 0 -and $schuesse -gt 0) "$kills Kills mit $schuesse Schuessen"

$summeH = Pruefsumme $h.Text
$summeI = Pruefsumme $i.Text
Melde 'Spiel: zwei Laeufe, gleiche Pruefsumme im Spielkern (mit Physik)' ($summeH -ne '' -and $summeH -eq $summeI) "$summeH / $summeI"

$v3 = Starte @('--vergleiche', (Join-Path $aus 'spiel_lauf1\screenshot.png'), (Join-Path $aus 'spiel_lauf2\screenshot.png'))
Melde 'Spiel: zwei Laeufe, gleicher Screenshot' ($v3.Code -eq 0) (AbweichendePixel $v3.Text)

$g3 = Starte @('--vergleiche', (Join-Path $aus 'spiel_lauf1\screenshot.png'), (Join-Path $aus 'spiel_gegenprobe\screenshot.png'))
Melde 'Spiel: Gegenprobe (ein Takt frueher) wird als verschieden erkannt' ($g3.Code -eq 1) (AbweichendePixel $g3.Text)

# Dieselbe Aufnahme in Echtzeit (so laeuft "Letzte Spiel-Aufnahme abspielen.bat", dauert 60 Sekunden):
# Das Ergebnis muss dasselbe sein wie im Schnelldurchlauf.
$echt = Starte @('--abspielen', $kampf, '--versteckt', '--stumm', '--aufloesung', '2560x1440', '--screenshot-takt', '3600', '--ausgabe', (Join-Path $aus 'spiel_echtzeit'))
$summeEcht = Pruefsumme $echt.Text
$v5 = Starte @('--vergleiche', (Join-Path $aus 'spiel_lauf1\screenshot.png'), (Join-Path $aus 'spiel_echtzeit\screenshot.png'))
Melde 'Spiel: Abspielen in Echtzeit ergibt dasselbe wie im Schnelldurchlauf' ($summeEcht -ne '' -and $summeEcht -eq $summeH -and $v5.Code -eq 0) "Pruefsumme $summeEcht, $(AbweichendePixel $v5.Text)"

# Mitten im Kampf: kurz nach dem ersten Kill, wenn der Koerper gerade umfaellt.
$killTakt = 0
if ($h.Text -match 'Erste Kills bei Takt: (\d+)') { $killTakt = [int]$Matches[1] }
if ($killTakt -gt 0) {
    $bildTakt = [string]($killTakt + 12)
    $k1 = Starte (@('--abspielen', $kampf, '--screenshot-takt', $bildTakt, '--ende-takt', $bildTakt, '--ausgabe', (Join-Path $aus 'spiel_kill1')) + $gemeinsam)
    $k2 = Starte (@('--abspielen', $kampf, '--screenshot-takt', $bildTakt, '--ende-takt', $bildTakt, '--ausgabe', (Join-Path $aus 'spiel_kill2')) + $gemeinsam)
    $v4 = Starte @('--vergleiche', (Join-Path $aus 'spiel_kill1\screenshot.png'), (Join-Path $aus 'spiel_kill2\screenshot.png'))
    Melde "Spiel: gleicher Screenshot auch mitten im Umfallen (Takt $bildTakt)" ($v4.Code -eq 0) (AbweichendePixel $v4.Text)
} else {
    Melde 'Spiel: gleicher Screenshot auch mitten im Umfallen' $false 'kein Kill gefunden'
}

# --- 4b. Effekte (M5a): Einschussloecher, Staub, Funken und Huelsen ------------
# Kurz nach dem ersten Kill: Der Bot hat gerade geschossen, Teilchen und Huelsen fliegen noch.
function EffektQuader([string]$text) {
    if ($text -match 'Effekte im Bild: (\d+) Quader') { return [int]$Matches[1] }
    return 0
}
function EffektZeile([string]$text) {
    if ($text -match 'Effekte im Bild: ([^\r\n]+)') { return $Matches[1] }
    return 'keine Angabe'
}
$effTakt = if ($killTakt -gt 0) { $killTakt + 12 } else { 600 }
$eff1 = Starte (@('--abspielen', $kampf, '--screenshot-takt', [string]$effTakt, '--ende-takt', [string]$effTakt, '--ausgabe', (Join-Path $aus 'effekte_lauf1')) + $gemeinsam)
$eff2 = Starte (@('--abspielen', $kampf, '--screenshot-takt', [string]$effTakt, '--ende-takt', [string]$effTakt, '--ausgabe', (Join-Path $aus 'effekte_lauf2')) + $gemeinsam)
$eff3 = Starte (@('--abspielen', $kampf, '--screenshot-takt', [string]($effTakt - 1), '--ende-takt', [string]($effTakt - 1), '--ausgabe', (Join-Path $aus 'effekte_gegenprobe')) + $gemeinsam)
$eff4 = Starte (@('--abspielen', $kampf, '--screenshot-takt', [string]$effTakt, '--ende-takt', [string]$effTakt, '--test-ohne-effekte', '--ausgabe', (Join-Path $aus 'effekte_aus')) + $gemeinsam)
Melde "Effekte: im Bild bei Takt $effTakt sind Effekte" ((EffektQuader $eff1.Text) -gt 0) (EffektZeile $eff1.Text)
$ve = Starte @('--vergleiche', (Join-Path $aus 'effekte_lauf1\screenshot.png'), (Join-Path $aus 'effekte_aus\screenshot.png'))
Melde 'Effekte: ohne Effekte sieht dasselbe Bild anders aus (sie sind wirklich zu sehen)' ($ve.Code -eq 1) (AbweichendePixel $ve.Text)
$ve1 = Starte @('--vergleiche', (Join-Path $aus 'effekte_lauf1\screenshot.png'), (Join-Path $aus 'effekte_lauf2\screenshot.png'))
Melde 'Effekte: zwei Laeufe, gleicher Screenshot' ($ve1.Code -eq 0) (AbweichendePixel $ve1.Text)
$ve2 = Starte @('--vergleiche', (Join-Path $aus 'effekte_lauf1\screenshot.png'), (Join-Path $aus 'effekte_gegenprobe\screenshot.png'))
Melde 'Effekte: Gegenprobe (ein Takt frueher) wird als verschieden erkannt' ($ve2.Code -eq 1) (AbweichendePixel $ve2.Text)
# Der Echtzeit-Lauf von oben (Takt 3600) hat dieselben Effekte im Bild wie der Schnelldurchlauf.
Melde 'Effekte: auch in Echtzeit im Bild, gleich viele wie im Schnelldurchlauf' ((EffektQuader $echt.Text) -gt 0 -and (EffektQuader $echt.Text) -eq (EffektQuader $h.Text)) "Echtzeit: $(EffektZeile $echt.Text); schnell: $(EffektZeile $h.Text)"

# --- 4c. Liegende Koerper (M5a, Schritt 3): 30 s liegen, dann weich ausblenden --------
# Wellen-Modus mit den drei Test-Gegnern (--test-gegner), ein Feuerstoss auf die Brust des Soeldners ab Takt 30
# (mit Reserve: ein einzelner Kopfschuss reicht nur knapp und haengt an den Werte-Dateien).
# Nach 12 s wird sein Platz frei (wie bisher), der Koerper liegt weiter bis 30 s und blendet in der letzten
# anderthalben Sekunde aus. Das Ausblenden haengt nur vom Takt ab: zwei Laeufe ergeben dasselbe Bild.
function KoerperZeile([string]$text) {
    if ($text -match 'Liegende K\S+rper: (\d+) \(davon (\d+) am Ausblenden\)') { return @([int]$Matches[1], [int]$Matches[2]) }
    return @(-1, -1)
}
$umfallAufnahme = Join-Path $aus 'umfallen_aufnahme.txt'
$gier = [math]::Atan2(1.6, 7.0); $neigung = [math]::Atan2(-0.40, [math]::Sqrt(1.6 * 1.6 + 49.0))
$zeilenU = @('MILLY-AUFNAHME 2', 'szene wellen', 'saat 1', 'takte_pro_sekunde 60', 'werte 0', 'bau primaer=sturmgewehr', 'takte 1900', '# tasten gier neigung')
for ($takt = 0; $takt -lt 1900; $takt++) {
    $tasten = if ($takt -ge 30 -and $takt -le 55) { 384 } elseif ($takt -lt 30) { 256 } else { 0 }
    $zeilenU += ('{0} {1} {2}' -f $tasten, $gier.ToString('F6', [Globalization.CultureInfo]::InvariantCulture), $neigung.ToString('F6', [Globalization.CultureInfo]::InvariantCulture))
}
[IO.File]::WriteAllLines($umfallAufnahme, [string[]]$zeilenU) # ohne BOM, wie die Aufnahmen des Spiels
$umfallGemeinsam = @('--test-ort', '0,0,4', '--test-blick', '0,0', '--test-gegner', '--test-ohne-anzeige') + $gemeinsam
$uk = Starte (@('--abspielen', $umfallAufnahme, '--ende-takt', '200', '--ausgabe', (Join-Path $aus 'umfallen_kill')) + $umfallGemeinsam)
$uKill = 0
if ($uk.Text -match 'Erste Kills bei Takt: (\d+)') { $uKill = [int]$Matches[1] }
if ($uKill -gt 0) {
    $t20 = $uKill + 1200; $t292 = $uKill + 1752; $t302 = $uKill + 1812
    $u20 = Starte (@('--abspielen', $umfallAufnahme, '--screenshot-takt', [string]$t20, '--ende-takt', [string]$t20, '--ausgabe', (Join-Path $aus 'umfallen_20s')) + $umfallGemeinsam)
    $u29a = Starte (@('--abspielen', $umfallAufnahme, '--screenshot-takt', [string]$t292, '--ende-takt', [string]$t292, '--ausgabe', (Join-Path $aus 'umfallen_29s_lauf1')) + $umfallGemeinsam)
    $u29b = Starte (@('--abspielen', $umfallAufnahme, '--screenshot-takt', [string]$t292, '--ende-takt', [string]$t292, '--ausgabe', (Join-Path $aus 'umfallen_29s_lauf2')) + $umfallGemeinsam)
    $u30 = Starte (@('--abspielen', $umfallAufnahme, '--screenshot-takt', [string]$t302, '--ende-takt', [string]$t302, '--ausgabe', (Join-Path $aus 'umfallen_30s')) + $umfallGemeinsam)
    $k20 = KoerperZeile $u20.Text; $k29 = KoerperZeile $u29a.Text; $k30 = KoerperZeile $u30.Text
    Melde "Umfallen: Kill bei Takt $uKill, 20 s spaeter liegt der Koerper noch (Platz des Gegners schon frei)" ($k20[0] -eq 1 -and $k20[1] -eq 0) "$($k20[0]) Koerper, $($k20[1]) am Ausblenden"
    Melde 'Umfallen: nach 29,2 s blendet der Koerper aus' ($k29[0] -eq 1 -and $k29[1] -eq 1) "$($k29[0]) Koerper, $($k29[1]) am Ausblenden"
    $vu = Starte @('--vergleiche', (Join-Path $aus 'umfallen_29s_lauf1\screenshot.png'), (Join-Path $aus 'umfallen_29s_lauf2\screenshot.png'))
    Melde 'Umfallen: zwei Laeufe beim Ausblenden, gleicher Screenshot' ($vu.Code -eq 0) (AbweichendePixel $vu.Text)
    Melde 'Umfallen: nach 30,2 s ist der Koerper weg' ($k30[0] -eq 0) "$($k30[0]) Koerper"
} else {
    Melde 'Umfallen: Feuerstoss auf den Test-Gegner' $false 'kein Kill gefunden'
}

# --- 4d. Waffe in der Hand (M5a, Schritt 4): Waffe ansehen und fallendes Magazin --------
# Schiessstand, nackte M4A1. Aufnahme 1: Taste I bei Takt 30 (die Waffe wird 3,2 s lang gezeigt).
# Aufnahme 2: ein Feuerstoss, dann Nachladen bei Takt 100 (das alte Magazin faellt nach 36 % heraus).
function SchreibeAufnahme([string]$datei, [string]$bau, [int]$takte, [scriptblock]$tasten) {
    $z = @('MILLY-AUFNAHME 2', 'szene schiessstand', 'saat 1', 'takte_pro_sekunde 60', 'werte 0', "bau $bau", "takte $takte", '# tasten gier neigung')
    for ($i = 0; $i -lt $takte; $i++) { $z += ('{0} 0.000000 0.000000' -f (& $tasten $i)) }
    [IO.File]::WriteAllLines($datei, [string[]]$z) # ohne BOM, wie die Aufnahmen des Spiels
}
function MagazinZahl([string]$text) {
    if ($text -match 'Effekte im Bild: \d+ Quader \([^)]*?(\d+) Magazine') { return [int]$Matches[1] }
    return -1
}
$ansehenAufnahme = Join-Path $aus 'ansehen_aufnahme.txt'
$ohneAufnahme = Join-Path $aus 'ansehen_ohne_aufnahme.txt'
SchreibeAufnahme $ansehenAufnahme 'primaer=sturmgewehr' 160 { param($i) if ($i -eq 30) { 1048576 } else { 0 } }
SchreibeAufnahme $ohneAufnahme 'primaer=sturmgewehr' 160 { param($i) 0 }
$an1 = Starte (@('--abspielen', $ansehenAufnahme, '--screenshot-takt', '100', '--ende-takt', '100', '--test-ohne-anzeige', '--ausgabe', (Join-Path $aus 'ansehen_lauf1')) + $gemeinsam)
$an2 = Starte (@('--abspielen', $ansehenAufnahme, '--screenshot-takt', '100', '--ende-takt', '100', '--test-ohne-anzeige', '--ausgabe', (Join-Path $aus 'ansehen_lauf2')) + $gemeinsam)
$an3 = Starte (@('--abspielen', $ohneAufnahme, '--screenshot-takt', '100', '--ende-takt', '100', '--test-ohne-anzeige', '--ausgabe', (Join-Path $aus 'ansehen_ohne')) + $gemeinsam)
$va = Starte @('--vergleiche', (Join-Path $aus 'ansehen_lauf1\screenshot.png'), (Join-Path $aus 'ansehen_lauf2\screenshot.png'))
Melde 'Waffe ansehen (Taste I): zwei Laeufe, gleicher Screenshot mitten im Ansehen' ($va.Code -eq 0) (AbweichendePixel $va.Text)
$vo = Starte @('--vergleiche', (Join-Path $aus 'ansehen_lauf1\screenshot.png'), (Join-Path $aus 'ansehen_ohne\screenshot.png'))
Melde 'Waffe ansehen: ohne Taste I sieht dasselbe Bild anders aus (die Waffe wird wirklich gedreht)' ($vo.Code -eq 1) (AbweichendePixel $vo.Text)
$magAufnahme = Join-Path $aus 'magazin_aufnahme.txt'
SchreibeAufnahme $magAufnahme 'primaer=sturmgewehr' 260 { param($i) $k = 0; if ($i -ge 30 -and $i -lt 40) { $k = $k -bor 128 }; if ($i -eq 100) { $k = $k -bor 1024 }; $k }
$mg0 = Starte (@('--abspielen', $magAufnahme, '--screenshot-takt', '140', '--ende-takt', '140', '--ausgabe', (Join-Path $aus 'magazin_vorher')) + $gemeinsam)
$mg1 = Starte (@('--abspielen', $magAufnahme, '--screenshot-takt', '160', '--ende-takt', '160', '--ausgabe', (Join-Path $aus 'magazin_lauf1')) + $gemeinsam)
$mg2 = Starte (@('--abspielen', $magAufnahme, '--screenshot-takt', '160', '--ende-takt', '160', '--ausgabe', (Join-Path $aus 'magazin_lauf2')) + $gemeinsam)
$m0 = MagazinZahl $mg0.Text; $m1 = MagazinZahl $mg1.Text
Melde 'Nachladen: das alte Magazin faellt heraus (vorher keins, danach eins)' ($m0 -eq 0 -and $m1 -eq 1) "Takt 140: $m0, Takt 160: $m1"
$vm = Starte @('--vergleiche', (Join-Path $aus 'magazin_lauf1\screenshot.png'), (Join-Path $aus 'magazin_lauf2\screenshot.png'))
Melde 'Nachladen: zwei Laeufe, gleicher Screenshot mit fallendem Magazin' ($vm.Code -eq 0) (AbweichendePixel $vm.Text)

# --- 4e. Explosionen, Feuer, Rauch (M5a, Schritt 5) ------------------------------------------
# Industriegelaende, Wellen-Modus in der Vorbereitung (noch keine Gegner). Du stehst gut 8 m vor einem roten
# Fass, zielst darauf und schiesst es an (drei Treffer). Danach Feuerball, Stichflamme, Rauch, Truemmer,
# Brandfleck und ein Kamera-Stoss. Das alles ist Darstellung: Zwei Laeufe ergeben dasselbe Bild, auch in Echtzeit.
function WeichZeile([string]$text) {
    if ($text -match 'Weiche Teilchen im Bild: (\d+) \(davon (\d+) aus Effekten; (\d+) Schwaden, (\d+) Brandflecken vorhanden; Tiefe kopiert: (\S+)\)') {
        return @([int]$Matches[1], [int]$Matches[2], [int]$Matches[4], $Matches[5])
    }
    return @(-1, -1, -1, 'keine Angabe')
}
function WackelnSumme([string]$text) {
    if ($text -match 'Kamera-Wackeln im Bild: Gier ([-\d.]+) Grad, Neigung ([-\d.]+) Grad, Rolle ([-\d.]+) Grad') {
        $inv = [Globalization.CultureInfo]::InvariantCulture
        return [math]::Abs([double]::Parse($Matches[1], $inv)) + [math]::Abs([double]::Parse($Matches[2], $inv)) + [math]::Abs([double]::Parse($Matches[3], $inv))
    }
    return -1
}
$inv = [Globalization.CultureInfo]::InvariantCulture
$fdx = 11.8 - 5.0; $fdy = 0.45 - 1.65; $fdz = 2.0 - 6.0
$gierF = [math]::Atan2($fdx, $fdz); $neigF = [math]::Atan2($fdy, [math]::Sqrt($fdx * $fdx + $fdz * $fdz))
$fassAufnahme = Join-Path $aus 'fass_aufnahme.txt'
$zeilenF = @('MILLY-AUFNAHME 2', 'szene wellen', 'saat 1', 'takte_pro_sekunde 60', 'werte 0', 'bau primaer=sturmgewehr', 'takte 400', '# tasten gier neigung')
for ($takt = 0; $takt -lt 400; $takt++) {
    $k = 256; if ($takt -ge 30 -and $takt -lt 60) { $k = $k -bor 128 }
    $zeilenF += ('{0} {1} {2}' -f $k, $gierF.ToString('F6', $inv), $neigF.ToString('F6', $inv))
}
[IO.File]::WriteAllLines($fassAufnahme, [string[]]$zeilenF) # ohne BOM, wie die Aufnahmen des Spiels
$mitWackeln = Join-Path $aus 'einstellungen_wackeln_100.toml'
$ohneWackeln = Join-Path $aus 'einstellungen_wackeln_0.toml'
[IO.File]::WriteAllLines($mitWackeln, [string[]]@('kamera_wackeln = 1'))
[IO.File]::WriteAllLines($ohneWackeln, [string[]]@('kamera_wackeln = 0'))
$fassGemeinsam = @('--test-ort', '5,0,6', '--test-blick', '0,0', '--einstellungen', $mitWackeln)
$fs = Starte (@('--abspielen', $fassAufnahme, '--ende-takt', '400', '--ausgabe', (Join-Path $aus 'fass_suche')) + $fassGemeinsam + $gemeinsam)
$expl = 0
if ($fs.Text -match 'Erste Explosionen bei Takt: (\d+)') { $expl = [int]$Matches[1] }
Melde 'Explosion: das Fass geht nach dem Anschiessen hoch' ($expl -gt 0) "Takt $expl"
if ($expl -gt 0) {
    $tf = [string]($expl + 15)
    $tw = [string]($expl + 2)
    $f1 = Starte (@('--abspielen', $fassAufnahme, '--screenshot-takt', $tf, '--ende-takt', $tf, '--ausgabe', (Join-Path $aus 'fass_lauf1')) + $fassGemeinsam + $gemeinsam)
    $f2 = Starte (@('--abspielen', $fassAufnahme, '--screenshot-takt', $tf, '--ende-takt', $tf, '--ausgabe', (Join-Path $aus 'fass_lauf2')) + $fassGemeinsam + $gemeinsam)
    $f3 = Starte (@('--abspielen', $fassAufnahme, '--screenshot-takt', $tf, '--ende-takt', $tf, '--test-ohne-effekte', '--ausgabe', (Join-Path $aus 'fass_ohne')) + $fassGemeinsam + $gemeinsam)
    $f4 = Starte (@('--abspielen', $fassAufnahme, '--versteckt', '--stumm', '--aufloesung', '2560x1440', '--screenshot-takt', $tf, '--ende-takt', $tf, '--ausgabe', (Join-Path $aus 'fass_echtzeit')) + $fassGemeinsam)
    $w1 = WeichZeile $f1.Text
    Melde "Explosion: Feuer und Rauch als weiche Teilchen im Bild (Takt $tf), Brandfleck am Boden" ($w1[1] -gt 0 -and $w1[2] -eq 1 -and $w1[3] -eq 'ja') "$($w1[0]) weiche Teilchen, davon $($w1[1]) aus Effekten, $($w1[2]) Brandfleck, Tiefe kopiert: $($w1[3])"
    $vf = Starte @('--vergleiche', (Join-Path $aus 'fass_lauf1\screenshot.png'), (Join-Path $aus 'fass_lauf2\screenshot.png'))
    Melde 'Explosion: zwei Laeufe, gleicher Screenshot' ($vf.Code -eq 0) (AbweichendePixel $vf.Text)
    $vo = Starte @('--vergleiche', (Join-Path $aus 'fass_lauf1\screenshot.png'), (Join-Path $aus 'fass_ohne\screenshot.png'))
    Melde 'Explosion: ohne Effekte sieht dasselbe Bild anders aus (Feuer und Rauch sind wirklich zu sehen)' ($vo.Code -eq 1) (AbweichendePixel $vo.Text)
    $ve = Starte @('--vergleiche', (Join-Path $aus 'fass_lauf1\screenshot.png'), (Join-Path $aus 'fass_echtzeit\screenshot.png'))
    $w4 = WeichZeile $f4.Text
    Melde 'Explosion: Abspielen in Echtzeit ergibt dasselbe Bild wie im Schnelldurchlauf' ($ve.Code -eq 0 -and $w4[0] -eq $w1[0]) "$(AbweichendePixel $ve.Text); weiche Teilchen $($w4[0]) / $($w1[0])"
    # Kamera-Wackeln: kurz nach dem Knall wackelt das Bild; mit dem Regler auf 0 % (einstellungen.toml) nicht.
    $k1 = Starte (@('--abspielen', $fassAufnahme, '--screenshot-takt', $tw, '--ende-takt', $tw, '--ausgabe', (Join-Path $aus 'fass_wackeln')) + $fassGemeinsam + $gemeinsam)
    $k2 = Starte (@('--abspielen', $fassAufnahme, '--screenshot-takt', $tw, '--ende-takt', $tw, '--ausgabe', (Join-Path $aus 'fass_ohne_wackeln'), '--test-ort', '5,0,6', '--test-blick', '0,0', '--einstellungen', $ohneWackeln) + $gemeinsam)
    $s1 = WackelnSumme $k1.Text; $s2 = WackelnSumme $k2.Text
    Melde 'Kamera-Wackeln: kurz nach der Explosion wackelt das Bild, mit dem Regler auf 0 % nicht' ($s1 -gt 0.05 -and $s2 -eq 0) ("Ausschlag {0:F2} Grad, mit 0 %: {1:F2} Grad" -f $s1, $s2)
}
# Rauchwolke: weich und dicht; der Spielkern meldet die drei Test-Gegner dahinter als verdeckt.
$rauchGemeinsam = @('--szene', 'wellen', '--test-gegner', '--test-ort', '0,0,4', '--test-blick', '0,0', '--screenshot-takt', '150', '--ende-takt', '150') + $gemeinsam
$rw1 = Starte (@('--test-rauch', '2.5,0,13', '--ausgabe', (Join-Path $aus 'rauch_lauf1')) + $rauchGemeinsam)
$rw2 = Starte (@('--test-rauch', '2.5,0,13', '--ausgabe', (Join-Path $aus 'rauch_lauf2')) + $rauchGemeinsam)
$rw3 = Starte (@('--ausgabe', (Join-Path $aus 'rauch_ohne')) + $rauchGemeinsam)
$sicht = ''
if ($rw1.Text -match 'Sicht auf Gegner \(Spielkern\): ([^\r\n]+)') { $sicht = $Matches[1] }
$wr = WeichZeile $rw1.Text
Melde 'Rauchwolke: weiche Wolke im Bild, der Spielkern meldet alle drei Gegner dahinter als verdeckt' ($wr[0] -gt 0 -and $sicht -eq '0: verdeckt, 1: verdeckt, 2: verdeckt') "$($wr[0]) weiche Teilchen; $sicht"
$vr = Starte @('--vergleiche', (Join-Path $aus 'rauch_lauf1\screenshot.png'), (Join-Path $aus 'rauch_lauf2\screenshot.png'))
Melde 'Rauchwolke: zwei Laeufe, gleicher Screenshot' ($vr.Code -eq 0) (AbweichendePixel $vr.Text)
$vr2 = Starte @('--vergleiche', (Join-Path $aus 'rauch_lauf1\screenshot.png'), (Join-Path $aus 'rauch_ohne\screenshot.png'))
Melde 'Rauchwolke: ohne Wolke sieht das Bild anders aus' ($vr2.Code -eq 1) (AbweichendePixel $vr2.Text)

# --- 4f. Anzeigen und Toene (M5a, Schritt 6) --------------------------------------------------
# L115A3 mit panzerbrechender Munition, Kopfschuesse auf die drei Test-Gegner: Kill-Feed, XP-Kette, Serie und Medaille
# stehen im Bild, zwei Laeufe ergeben dasselbe Bild; beim Kopfschuss-Kill gibt es einen Ruck (Sichtfeld-Stoss), mit dem
# Regler auf 0 % nicht. Ein Fass neben dir ohne Platte: wenig Gesundheit (Herzschlag, Daempfung), mit Platten nicht.
function AnzeigeZeile([string]$text) {
    if ($text -match 'Anzeige: Kill-Feed (\d+) Zeilen, (\d+) Serien und (\d+) Medaillen eingeblendet, XP-Kette (\d+)') {
        return @([int]$Matches[1], [int]$Matches[2], [int]$Matches[3], [int]$Matches[4])
    }
    return @(-1, -1, -1, -1)
}
function RuckSichtfeld([string]$text) {
    if ($text -match 'Ruck im Bild: Rolle [-\d.]+ Grad, Sichtfeld ([-+\d.]+) %') { return [double]::Parse($Matches[1], [Globalization.CultureInfo]::InvariantCulture) }
    return 999
}
function WenigGesundheit([string]$text) {
    if ($text -match 'Wenig Gesundheit: Gesundheit (\d+), D\S+mpfung ([\d.]+), Herzschlag ([^\r\n]+)') {
        return @([int]$Matches[1], [double]::Parse($Matches[2], [Globalization.CultureInfo]::InvariantCulture), $Matches[3].Trim())
    }
    return @(-1, -1, 'keine Angabe')
}
$kopfAufnahme = Join-Path $aus 'kopfschuesse_aufnahme.txt'
$zieleK = @(@(30, 1.6, 1.66, 11.0), @(100, 0.0, 1.62, 11.0), @(170, -1.6, 1.70, 11.0))
$zeilenK = @('MILLY-AUFNAHME 2', 'szene wellen', 'saat 1', 'takte_pro_sekunde 60', 'werte 0', 'bau primaer=scharfschuetze;scharfschuetze:munition=panzerbrechend', 'takte 400', '# tasten gier neigung')
for ($takt = 0; $takt -lt 400; $takt++) {
    $z = $zieleK[0]
    foreach ($ziel in $zieleK) { if ($takt -ge $ziel[0] - 25) { $z = $ziel } }
    $dx = $z[1] - 0.0; $dy = $z[2] - 1.65; $dz = $z[3] - 4.0
    $gierK = [math]::Atan2($dx, $dz); $neigK = [math]::Atan2($dy, [math]::Sqrt($dx * $dx + $dz * $dz))
    $k = 256; foreach ($ziel in $zieleK) { if ($takt -eq $ziel[0]) { $k = $k -bor 128 } }
    $zeilenK += ('{0} {1} {2}' -f $k, $gierK.ToString('F6', $inv), $neigK.ToString('F6', $inv))
}
[IO.File]::WriteAllLines($kopfAufnahme, [string[]]$zeilenK)
$kopfGemeinsam = @('--test-ort', '0,0,4', '--test-blick', '0,0', '--test-gegner', '--einstellungen', $mitWackeln)
$ksuche = Starte (@('--abspielen', $kopfAufnahme, '--ende-takt', '399', '--ausgabe', (Join-Path $aus 'kopf_suche')) + $kopfGemeinsam + $gemeinsam)
$kopfKills = @()
if ($ksuche.Text -match 'Erste Kills bei Takt: ([^\r\n]+)') { $kopfKills = @([regex]::Matches($Matches[1], '\d+') | ForEach-Object { [int]$_.Value }) }
Melde 'Anzeige: zwei Kopfschuss-Kills mit der L115A3 kurz nacheinander' ($kopfKills.Count -ge 2) "Kills bei Takt $($kopfKills -join ', ')"
if ($kopfKills.Count -ge 2) {
    # Seit dem 24.11.2026 bleiben die Test-Gegner stehen, alle drei Schuesse treffen. Das Bild kommt deshalb kurz
    # nach dem LETZTEN Kill (dem Gepanzerten per Kopfschuss: Medaille "Dosenoeffner"), nicht nach dem zweiten.
    $ta = [string]($kopfKills[-1] + 12)
    $a1 = Starte (@('--abspielen', $kopfAufnahme, '--screenshot-takt', $ta, '--ende-takt', $ta, '--ausgabe', (Join-Path $aus 'anzeige_lauf1')) + $kopfGemeinsam + $gemeinsam)
    $a2 = Starte (@('--abspielen', $kopfAufnahme, '--screenshot-takt', $ta, '--ende-takt', $ta, '--ausgabe', (Join-Path $aus 'anzeige_lauf2')) + $kopfGemeinsam + $gemeinsam)
    $az = AnzeigeZeile $a1.Text
    Melde "Anzeige: Kill-Feed, Serie, Medaille und XP-Kette im Bild (Takt $ta)" ($az[0] -ge 2 -and $az[1] -ge 1 -and $az[2] -ge 1 -and $az[3] -gt 0) "Kill-Feed $($az[0]) Zeilen, $($az[1]) Serie, $($az[2]) Medaille, XP-Kette $($az[3])"
    $vA = Starte @('--vergleiche', (Join-Path $aus 'anzeige_lauf1\screenshot.png'), (Join-Path $aus 'anzeige_lauf2\screenshot.png'))
    Melde 'Anzeige: zwei Laeufe, gleicher Screenshot' ($vA.Code -eq 0) (AbweichendePixel $vA.Text)
    # Der Ruck beginnt wie der Kill-Ton 0,07 s nach dem Kill; nach 0,1 s ist er fast am staerksten.
    $tr = [string]($kopfKills[0] + 6)
    $r1 = Starte (@('--abspielen', $kopfAufnahme, '--screenshot-takt', $tr, '--ende-takt', $tr, '--ausgabe', (Join-Path $aus 'ruck_mit')) + $kopfGemeinsam + $gemeinsam)
    $r2 = Starte (@('--abspielen', $kopfAufnahme, '--screenshot-takt', $tr, '--ende-takt', $tr, '--ausgabe', (Join-Path $aus 'ruck_ohne'), '--test-ort', '0,0,4', '--test-blick', '0,0', '--test-gegner', '--einstellungen', $ohneWackeln) + $gemeinsam)
    $sf1 = RuckSichtfeld $r1.Text; $sf2 = RuckSichtfeld $r2.Text
    Melde 'Ruck: kurz nach dem Kopfschuss-Kill ein Sichtfeld-Stoss, mit dem Regler auf 0 % nicht' ($sf1 -lt -1.0 -and $sf2 -eq 0) ("Sichtfeld {0:F1} %, mit 0 %: {1:F1} %" -f $sf1, $sf2)
}
# Fass 2,5 m vor dir (du stehst bei 11,8 / 4,5 und zielst darauf).
$nahAufnahme = Join-Path $aus 'fass_nah_aufnahme.txt'
$gierN = [math]::Atan2(0.0, -2.5); $neigN = [math]::Atan2(0.45 - 1.65, 2.5)
$zeilenN = @('MILLY-AUFNAHME 2', 'szene wellen', 'saat 1', 'takte_pro_sekunde 60', 'werte 0', 'bau primaer=sturmgewehr', 'takte 200', '# tasten gier neigung')
for ($takt = 0; $takt -lt 200; $takt++) {
    $k = 256; if ($takt -ge 30 -and $takt -lt 60) { $k = $k -bor 128 }
    $zeilenN += ('{0} {1} {2}' -f $k, $gierN.ToString('F6', $inv), $neigN.ToString('F6', $inv))
}
[IO.File]::WriteAllLines($nahAufnahme, [string[]]$zeilenN)
foreach ($fall in @(@('ohne Platte', '0'), @('mit drei Platten', '150'))) {
    $wgAus = Join-Path $aus ("wenig_" + $fall[1])
    $wg = Starte (@('--abspielen', $nahAufnahme, '--screenshot-takt', '130', '--ende-takt', '130', '--ausgabe', $wgAus, '--test-ort', '11.8,0,4.5', '--test-blick', '0,0', '--test-panzerung', $fall[1]) + $gemeinsam)
    $w = WenigGesundheit $wg.Text
    if ($fall[1] -eq '0') {
        # Seit 25.11.2026 hat der Spieler 150 Max-HP (vorher 100); nach dem Fass bleiben 45 HP und ~0,34 Daempfung.
        Melde 'Wenig Gesundheit: Fass 2,5 m neben dir ohne Platte, danach Herzschlag und gedaempfter Ton' ($w[0] -gt 0 -and $w[0] -le 50 -and $w[1] -ge 0.25 -and $w[2] -ne 'aus') "Gesundheit $($w[0]), Daempfung $($w[1]), Herzschlag $($w[2])"
    } else {
        Melde 'Wenig Gesundheit: dasselbe mit drei Platten, die Weste faengt es ab, kein Herzschlag' ($w[0] -ge 40 -and $w[1] -eq 0 -and $w[2] -eq 'aus') "Gesundheit $($w[0]), Daempfung $($w[1]), Herzschlag $($w[2])"
    }
}
# Eigener Schaden: 2 Takte nach dem Knall kippt das Bild (Ruck), das Sichtfeld wird etwas weiter.
$rs = Starte (@('--abspielen', $nahAufnahme, '--screenshot-takt', '42', '--ende-takt', '42', '--ausgabe', (Join-Path $aus 'ruck_schaden'), '--test-ort', '11.8,0,4.5', '--test-blick', '0,0', '--test-panzerung', '0', '--einstellungen', $mitWackeln) + $gemeinsam)
$rRolle = 0.0; $rSicht = 0.0
if ($rs.Text -match 'Ruck im Bild: Rolle ([-\d.]+) Grad, Sichtfeld ([-+\d.]+) %') {
    $rRolle = [double]::Parse($Matches[1], $inv); $rSicht = [double]::Parse($Matches[2], $inv)
}
Melde 'Ruck: bei eigenem Schaden kippt das Bild kurz und das Sichtfeld wird etwas weiter' ([math]::Abs($rRolle) -gt 0.3 -and $rSicht -gt 0.5) ("Rolle {0:F2} Grad, Sichtfeld {1:F1} %" -f $rRolle, $rSicht)
# Daempfung wirklich verdrahtet und im Lauf angekommen: in Echtzeit mit Ton (Lautstaerke 0, niemand hoert etwas).
$dl = Starte @('--abspielen', $nahAufnahme, '--versteckt', '--lautstaerke', '0', '--fenster', '960x540', '--ende-takt', '200', '--ausgabe', (Join-Path $aus 'daempfung_ton'), '--test-ort', '11.8,0,4.5', '--test-blick', '0,0', '--test-panzerung', '0')
$amVerteiler = 0; $schlaege = 0; $hoechstens = 0.0; $bereit = $false
if ($dl.Text -match 'D\S+mpfung: bereit, (\d+) Stimmen der Welt') { $bereit = $true; $amVerteiler = [int]$Matches[1] }
if ($dl.Text -match 'Herzschlag: (\d+) Schl\S+ge gespielt, D\S+mpfung h\S+chstens ([\d.]+)') { $schlaege = [int]$Matches[1]; $hoechstens = [double]::Parse($Matches[2], $inv) }
Melde 'Toene: die Daempfung ist verdrahtet, und bei wenig Gesundheit kommen Herzschlag und Daempfung im Ton an' ($bereit -and $amVerteiler -gt 0 -and $schlaege -ge 2 -and $hoechstens -ge 0.25) ("bereit: $bereit, $amVerteiler Stimmen am Verteiler, $schlaege Herzschlaege, Daempfung hoechstens {0:F2}" -f $hoechstens)
$klangOrdner = Join-Path $aus 'klaenge'
$kl = Starte @('--klaenge-schreiben', $klangOrdner)
$wavs = @(Get-ChildItem $klangOrdner -Filter '*.wav' -ErrorAction SilentlyContinue).Count
Melde 'Toene: die im Code erzeugten Anzeige-Toene lassen sich als WAV-Dateien schreiben' ($kl.Code -eq 0 -and $wavs -eq 10) "$wavs Dateien"

# --- 4g. Zeichner: Grundformen, Bildeffekte, Fern-Schatten, Grafikstufen (M5b, Schritt 7) -----
$formenArgs = @('--szene', 'wellen', '--saat', '2026', '--test-kamera', '0,2.2,6,180,-12', '--screenshot-takt', '2', '--ende-takt', '2') + $gemeinsam
$fo1 = Starte ($formenArgs + @('--test-formen', '--grafik', 'hoch', '--ausgabe', (Join-Path $aus 'formen_hoch1')))
$fo2 = Starte ($formenArgs + @('--test-formen', '--grafik', 'hoch', '--ausgabe', (Join-Path $aus 'formen_hoch2')))
$foOhne = Starte ($formenArgs + @('--grafik', 'hoch', '--ausgabe', (Join-Path $aus 'formen_ohne')))
$foNiedrig = Starte ($formenArgs + @('--test-formen', '--grafik', 'niedrig', '--ausgabe', (Join-Path $aus 'formen_niedrig')))
$foUltra = Starte ($formenArgs + @('--test-formen', '--grafik', 'ultra', '--ausgabe', (Join-Path $aus 'formen_ultra')))
$vFo = Starte @('--vergleiche', (Join-Path $aus 'formen_hoch1\screenshot.png'), (Join-Path $aus 'formen_hoch2\screenshot.png'))
Melde 'Zeichner (M5b): vier Grundformen, SSAO, Bloom und Lichtblitz - zwei Laeufe, gleicher Screenshot' ($vFo.Code -eq 0 -and $fo1.Text -match 'Lichtblitze im Bild: 1') (AbweichendePixel $vFo.Text)
$vFoDiff = Starte @('--vergleiche', (Join-Path $aus 'formen_hoch1\screenshot.png'), (Join-Path $aus 'formen_ohne\screenshot.png'))
Melde 'Zeichner (M5b): Gegenprobe ohne Grundformen sieht anders aus' ($vFoDiff.Code -eq 1) (AbweichendePixel $vFoDiff.Text)
# Sicherstellen, dass die 2D-Anzeige (HUD) nach der HDR-Nachbearbeitung wirklich gezeichnet wird.
$hudMit = Starte (@('--szene', 'wellen', '--saat', '2026', '--screenshot-takt', '5', '--ende-takt', '5', '--grafik', 'hoch', '--ausgabe', (Join-Path $aus 'hud_mit')) + $gemeinsam)
$hudOhne = Starte (@('--szene', 'wellen', '--saat', '2026', '--screenshot-takt', '5', '--ende-takt', '5', '--grafik', 'hoch', '--test-ohne-anzeige', '--ausgabe', (Join-Path $aus 'hud_ohne')) + $gemeinsam)
$vHud = Starte @('--vergleiche', (Join-Path $aus 'hud_mit\screenshot.png'), (Join-Path $aus 'hud_ohne\screenshot.png'))
Melde 'Zeichner (M5b): 2D-Anzeige (HUD) ist nach der HDR-Nachbearbeitung wirklich sichtbar' ($vHud.Code -eq 1) (AbweichendePixel $vHud.Text)
$niedrigOk = ($foNiedrig.Text -match '85 %') -and ($foNiedrig.Text -match 'Stufe Niedrig') -and ($foNiedrig.Text -match 'Schatten 1024 x 1024 \(Fern: aus\)') -and ($foNiedrig.Text -match 'Bildeffekte: aus, Eckenschatten: aus')
$ultraOk = ($foUltra.Text -match '100 %') -and ($foUltra.Text -match 'Stufe Ultra') -and ($foUltra.Text -match 'Schatten 4096 x 4096 \(Fern: an\)') -and ($foUltra.Text -match 'Bildeffekte: an, Eckenschatten: an')
$vStufen = Starte @('--vergleiche', (Join-Path $aus 'formen_hoch1\screenshot.png'), (Join-Path $aus 'formen_niedrig\screenshot.png'))
Melde 'Grafikstufen (M5b): Niedrig und Ultra schalten Aufloesung, Schatten, Bildeffekte und SSAO um' ($niedrigOk -and $ultraOk -and $vStufen.Code -eq 1) "Niedrig ok: $niedrigOk, Ultra ok: $ultraOk; $(AbweichendePixel $vStufen.Text)"
if ($expl -gt 0) {
    $lb = Starte (@('--abspielen', $fassAufnahme, '--screenshot-takt', $tw, '--ende-takt', $tw, '--grafik', 'hoch', '--ausgabe', (Join-Path $aus 'fass_lichtblitz')) + $fassGemeinsam + $gemeinsam)
    $lbN = Starte (@('--abspielen', $fassAufnahme, '--screenshot-takt', $tw, '--ende-takt', $tw, '--grafik', 'niedrig', '--ausgabe', (Join-Path $aus 'fass_lichtblitz_niedrig')) + $fassGemeinsam + $gemeinsam)
    $anzHoch = 0; if ($lb.Text -match 'Lichtblitze im Bild: (\d+)') { $anzHoch = [int]$Matches[1] }
    $anzNiedrig = -1; if ($lbN.Text -match 'Lichtblitze im Bild: (\d+)') { $anzNiedrig = [int]$Matches[1] }
    Melde 'Lichtblitze (M5b): Explosion erzeugt Lichtblitz auf Hoch, auf Niedrig aus' ($anzHoch -gt 0 -and $anzNiedrig -eq 0) "Hoch: $anzHoch Lichter, Niedrig: $anzNiedrig Lichter"
}

# --- 4h. Klang-Technik: Hall, Begrenzer, alle Sound-Dateien (M5c, Schritte 11 & 12) -----
$soundDateien = 0; $soundFehlen = ($dl.Text -match 'Sound-Dateien fehlen')
if ($dl.Text -match '(\d+) Sound-Dateien geladen') { $soundDateien = [int]$Matches[1] }
$raumOk = ($dl.Text -match 'Raumklang \(M5c\): Hall bereit, Begrenzer bereit, (\d+) Stimmen dumpf')
$dumpfStimmen = if ($raumOk) { [int]$Matches[1] } else { 0 }
Melde 'Klang (M5c): alle Sound-Dateien geladen, Hall und Master-Begrenzer bereit' ($soundDateien -ge 100 -and -not $soundFehlen -and $raumOk -and $dumpfStimmen -gt 0) "$soundDateien Dateien geladen, $dumpfStimmen dumpfe Stimmen"

$hHalle = Starte @('--abspielen', $nahAufnahme, '--versteckt', '--lautstaerke', '0', '--fenster', '960x540', '--test-hall', '0.50', '--ende-takt', '150', '--ausgabe', (Join-Path $aus 'm5c_hall_halle'), '--test-ort', '11.8,0,4.5', '--test-blick', '0,0')
$hFrei  = Starte @('--abspielen', $nahAufnahme, '--versteckt', '--lautstaerke', '0', '--fenster', '960x540', '--test-hall', '0.05', '--ende-takt', '150', '--ausgabe', (Join-Path $aus 'm5c_hall_frei'), '--test-ort', '11.8,0,4.5', '--test-blick', '0,0')
$rmsHalle = -100.0; $rmsFrei = -100.0; $spitzeNach = 2.0
if ($hHalle.Text -match 'nach Begrenzer ([\d.]+).*Hall-Anteil [\d.]+ \(RMS ([-\d.]+) dB\)') {
    $spitzeNach = [double]::Parse($Matches[1], $inv)
    $rmsHalle = [double]::Parse($Matches[2], $inv)
}
if ($hFrei.Text -match 'Hall-Anteil [\d.]+ \(RMS ([-\d.]+) dB\)') {
    $rmsFrei = [double]::Parse($Matches[1], $inv)
}
Melde 'Klang (M5c): Hall in der Halle ist messbar staerker als auf der Freiflaeche, Spitzenpegel unter 1.0' ($rmsHalle -gt ($rmsFrei + 6.0) -and $spitzeNach -gt 0.05 -and $spitzeNach -lt 0.98) ("Halle {0:F1} dB vs. Frei {1:F1} dB, Spitze {2:F3}" -f $rmsHalle, $rmsFrei, $spitzeNach)

# --- 5. Testmodus: Schiessstand mit voll bestueckter Waffe (M2) ----------------
# Alle 12 Slots sind belegt. Der Bot schiesst auf die Puppen, wechselt den Feuermodus
# und feuert den Granatwerfer ab. Der Bau der Waffe steht in der Aufnahme.
$bau = 'optik=zf_2_5x,muendung=muendungsbremse,lauf=lauf_lang,unterlauf=granatwerfer,magazin=magazin_erweitert,munition=brandmunition,schaft=schaft_schwer,griff=griffband,seitenschiene=laser,abzug=feuermodus_umbau,umbau_kit=kaliber_umbau,kosmetik=tarn_stadt'
$stand = Join-Path $aus 'stand_aufnahme.txt'
$r = Starte @('--erzeuge-aufnahme', $stand, '--szene', 'schiessstand', '--saat', '2026', '--takte', '3000', '--bau', $bau)
$bauInDatei = (Test-Path $stand) -and ((Get-Content $stand -TotalCount 8) -match '^bau primaer=sturmgewehr;sturmgewehr:optik=zf_2_5x')
Melde 'Schiessstand: Bot-Aufnahme mit allen 12 Slots belegt erzeugt, der Bau steht in der Aufnahme' ($r.Code -eq 0 -and $bauInDatei) ''

$s1 = Starte (@('--abspielen', $stand, '--screenshot-takt', '3000', '--ausgabe', (Join-Path $aus 'stand_lauf1')) + $gemeinsam)
$s2 = Starte (@('--abspielen', $stand, '--screenshot-takt', '3000', '--ausgabe', (Join-Path $aus 'stand_lauf2')) + $gemeinsam)
$s3 = Starte (@('--abspielen', $stand, '--screenshot-takt', '2999', '--ende-takt', '2999', '--ausgabe', (Join-Path $aus 'stand_gegenprobe')) + $gemeinsam)

$standKills = 0
$standSchuesse = 0
if ($s1.Text -match 'Runde: (\d+) XP, (\d+) Kills, (\d+) Kopfsch\S+, (\d+) Sch') { $standKills = [int]$Matches[2]; $standSchuesse = [int]$Matches[4] }
Melde 'Schiessstand: der Bot hat Puppen umgeschossen' ($standKills -gt 0 -and $standSchuesse -gt 0) "$standKills Kills mit $standSchuesse Schuessen"

$summeS1 = Pruefsumme $s1.Text
$summeS2 = Pruefsumme $s2.Text
Melde 'Schiessstand: zwei Laeufe, gleiche Pruefsumme im Spielkern (mit Attachments)' ($summeS1 -ne '' -and $summeS1 -eq $summeS2) "$summeS1 / $summeS2"

$v6 = Starte @('--vergleiche', (Join-Path $aus 'stand_lauf1\screenshot.png'), (Join-Path $aus 'stand_lauf2\screenshot.png'))
Melde 'Schiessstand: zwei Laeufe, gleicher Screenshot' ($v6.Code -eq 0) (AbweichendePixel $v6.Text)

$g6 = Starte @('--vergleiche', (Join-Path $aus 'stand_lauf1\screenshot.png'), (Join-Path $aus 'stand_gegenprobe\screenshot.png'))
Melde 'Schiessstand: Gegenprobe (ein Takt frueher) wird als verschieden erkannt' ($g6.Code -eq 1) (AbweichendePixel $g6.Text)

# --- 6. Alle 16 Waffen & Attachments: Geometrie-Pruefer + Sichtbarkeit im 3D-Modell ---
# Teil A: Automatischer 3D-Geometrie- & Skin-Pruefer fuer alle 16 Waffen (0 schwebende Inseln,
# 0 kritische Z-Fights, alle Attachments & beweglichen Haltungen).
$wp = Starte @('--pruefe-waffen', 'alle')
$wpZeile = ''
if ($wp.Text -match 'Gesamt: ([^\r\n]+)') { $wpZeile = $Matches[1].Trim() }
Melde 'Waffen-Geometrie: alle Waffen, Attachments und Haltungen sauber' ($wp.Code -eq 0 -and $wpZeile -match '^(\d+)/\1\b') $wpZeile

# Teil B: Sichtbarkeit im gerenderten 3D-Werkbankbild fuer alle 16 Waffen (ohne Verdeckung durch Haende).
# Prueft pro Waffe mindestens eine Optik/Kosmetik-Kombination sowie repraesentative Anbauten (u. a. Lauf/Magazin/Griff/Abzug).
function WerkbankWaffenBild([string]$name, [string]$waffe, [string]$bauText) {
    $ordner = Join-Path $aus "sicht\$waffe\$name"
    $sekundaer = @('pistole', 'deagle', 'revolver', 'granatwerfer', 'armbrust', 'rpg')
    $platz = if ($sekundaer -contains $waffe) { 'sekundaer' } else { 'primaer' }
    $loadout = "$platz=$waffe"
    if ($bauText -ne '') { $loadout += ";$($waffe):$bauText" }
    $null = Starte @('--szene', 'schiessstand', '--sandkasten', '--versteckt', '--schnell', '--stumm',
                     '--aufloesung', '1280x720', '--test-werkbank', '--test-werkbank-waffe', $waffe,
                     '--test-waffe-pruefbank', '--bau', $loadout, '--ausgabe', $ordner)
    return (Join-Path $ordner 'ansicht_links.png')
}

$alleWaffen = @('sturmgewehr', 'mp', 'schrotflinte', 'pistole', 'scharfschuetze', 'lmg', 'granatwerfer',
                'dmr', 'sturmgewehr_leise', 'deagle', 'revolver', 'aa12', 'p90', 'vector', 'armbrust', 'rpg')
$stichproben = @(
    @{ Waffe = 'sturmgewehr';       Name = 'optik_holo';        Bau = 'optik=holo' },
    @{ Waffe = 'sturmgewehr';       Name = 'tarn_gold';         Bau = 'kosmetik=tarn_gold' },
    @{ Waffe = 'mp';                Name = 'schalldaempfer';    Bau = 'muendung=schalldaempfer' },
    @{ Waffe = 'schrotflinte';      Name = 'griffband';         Bau = 'griff=griffband' },
    @{ Waffe = 'schrotflinte';      Name = 'schnellziel_griff'; Bau = 'griff=schnellziel_griff' },
    @{ Waffe = 'schrotflinte';      Name = 'match_abzug';       Bau = 'abzug=match_abzug' },
    @{ Waffe = 'pistole';           Name = 'lauf_carbon';       Bau = 'lauf=lauf_carbon' },
    @{ Waffe = 'pistole';           Name = 'magazin_kompakt';   Bau = 'magazin=magazin_kompakt' },
    @{ Waffe = 'scharfschuetze';    Name = 'zweibein';          Bau = 'unterlauf=zweibein' },
    @{ Waffe = 'lmg';               Name = 'gurt_200';          Bau = 'magazin=magazin_gurt_200' },
    @{ Waffe = 'granatwerfer';      Name = 'rotpunkt';          Bau = 'optik=rotpunkt' },
    @{ Waffe = 'dmr';               Name = 'zf_4x';             Bau = 'optik=zf_4x' },
    @{ Waffe = 'sturmgewehr_leise'; Name = 'tarn_magma';        Bau = 'kosmetik=tarn_magma' },
    @{ Waffe = 'deagle';            Name = 'anschlagschaft';    Bau = 'schaft=anschlagschaft' },
    @{ Waffe = 'revolver';          Name = 'jagd_kit';          Bau = 'umbau_kit=jagd_kit' },
    @{ Waffe = 'aa12';              Name = 'laser';             Bau = 'seitenschiene=laser' },
    @{ Waffe = 'p90';               Name = 'holo';              Bau = 'optik=holo' },
    @{ Waffe = 'vector';            Name = 'trommel';           Bau = 'magazin=magazin_trommel' },
    @{ Waffe = 'armbrust';          Name = 'bolzen_spreng';     Bau = 'munition=bolzen_spreng' },
    @{ Waffe = 'rpg';               Name = 'rakete_tandem';     Bau = 'munition=rakete_tandem' }
)
$nackt = @{}
foreach ($w in $alleWaffen) { $nackt[$w] = WerkbankWaffenBild 'nackt' $w '' }
$unsichtbar = New-Object System.Collections.Generic.List[string]
$sichtZeilen = New-Object System.Collections.Generic.List[string]
foreach ($probe in $stichproben) {
    $mit = WerkbankWaffenBild $probe.Name $probe.Waffe $probe.Bau
    $vergleich = Starte @('--vergleiche', $nackt[$probe.Waffe], $mit)
    $pixel = 0
    if ($vergleich.Text -match 'Abweichende Pixel: (\d+) von') { $pixel = [int]$Matches[1] }
    if ($vergleich.Code -ne 1 -or $pixel -le 0) { $unsichtbar.Add("$($probe.Name) ($($probe.Waffe))") }
    $sichtZeilen.Add(('{0,-18} {1,-20} {2,7} Pixel anders als die nackte Waffe' -f $probe.Waffe, $probe.Name, $pixel))
}
$sichtZeilen | Set-Content -Encoding UTF8 (Join-Path $aus 'sichtbarkeit.txt')
$sichtDetail = if ($unsichtbar.Count -eq 0) { "$($stichproben.Count) von $($stichproben.Count) Stichproben an allen 16 Waffen sichtbar (Liste: sichtbarkeit.txt)" } else { 'nicht sichtbar: ' + ($unsichtbar -join ', ') }
Melde 'Attachments und Skins sind an allen 16 Waffen im 3D-Modell sichtbar' ($unsichtbar.Count -eq 0) $sichtDetail

# --- 7. Wellen-Modus (M3): Bot spielt 20 s Vorbereitung und 70 s Kampf ------------
# Mit Rauchgranate, Lampe und Rotpunkt; der Bot wirft Granaten, sticht und setzt Platten ein.
$wellen = Join-Path $aus 'wellen_aufnahme.txt'
$wellenBau = 'optik=rotpunkt,seitenschiene=taschenlampe,taktisch=rauch'
$r = Starte @('--erzeuge-aufnahme', $wellen, '--szene', 'wellen', '--saat', '2026', '--takte', '5400', '--bau', $wellenBau)
$bauRauch = (Test-Path $wellen) -and ((Get-Content $wellen -TotalCount 8) -match '^bau .*taktisch=rauch')
Melde 'Wellen-Modus: Bot-Aufnahme erzeugt (90 Sekunden, feste Saat 2026), Rauchgranate steht im Bau' ($r.Code -eq 0 -and $bauRauch) ''

$w1 = Starte (@('--abspielen', $wellen, '--screenshot-takt', '5400', '--ausgabe', (Join-Path $aus 'wellen_lauf1')) + $gemeinsam)
$w2 = Starte (@('--abspielen', $wellen, '--screenshot-takt', '5400', '--ausgabe', (Join-Path $aus 'wellen_lauf2')) + $gemeinsam)
$w3 = Starte (@('--abspielen', $wellen, '--screenshot-takt', '5399', '--ende-takt', '5399', '--ausgabe', (Join-Path $aus 'wellen_gegenprobe')) + $gemeinsam)

$wellenKills = 0
$wellenSchuesse = 0
if ($w1.Text -match 'Runde: (\d+) XP, (\d+) Kills, (\d+) Kopfsch\S+, (\d+) Sch') { $wellenKills = [int]$Matches[2]; $wellenSchuesse = [int]$Matches[4] }
Melde 'Wellen-Modus: der Bot hat Welle 1 geschafft (mindestens 8 Kills)' ($wellenKills -ge 8) "$wellenKills Kills mit $wellenSchuesse Schuessen"

$summeW1 = Pruefsumme $w1.Text
$summeW2 = Pruefsumme $w2.Text
Melde 'Wellen-Modus: zwei Laeufe, gleiche Pruefsumme im Spielkern (Gegner-KI, Laufwege, Granaten)' ($summeW1 -ne '' -and $summeW1 -eq $summeW2) "$summeW1 / $summeW2"

$v7 = Starte @('--vergleiche', (Join-Path $aus 'wellen_lauf1\screenshot.png'), (Join-Path $aus 'wellen_lauf2\screenshot.png'))
Melde 'Wellen-Modus: zwei Laeufe, gleicher Screenshot' ($v7.Code -eq 0) (AbweichendePixel $v7.Text)

$g7 = Starte @('--vergleiche', (Join-Path $aus 'wellen_lauf1\screenshot.png'), (Join-Path $aus 'wellen_gegenprobe\screenshot.png'))
Melde 'Wellen-Modus: Gegenprobe (ein Takt frueher) wird als verschieden erkannt' ($g7.Code -eq 1) (AbweichendePixel $g7.Text)

# --- 7b. Waffen (M4): Testmap mit Remington 870 und Glock 17, der Bot wechselt die Waffen ---
$waffenAufnahme = Join-Path $aus 'waffen_aufnahme.txt'
$waffenLoadout = 'primaer=schrotflinte;schrotflinte:optik=rotpunkt,magazin=patronenhalter;pistole:muendung=schalldaempfer,seitenschiene=laser'
$r = Starte @('--erzeuge-aufnahme', $waffenAufnahme, '--szene', 'spiel', '--saat', '2026', '--takte', '3600', '--bau', $waffenLoadout)
$kopfW = if (Test-Path $waffenAufnahme) { (Get-Content $waffenAufnahme -TotalCount 8) -join "`n" } else { '' }
Melde 'Waffen: Bot-Aufnahme mit Remington 870 und Glock 17 erzeugt, das Loadout steht in der Aufnahme' ($r.Code -eq 0 -and $kopfW -match 'bau primaer=schrotflinte;') ''

$x1 = Starte (@('--abspielen', $waffenAufnahme, '--screenshot-takt', '3600', '--ausgabe', (Join-Path $aus 'waffen_lauf1')) + $gemeinsam)
$x2 = Starte (@('--abspielen', $waffenAufnahme, '--screenshot-takt', '3600', '--ausgabe', (Join-Path $aus 'waffen_lauf2')) + $gemeinsam)
$x3 = Starte (@('--abspielen', $waffenAufnahme, '--screenshot-takt', '3599', '--ende-takt', '3599', '--ausgabe', (Join-Path $aus 'waffen_gegenprobe')) + $gemeinsam)
$waffenKills = 0
if ($x1.Text -match 'Runde: (\d+) XP, (\d+) Kills') { $waffenKills = [int]$Matches[2] }
$wechsel = 0
foreach ($z in (Get-Content $waffenAufnahme)) { if ($z -match '^(\d+) ') { $t = [uint32]$Matches[1]; if (($t -band 262144) -or ($t -band 524288) -or ($t -band 131072)) { $wechsel++ } } }
Melde 'Waffen: der Bot kaempft mit Schrotflinte und Pistole und wechselt die Waffen (Tasten 1, 2, Mausrad)' ($waffenKills -ge 3 -and $wechsel -ge 4) "$waffenKills Kills, $wechsel Takte mit Wechseltaste"
$summeX1 = Pruefsumme $x1.Text
$summeX2 = Pruefsumme $x2.Text
Melde 'Waffen: zwei Laeufe, gleiche Pruefsumme im Spielkern (Pumpen, Patronen, Waffenwechsel)' ($summeX1 -ne '' -and $summeX1 -eq $summeX2) "$summeX1 / $summeX2"
$v8 = Starte @('--vergleiche', (Join-Path $aus 'waffen_lauf1\screenshot.png'), (Join-Path $aus 'waffen_lauf2\screenshot.png'))
Melde 'Waffen: zwei Laeufe, gleicher Screenshot' ($v8.Code -eq 0) (AbweichendePixel $v8.Text)
$g8 = Starte @('--vergleiche', (Join-Path $aus 'waffen_lauf1\screenshot.png'), (Join-Path $aus 'waffen_gegenprobe\screenshot.png'))
Melde 'Waffen: Gegenprobe (ein Takt frueher) wird als verschieden erkannt' ($g8.Code -eq 1) (AbweichendePixel $g8.Text)

# Wellen-Modus mit der MP5: Der Bot schafft Welle 1.
$mpAufnahme = Join-Path $aus 'wellen_mp_aufnahme.txt'
$r = Starte @('--erzeuge-aufnahme', $mpAufnahme, '--szene', 'wellen', '--saat', '2026', '--takte', '5400', '--bau', 'primaer=mp;mp:optik=holo,unterlauf=vertikalgriff')
$m1 = Starte (@('--abspielen', $mpAufnahme, '--screenshot-takt', '5400', '--ausgabe', (Join-Path $aus 'wellen_mp')) + $gemeinsam)
$mpKills = 0
if ($m1.Text -match 'Runde: (\d+) XP, (\d+) Kills') { $mpKills = [int]$Matches[2] }
Melde 'Waffen: der Bot schafft mit der MP5 Welle 1 im Wellen-Modus (mindestens 8 Kills)' ($r.Code -eq 0 -and $mpKills -ge 8) "$mpKills Kills"

# --- 7b2. Sniper-Einschub: Wellen-Modus mit der L115A3 (Repetieren, Wackeln im Visier, Durchschuss) ---
$snAufnahme = Join-Path $aus 'wellen_sniper_aufnahme.txt'
$r = Starte @('--erzeuge-aufnahme', $snAufnahme, '--szene', 'wellen', '--saat', '2026', '--takte', '5400', '--bau', 'primaer=scharfschuetze;scharfschuetze:unterlauf=zweibein,muendung=schalldaempfer')
$s1 = Starte (@('--abspielen', $snAufnahme, '--screenshot-takt', '5400', '--ausgabe', (Join-Path $aus 'wellen_sniper1')) + $gemeinsam)
$s2 = Starte (@('--abspielen', $snAufnahme, '--screenshot-takt', '5400', '--ausgabe', (Join-Path $aus 'wellen_sniper2')) + $gemeinsam)
$snKills = 0
if ($s1.Text -match 'Runde: (\d+) XP, (\d+) Kills') { $snKills = [int]$Matches[2] }
Melde 'Sniper: der Bot kaempft mit der L115A3 im Wellen-Modus (mindestens 3 Kills)' ($r.Code -eq 0 -and $snKills -ge 3) "$snKills Kills"
$summeS1 = Pruefsumme $s1.Text
$summeS2 = Pruefsumme $s2.Text
Melde 'Sniper: zwei Laeufe, gleiche Pruefsumme im Spielkern (Repetieren, Wackeln, Durchschuss)' ($summeS1 -ne '' -and $summeS1 -eq $summeS2) "$summeS1 / $summeS2"
$v9 = Starte @('--vergleiche', (Join-Path $aus 'wellen_sniper1\screenshot.png'), (Join-Path $aus 'wellen_sniper2\screenshot.png'))
Melde 'Sniper: zwei Laeufe, gleicher Screenshot' ($v9.Code -eq 0) (AbweichendePixel $v9.Text)

# --- 7c. Fortschritt (M4b) -------------------------------------------------------
# Eine Bot-Runde mit der MP5 (200 s) wird mit einem eigenen Test-Spielstand abgespielt (nie mit dem echten).
$fsOrdner = Join-Path $aus 'fortschritt'
New-Item -ItemType Directory -Force $fsOrdner | Out-Null
$fsAufnahme = Join-Path $fsOrdner 'bot_mp.txt'
$null = Starte @('--erzeuge-aufnahme', $fsAufnahme, '--szene', 'wellen', '--saat', '5', '--takte', '12000', '--bau', 'primaer=mp')
$fsDatei = Join-Path $fsOrdner 'spielstand.toml'
function SpielerXp([string]$datei) {
    foreach ($z in (Get-Content $datei)) { if ($z -match '^spieler_xp\s*=\s*(\d+)') { return [int]$Matches[1] } }
    return -1
}
function Runden([string]$datei) {
    foreach ($z in (Get-Content $datei)) { if ($z -match '^runden\s*=\s*(\d+)') { return [int]$Matches[1] } }
    return -1
}
$fsGemeinsam = @('--versteckt', '--schnell', '--stumm', '--heute', '2026-11-21', '--fortschritt', $fsDatei)
$f1 = Starte (@('--abspielen', $fsAufnahme, '--ausgabe', (Join-Path $fsOrdner 'lauf1')) + $fsGemeinsam)
$xp1 = if (Test-Path $fsDatei) { SpielerXp $fsDatei } else { -1 }
$gespeichert = ([regex]::Matches($f1.Text, 'Spielstand gespeichert \(nach der Welle\)')).Count
$waffenlevel = $f1.Text -match 'Fortschritt \(Takt \d+\): \S+ Level 2'
Melde 'Fortschritt: eine Runde bringt XP, ein Waffenlevel, und der Spielstand wird nach jeder Welle gespeichert' ($xp1 -gt 0 -and $gespeichert -ge 1 -and $waffenlevel) "$xp1 Spieler-XP, $gespeichert-mal nach einer Welle gespeichert"

$f2 = Starte (@('--abspielen', $fsAufnahme, '--ausgabe', (Join-Path $fsOrdner 'lauf2')) + $fsGemeinsam)
$xp2 = SpielerXp $fsDatei
$runden2 = Runden $fsDatei
$geladen = $f2.Text -match "Spielstand: .*spielstand\.toml, Spielerlevel \d+ \($xp1 XP\)"
# Erledigte Aufgaben bringen Extra-XP. Welche Aufgaben gezogen werden, ist bei jedem neuen
# Spielstand anders; ohne sie bringt die zweite (gleiche) Runde genau so viele XP wie die erste.
function AufgabenXp([string]$text) {
    $summe = 0
    foreach ($m in [regex]::Matches($text, 'Aufgabe erledigt: [^\r\n]*\(\+(\d+) XP\)')) { $summe += [int]$m.Groups[1].Value }
    return $summe
}
$a1 = AufgabenXp $f1.Text
$a2 = AufgabenXp $f2.Text
$erwartetXp2 = 2 * ($xp1 - $a1) + $a1 + $a2
Melde 'Fortschritt: nach dem Neustart ist alles noch da (zweite Runde zaehlt dazu)' ($geladen -and $xp2 -eq $erwartetXp2 -and $runden2 -eq 2) "nach Runde 1: $xp1 XP, nach Runde 2: $xp2 XP (davon Aufgaben: $a1 und $a2 XP), $runden2 Runden"
$sicherung = Join-Path $fsOrdner 'spielstand.sicherung.toml'
Melde 'Fortschritt: neben dem Spielstand liegt eine Sicherung der vorigen Fassung' ((Test-Path $sicherung) -and (SpielerXp $sicherung) -gt 0 -and (SpielerXp $sicherung) -le $xp2) ''

# Kaputte Datei: Die Sicherung wird geladen, die kaputte Datei beiseitegelegt, die Sicherung bleibt.
$xpSicherung = SpielerXp $sicherung
$stempelSicherung = DateiStempel $sicherung
Set-Content -Encoding UTF8 $fsDatei "version = 1`nspieler_xp = [[[ kaputt (Absturz beim Schreiben)"
$f3 = Starte (@('--abspielen', $fsAufnahme, '--ende-takt', '600', '--ausgabe', (Join-Path $fsOrdner 'lauf3')) + $fsGemeinsam)
$kaputt = Join-Path $fsOrdner 'spielstand.kaputt.toml'
$ausSicherung = $f3.Text -match 'aus der Sicherung'
$beiseite = (Test-Path $kaputt) -and ((Get-Content $kaputt -Raw) -match 'kaputt \(Absturz')
$f4 = Starte (@('--abspielen', $fsAufnahme, '--ende-takt', '60', '--ausgabe', (Join-Path $fsOrdner 'lauf4')) + $fsGemeinsam)
$wiederGut = ($f4.Text -match "Spielstand: .*spielstand\.toml, Spielerlevel \d+ \($xpSicherung XP\)") -and -not ($f4.Text -match 'aus der Sicherung')
Melde 'Fortschritt: kaputter Spielstand - Sicherung geladen, kaputte Datei beiseitegelegt, danach wieder normal' ($ausSicherung -and $beiseite -and $wiederGut -and (DateiStempel $sicherung) -eq $stempelSicherung) "Sicherung mit $xpSicherung XP geladen"

# Sandkasten: alles frei, nichts wird gespeichert.
$sandOrdner = Join-Path $aus 'sandkasten'
$sand = Starte @('--szene', 'schiessstand', '--sandkasten', '--versteckt', '--schnell', '--stumm', '--ende-takt', '120', '--bau', 'primaer=schrotflinte;taktisch=rauch;perks=plattenprofi,pluenderer,schwere_weste;schrotflinte:optik=waermebild,umbau_kit=halbautomatik_umbau', '--ausgabe', $sandOrdner)
$sandAlles = $sand.Text -match 'Loadout: primaer=schrotflinte;taktisch=rauch;perks=plattenprofi,pluenderer,schwere_weste;schrotflinte:optik=waermebild,umbau_kit=halbautomatik_umbau'
Melde 'Sandkasten: alles frei (gesperrte Waffe, Teile und Perks bleiben dran), kein Spielstand' ($sandAlles -and $sand.Text -match 'Spielstand: aus \(Sandkasten') ''

# Perks laufen pixelgleich ab (sie stehen im Loadout und damit in der Aufnahme).
$perkAufnahme = Join-Path $aus 'perks_aufnahme.txt'
$perkLoadout = 'primaer=mp;perks=schnelle_haende,munitionsgurt,zaeh;mp:optik=holo'
$r = Starte @('--erzeuge-aufnahme', $perkAufnahme, '--szene', 'wellen', '--saat', '77', '--takte', '4200', '--bau', $perkLoadout)
$kopfP = if (Test-Path $perkAufnahme) { (Get-Content $perkAufnahme -TotalCount 8) -join "`n" } else { '' }
Melde 'Perks: Bot-Aufnahme mit drei Perks erzeugt, die Perks stehen in der Aufnahme' ($r.Code -eq 0 -and $kopfP -match 'perks=schnelle_haende,munitionsgurt,zaeh') ''
$p1 = Starte (@('--abspielen', $perkAufnahme, '--screenshot-takt', '4200', '--ausgabe', (Join-Path $aus 'perks_lauf1')) + $gemeinsam)
$p2 = Starte (@('--abspielen', $perkAufnahme, '--screenshot-takt', '4200', '--ausgabe', (Join-Path $aus 'perks_lauf2')) + $gemeinsam)
$p3 = Starte (@('--abspielen', $perkAufnahme, '--screenshot-takt', '4199', '--ende-takt', '4199', '--ausgabe', (Join-Path $aus 'perks_gegenprobe')) + $gemeinsam)
$summeP1 = Pruefsumme $p1.Text
$summeP2 = Pruefsumme $p2.Text
Melde 'Perks: zwei Laeufe, gleiche Pruefsumme im Spielkern' ($summeP1 -ne '' -and $summeP1 -eq $summeP2) "$summeP1 / $summeP2"
$v9 = Starte @('--vergleiche', (Join-Path $aus 'perks_lauf1\screenshot.png'), (Join-Path $aus 'perks_lauf2\screenshot.png'))
Melde 'Perks: zwei Laeufe, gleicher Screenshot' ($v9.Code -eq 0) (AbweichendePixel $v9.Text)
$g9 = Starte @('--vergleiche', (Join-Path $aus 'perks_lauf1\screenshot.png'), (Join-Path $aus 'perks_gegenprobe\screenshot.png'))
Melde 'Perks: Gegenprobe (ein Takt frueher) wird als verschieden erkannt' ($g9.Code -eq 1) (AbweichendePixel $g9.Text)

# --- 8. Server (M3): 50 Gegner gleichzeitig, 2 Minuten Spielzeit im Schnelldurchlauf ---
# Grenze fuer das NAS (Abschnitt 11): unter 50 % eines Kerns, also jeder Takt im Schnitt
# unter 8,3 ms. Auf diesem PC muss es deutlich schneller gehen.
$server = Join-Path $wurzel 'build\release\bin\milly_server.exe'
if (Test-Path $server) {
    $serverText = & $server --schnell --dauer 120 --gegner 50 --werte (Join-Path $wurzel 'werte') 2>&1 | Out-String
    $serverText | Set-Content -Encoding UTF8 (Join-Path $aus 'server.txt')
    $schnitt = 99.0
    $hoechst = 99.0
    $gegnerSchnitt = 0.0
    if ($serverText -match 'Schnitt ([0-9.]+) ms, 99 % unter ([0-9.]+) ms, hoechstens ([0-9.]+) ms') { $schnitt = [double]$Matches[1]; $hoechst = [double]$Matches[3] }
    if ($serverText -match 'im Schnitt ([0-9.]+)') { $gegnerSchnitt = [double]$Matches[1] }
    Melde 'Server: 50 Gegner gleichzeitig, Rechenzeit pro Takt weit unter der Grenze' ($gegnerSchnitt -ge 45 -and $schnitt -lt 2.0) ("{0:N1} Gegner im Schnitt, {1:N3} ms pro Takt im Schnitt, hoechstens {2:N3} ms (erlaubt im Schnitt 8,3 ms)" -f $gegnerSchnitt, $schnitt, $hoechst)
    # Normale Wellen, Bot unverwundbar, 20 Minuten Spielzeit: Jede Welle muss enden (kein Gegner haengt fest).
    $wellenText = & $server --wellen --schnell --dauer 1200 --saat 2026 --werte (Join-Path $wurzel 'werte') 2>&1 | Out-String
    $wellenText | Set-Content -Encoding UTF8 (Join-Path $aus 'server_wellen.txt')
    $erreicht = 0
    $laengste = 9999.0
    if ($wellenText -match 'Welle erreicht:\s+(\d+)') { $erreicht = [int]$Matches[1] }
    if ($wellenText -match 'Laengste Welle:\s+Welle \d+, ([0-9.]+) s') { $laengste = [double]$Matches[1] }
    Melde 'Wellen enden: Bot (unverwundbar) spielt 20 Minuten normale Wellen' ($erreicht -ge 12 -and $laengste -lt 300) ("Welle $erreicht erreicht, laengste Welle {0:N0} s (Grenze: mindestens Welle 12, keine Welle ueber 300 s)" -f $laengste)
} else {
    Melde 'Server: 50 Gegner gleichzeitig' $false 'milly_server.exe fehlt'
}

# --- 9. M5d, Schritt 14: Hauptmenue, Pause, Koop-Reiter, Kamerafahrt, Sandkasten ---
# Alle Menues werden mit verstecktem Fenster geoeffnet und als Bild gespeichert (--test-bild).
$m5d = Join-Path $aus 'm5d'
function MenueBild([string]$name, [string[]]$zusatz = @()) {
    $ordner = Join-Path $m5d $name
    $lauf = Starte (@('--test-bild', $name, '--versteckt', '--stumm', '--fenster', '1280x720', '--aufloesung', '1280x720',
                      '--saat', '7', '--ausgabe', $ordner) + $zusatz)
    $datei = Join-Path $ordner "$name.png"
    $ok = $lauf.Code -eq 0 -and (Test-Path $datei) -and ((Get-Item $datei).Length -gt 40000)
    return [pscustomobject]@{ Ok = $ok; Text = $lauf.Text; Ordner = $ordner }
}
$menueNamen = @('hauptmenue', 'spielen', 'pause', 'frage', 'werkbank', 'loadout', 'fortschritt', 'einstellungen', 'auswertung')
$menueFehler = @()
$hauptBild = $null
foreach ($n in $menueNamen) {
    $b = MenueBild $n
    if ($n -eq 'hauptmenue') { $hauptBild = $b }
    if (-not $b.Ok) { $menueFehler += $n }
}
Melde 'M5d: Hauptmenue, Spielen, Pause, Rueckfrage, Werkbank (2 Reiter), Fortschritt-Menue, Einstellungen und Auswertung oeffnen sich (Bilder)' ($menueFehler.Count -eq 0) $(if ($menueFehler.Count -eq 0) { "$($menueNamen.Count) Bilder in ergebnisse\pruefungen\m5d" } else { 'fehlt: ' + ($menueFehler -join ', ') })

# Das Fortschritt-Menue (eigenes Menue seit dem 24.11.2026) mit einer Kopie des Test-Spielstands aus 7c: seine drei
# Reiter und der Weg aus der Pause (dort "klickt" der Testschalter den Eintrag "Fortschritt").
$fmStand = Join-Path $m5d 'fortschritt_menue_spielstand.toml'
if (Test-Path $fsDatei) { Copy-Item $fsDatei $fmStand -Force }
$fmFehler = @()
$fmPause = $null
foreach ($n in @('fortschritt', 'fortschritt_waffen', 'statistik', 'pause_fortschritt')) {
    $b = MenueBild $n @('--fortschritt', $fmStand, '--heute', '2026-11-21')
    if ($n -eq 'pause_fortschritt') { $fmPause = $b }
    if (-not $b.Ok) { $fmFehler += $n }
}
# Das Protokoll als UTF-8-Datei lesen (die Ausgabe im Fenster kommt je nach Zeichensatz der Konsole anders an).
$fmProtokoll = Join-Path $fmPause.Ordner 'protokoll.txt'
$fmGeoeffnet = (Test-Path $fmProtokoll) -and ([IO.File]::ReadAllText($fmProtokoll, [Text.Encoding]::UTF8) -match 'Fortschritt-Men. ge.ffnet')
Melde 'M5d: Das Fortschritt-Menue zeigt seine drei Reiter mit einem Spielstand und oeffnet sich aus der Pause' ($fmFehler.Count -eq 0 -and $fmGeoeffnet) $(if ($fmFehler.Count -eq 0) { "4 Bilder; aus der Pause geoeffnet: $(if ($fmGeoeffnet) { 'ja' } else { 'NEIN' })" } else { 'fehlt: ' + ($fmFehler -join ', ') })

# Das Loadout auf dem Tisch: Waffe, Pistole, Granaten, Platten; hinter dem Tor das Gelaende.
$szeneMuster = 'Men.-Szene: Prim.rwaffe (\d+) Teile, Pistole (\d+), Granaten (\d+), Platten (\d+), Lobby-Figuren (\d+), Gel.nde vor dem Tor (\d+)'
$tischOk = $false
$tischText = 'keine Zeile im Protokoll'
$teileStandard = 0
if ($hauptBild.Text -match $szeneMuster) {
    $teileStandard = [int]$Matches[1]
    $tischOk = ([int]$Matches[1] -gt 20) -and ([int]$Matches[2] -gt 10) -and ([int]$Matches[3] -gt 0) -and ([int]$Matches[4] -gt 0) -and ([int]$Matches[6] -gt 300)
    $tischText = "Waffe $($Matches[1]) Teile, Pistole $($Matches[2]), Granaten $($Matches[3]), Platten $($Matches[4]), Gelaende $($Matches[6])"
}
Melde 'M5d: Im Hauptmenue liegt das Loadout auf dem Tisch, hinter dem Tor steht das Gelaende' $tischOk $tischText
# Ein anderes Loadout ergibt eine andere Waffe auf dem Tisch (das Bild folgt dem Bau).
$sniperBild = MenueBild 'hauptmenue' @('--bau', 'primaer=scharfschuetze;scharfschuetze:optik=zf_4x,muendung=schalldaempfer', '--ausgabe', (Join-Path $m5d 'hauptmenue_sniper'))
$teileSniper = 0
if ($sniperBild.Text -match $szeneMuster) { $teileSniper = [int]$Matches[1] }
Melde 'M5d: Ein anderes Loadout legt eine andere Waffe auf den Tisch' ($teileSniper -gt 20 -and $teileSniper -ne $teileStandard -and $sniperBild.Text -match 'Loadout: primaer=scharfschuetze') "Standard $teileStandard Teile, L115A3 mit Zielfernrohr und Schalldaempfer $teileSniper Teile"

# Kamerafahrt Hauptmenue -> Werkbank: acht Bilder, am Ende ist die Werkbank offen.
$fahrtOrdner = Join-Path $m5d 'fahrt'
$fahrt = Starte @('--test-bild', 'fahrt', '--versteckt', '--stumm', '--fenster', '1280x720', '--aufloesung', '1280x720', '--saat', '7', '--ausgabe', $fahrtOrdner)
$fahrtBilder = @(Get-ChildItem (Join-Path $fahrtOrdner 'fahrt_*.png') -ErrorAction SilentlyContinue).Count
Melde 'M5d: Kamerafahrt vom Hauptmenue zur Werkbank (acht Bilder, danach ist die Werkbank offen)' ($fahrt.Code -eq 0 -and $fahrtBilder -eq 8 -and $fahrt.Text -match 'Werkbank ge.ffnet \(aus dem Hauptmen') "$fahrtBilder Bilder"

# Ladebild beim Start.
$ladeOrdner = Join-Path $m5d 'ladebild'
$lade = Starte @('--test-bild', 'ladebild', '--versteckt', '--stumm', '--fenster', '1280x720', '--aufloesung', '1280x720', '--ausgabe', $ladeOrdner)
Melde 'M5d: Ladebild beim Start (Bild)' ($lade.Code -eq 0 -and (Test-Path (Join-Path $ladeOrdner 'ladebild.png')) -and $lade.Text -notmatch 'FEHLER') ''

# Mitgelieferte Schrift: Es wird keine Schrift aus dem Windows-Ordner gebraucht.
Melde 'M5d: Menues und Anzeige benutzen die mitgelieferte Schrift' ($hauptBild.Text -match 'Schrift: Barlow Semi Condensed \(mitgeliefert') ''

# Koop-Reiter: Ein Server, den es nicht gibt, wird als "nicht erreichbar" gezeigt; das Menue haengt dabei nicht.
$uhr = [System.Diagnostics.Stopwatch]::StartNew()
$koopBild = MenueBild 'koop' @('--server', '127.0.0.1', '--port', '27991', '--test-bild-nach', '4.5')
$uhr.Stop()
$bilderZahl = 0
if ($koopBild.Text -match 'Ende nach [0-9.]+ s, (\d+) Bildern') { $bilderZahl = [int]$Matches[1] }
Melde 'M5d: Koop-Reiter zeigt einen stummen Server als "nicht erreichbar", das Menue laeuft dabei weiter' ($koopBild.Ok -and $koopBild.Text -match 'Koop-Reiter: Server 127\.0\.0\.1:27991 nicht erreichbar' -and $bilderZahl -gt 200 -and $uhr.Elapsed.TotalSeconds -lt 20) ("{0} Bilder in {1:N1} s" -f $bilderZahl, $uhr.Elapsed.TotalSeconds)

# Sandkasten: Spielstand und Bauten bleiben unberuehrt (eigenes Skript mit Gegenprobe).
$sandText = & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $wurzel 'werkzeuge\nachweise\m5d_sandkasten_pruefen.ps1') 2>&1 | Out-String
$sandCode = $LASTEXITCODE
$sandText | Set-Content -Encoding UTF8 (Join-Path $aus 'm5d_sandkasten.txt')
$sandBestanden = ([regex]::Matches($sandText, 'BESTANDEN')).Count
Melde 'M5d: Hauptmenue -> Sandkasten -> Werkbank umbauen -> Hauptmenue laesst Spielstand und Bauten unveraendert (mit Gegenprobe)' ($sandCode -eq 0 -and $sandBestanden -ge 15) "$sandBestanden Einzelpunkte bestanden"

# --- 10. M5d, Schritt 15: Einstellungen (vier Reiter, 15-s-Rueckkehr, Neustart, umbelegte Taste) ---
$s15Text = & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $wurzel 'werkzeuge\nachweise\m5d_schritt15_pruefen.ps1') 2>&1 | Out-String
$s15Code = $LASTEXITCODE
$s15Text | Set-Content -Encoding UTF8 (Join-Path $aus 'm5d_schritt15.txt')
$s15Bestanden = ([regex]::Matches($s15Text, '\[BESTANDEN\]')).Count
Melde 'M5d (Schritt 15): Vier Reiter, Konflikt-Warnung, 15-s-Rueckkehr, Neustart, alte Datei und umbelegte Taste' ($s15Code -eq 0 -and $s15Bestanden -ge 12) "$s15Bestanden Einzelpunkte bestanden"

# --- 11. M5d, Schritt 16: Symbole, Anzeige, Werkbank, Perk-Plaetze, Auswertung, Statistik ---
$s16Text = & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $wurzel 'werkzeuge\nachweise\m5d_schritt16_pruefen.ps1') 2>&1 | Out-String
$s16Code = $LASTEXITCODE
$s16Bestanden = 0
if ($s16Text -match 'Schritt 16: (\d+) von (\d+) bestanden') { $s16Bestanden = [int]$Matches[1] }
Melde 'M5d (Schritt 16): Symbole, Bilder in drei Aufloesungen, Pruefsummen, Schiessstand-Test und Perk-Plaetze' ($s16Code -eq 0 -and $s16Bestanden -ge 11) "$s16Bestanden Einzelpunkte bestanden"

# --- 12. M5d, Schritt 17: Rahmen (Alt-Tab, Bildformate, Meldungen, Absturzbericht, Milly.exe, Erster Start, Texte, Paket, Updater) ---
$s17Text = & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $wurzel 'werkzeuge\nachweise\m5d_schritt17_pruefen.ps1') -Kurz 2>&1 | Out-String
$s17Code = $LASTEXITCODE
$s17Text | Set-Content -Encoding UTF8 (Join-Path $aus 'm5d_schritt17.txt')
$s17Bestanden = 0
if ($s17Text -match 'ERGEBNIS: (\d+) von (\d+) bestanden') { $s17Bestanden = [int]$Matches[1] }
Melde 'M5d (Schritt 17): Rahmen, Bildformate, Meldungen, Absturzbericht, Milly.exe, Erster Start, Texte, Paket und Updater' ($s17Code -eq 0 -and $s17Bestanden -ge 11) "$s17Bestanden Einzelpunkte bestanden"

# --- Der echte Spielstand und die echten Bauten sind unveraendert (M4b) -------------
$geaendert = @()
foreach ($d in $echteDateien) { if ((DateiStempel (Join-Path $wurzel $d)) -ne $stempelVorher[$d]) { $geaendert += $d } }
Melde 'Echter Spielstand und echte Bauten: von den Pruefungen nicht angefasst' ($geaendert.Count -eq 0) $(if ($geaendert.Count -eq 0) { 'spielstand.toml, Sicherung und bauten.toml unveraendert' } else { 'geaendert: ' + ($geaendert -join ', ') })

# --- Zusammenfassung ----------------------------------------------------------
$kopf = "Milly - automatische Pruefungen - $(Get-Date -Format 'dd.MM.yyyy HH:mm:ss')"
$schluss = "$bestanden von $gesamt Pruefungen bestanden"
Write-Host ''
Write-Host $schluss
(@($kopf, '') + $zeilen + @('', $schluss)) | Set-Content -Encoding UTF8 (Join-Path $aus 'ergebnis.txt')
Write-Host "Ergebnis gespeichert: ergebnisse\pruefungen\ergebnis.txt"

if ($bestanden -eq $gesamt) { exit 0 } else { exit 1 }
