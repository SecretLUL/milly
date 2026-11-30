# M5d, Schritt 17 ("Rahmen" + Selbst-Updater): gezielte Pruefung (verstecktes Fenster, ohne Ton).
# Prueft Alt-Tab, Bildformate (16:10, 21:9, 4:3), Meldungen & Absturzbericht, Milly.exe & Startdateien,
# Erster Start, zentrale Texte (+ Gegenprobe), Koop-Paket, Updater-Werkzeuge und feste Aufnahmen.
# Die echten Dateien des Spielers (spielstand.toml, bauten.toml, einstellungen.toml) bleiben unberuehrt.
#
#   powershell -ExecutionPolicy Bypass -File werkzeuge\nachweise\m5d_schritt17_pruefen.ps1
#   powershell -ExecutionPolicy Bypass -File werkzeuge\nachweise\m5d_schritt17_pruefen.ps1 -Kurz
param(
    [switch]$Kurz
)

$ErrorActionPreference = 'Continue'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
$wurzel = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Set-Location $wurzel

$milly = Join-Path $wurzel 'build\release\bin\milly.exe'
$serverExe = Join-Path $wurzel 'build\release\bin\milly_server.exe'
if (-not (Test-Path $milly)) { Write-Host 'FEHLER: build\release\bin\milly.exe fehlt.'; exit 1 }

$aus = Join-Path $wurzel 'ergebnisse\m5d_nachweise\schritt17\pruefung'
New-Item -ItemType Directory -Force $aus | Out-Null

$echte = @('spielstand.toml', 'bauten.toml', 'einstellungen.toml') | Where-Object { Test-Path (Join-Path $wurzel $_) }
$vorher = $echte | ForEach-Object { (Get-FileHash (Join-Path $wurzel $_) -Algorithm SHA256).Hash }

$kopien = Join-Path $aus 'kopien'
New-Item -ItemType Directory -Force $kopien | Out-Null
foreach ($d in $echte) { Copy-Item (Join-Path $wurzel $d) (Join-Path $kopien $d) -Force }
$bautenKopie = Join-Path $kopien 'bauten.toml'
$standKopie = Join-Path $kopien 'spielstand.toml'
$einstKopie = Join-Path $kopien 'einstellungen.toml'

$ok = 0
$gesamt = 0
function Pruefe([string]$name, [bool]$gut, [string]$detail = '') {
    $script:gesamt++
    if ($gut) {
        $script:ok++
        $z = if ($detail -ne '') { " ($detail)" } else { '' }
        Write-Host "[OK]     $name$z"
    } else {
        Write-Host "[FEHLER] $name : $detail"
    }
}

# 1. 17.1 Alt-Tab: allein pausiert das Spiel, wenn der Fokus weggeht
$altDir = Join-Path $aus 'alt_tab'
& $milly --szene wellen --versteckt --stumm --fenster 1280x720 --aufloesung 1280x720 --saat 1 `
    --test-fokus-weg 0.5 --test-bild alt_tab --test-bild-nach 1.2 --ausgabe $altDir *> $null
$altCode = $LASTEXITCODE
$altLog = if (Test-Path (Join-Path $altDir 'protokoll.txt')) { Get-Content -Raw -Encoding UTF8 (Join-Path $altDir 'protokoll.txt') } else { '' }
$altOk = ($altCode -eq 0) -and (Test-Path (Join-Path $altDir 'alt_tab.png')) -and
         ($altLog -match 'Pause: Das Fenster ist nicht mehr im Vordergrund') -and
         ($altLog -match 'Alt-Tab-Probe: Pause offen') -and
         ($altLog -match 'Texte: keins fehlt')
Pruefe '17.1 Alt-Tab pausiert allein bei Fokusverlust' $altOk "Code=$altCode"

# 2. 17.3 Verstaendliche Meldungen statt Absturz (fehlender Ordner, kaputte Werte, fehlende Sprachdatei)
$m1 = & $milly --szene wellen --versteckt --stumm --werte (Join-Path $aus 'gibt_es_nicht') 2>&1 | Out-String
$c1 = $LASTEXITCODE
$kaputtDir = Join-Path $aus 'kaputt_werte'
if (Test-Path $kaputtDir) { Remove-Item -Recurse -Force $kaputtDir }
Copy-Item -Recurse (Join-Path $wurzel 'werte') $kaputtDir
Add-Content -Path (Join-Path $kaputtDir 'waffen.toml') -Value "`nkaputt = ???"
$m2 = & $milly --szene wellen --versteckt --stumm --werte $kaputtDir 2>&1 | Out-String
$c2 = $LASTEXITCODE
$m3 = & $milly --szene wellen --versteckt --stumm --sprache (Join-Path $aus 'fehlt.toml') 2>&1 | Out-String
$c3 = $LASTEXITCODE
Pruefe '17.3 Meldung bei fehlendem/kaputtem Werte-Ordner und fehlender Sprache' `
    ($c1 -eq 2 -and $c2 -eq 2 -and $c3 -eq 2 -and ($m1 -match 'fehlt') -and ($m2 -match 'waffen\.toml') -and ($m3 -match 'Sprachdatei')) `
    "Codes=$c1/$c2/$c3"

# 3. 17.3 Absturzbericht schreibt .txt und .dmp
$absturzDir = Join-Path $aus 'absturz'
if (Test-Path $absturzDir) { Remove-Item -Recurse -Force $absturzDir }
New-Item -ItemType Directory -Force $absturzDir | Out-Null
& $milly --szene probe --versteckt --stumm --fenster 640x360 --aufloesung 640x360 --test-absturz --ausgabe $absturzDir *> $null
$txtDateien = @(Get-ChildItem $absturzDir -Filter 'absturz_*.txt' -ErrorAction SilentlyContinue)
$dmpDateien = @(Get-ChildItem $absturzDir -Filter 'absturz_*.dmp' -ErrorAction SilentlyContinue)
$txtInhalt = if ($txtDateien.Count -gt 0) { Get-Content -Raw -Encoding UTF8 $txtDateien[0].FullName } else { '' }
Pruefe '17.3 Absturzbericht (.txt + .dmp) bei absichtlichem Absturz' `
    ($txtDateien.Count -ge 1 -and $dmpDateien.Count -ge 1 -and ($txtInhalt -match 'absichtlicher Absturz') -and ($txtInhalt -match 'Programm:')) `
    "txt=$($txtDateien.Count), dmp=$($dmpDateien.Count)"

# 4. 17.4 Milly.exe, Symbol und Startdateien in werkzeuge\start
$wurzelBats = @(Get-ChildItem $wurzel -Filter '*.bat' | Select-Object -ExpandProperty Name)
$startBats = @(Get-ChildItem (Join-Path $wurzel 'werkzeuge\start') -Filter '*.bat' -ErrorAction SilentlyContinue)
$allePfadeGut = $true
foreach ($b in $startBats) {
    $inh = Get-Content -Raw $b.FullName
    if ($inh -notmatch 'cd /d "%~dp0\.\.\\\.\."') { $allePfadeGut = $false }
}
$startOk = (Test-Path (Join-Path $wurzel 'Milly.exe')) -and
           (Test-Path (Join-Path $wurzel 'assets\milly.svg')) -and
           (Test-Path (Join-Path $wurzel 'darstellung\milly.ico')) -and
           ($wurzelBats.Count -eq 1 -and ($wurzelBats -contains 'release.bat')) -and
           (Test-Path (Join-Path $wurzel 'werkzeuge\bauen.bat')) -and
           ($startBats.Count -eq 12) -and $allePfadeGut
Pruefe '17.4 Milly.exe, Symbol und aufgeraeumte .bat-Dateien in werkzeuge\start' $startOk `
    "Root-Bats=$($wurzelBats -join ','), start=$($startBats.Count)"

# 5. 17.5 Erster Start (ohne einstellungen.toml)
$esDir = Join-Path $aus 'erster_start'
$esEinst = Join-Path $esDir 'noch_nicht_da.toml'
if (Test-Path $esEinst) { Remove-Item -Force $esEinst }
& $milly --versteckt --stumm --fenster 1280x720 --aufloesung 1280x720 --saat 1 `
    --einstellungen $esEinst --test-bild erster_start --test-bild-nach 0.8 --ausgabe $esDir *> $null
$esCode = $LASTEXITCODE
$esLog = if (Test-Path (Join-Path $esDir 'protokoll.txt')) { Get-Content -Raw -Encoding UTF8 (Join-Path $esDir 'protokoll.txt') } else { '' }
Pruefe '17.5 Erster Start erscheint ohne einstellungen.toml' `
    ($esCode -eq 0 -and (Test-Path (Join-Path $esDir 'erster_start.png')) -and ($esLog -match 'Erster Start:') -and ($esLog -match 'Texte: keins fehlt')) `
    "Code=$esCode"

# 6. 17.6 Zentrale Texte: TOML-Pruefung + alle Code-Schluessel vorhanden + Gegenprobe mit geaenderter Datei
$pyCheck = @'
import pathlib, re, sys, tomllib
data = tomllib.loads(pathlib.Path('assets/sprachen/de.toml').read_text('utf-8'))
keys = {f'{sec}.{k}' for sec, tbl in data.items() for k in tbl}
used = set()
for p in pathlib.Path('darstellung').glob('*'):
    if p.suffix not in ('.cpp', '.h'): continue
    txt = p.read_text('utf-8', errors='replace')
    for m in re.finditer(r'\bTf?\(\s*"([a-z0-9_.]+)"', txt):
        used.add(m.group(1))
for m in re.finditer(r'\{"([a-z0-9_]+)",', pathlib.Path('darstellung/tasten.cpp').read_text('utf-8')):
    k = f'tasten.aktion_{m.group(1)}'
    if k in keys: used.add(k)
missing = sorted(used - keys)
print(f'KEYS={len(keys)} MISSING={len(missing)}')
if missing:
    print('MISSING_LIST=' + ','.join(missing))
    sys.exit(1)
'@ | python - 2>&1 | Out-String
$pyCode = $LASTEXITCODE

# Gegenprobe: zwei Texte in einer Kopie aendern -> das Hauptmenue-Bild muss anders aussehen
$spracheDir = Join-Path $aus 'sprache_probe'
New-Item -ItemType Directory -Force $spracheDir | Out-Null
$enProbe = Join-Path $spracheDir 'probe.toml'
$deInhalt = [System.IO.File]::ReadAllText((Join-Path $wurzel 'assets\sprachen\de.toml'))
$deInhalt = $deInhalt.Replace('spielen = "SPIELEN"', 'spielen = "PLAY NOW"').Replace('werkbank = "WERKBANK"', 'werkbank = "WORKBENCH"')
[System.IO.File]::WriteAllText($enProbe, $deInhalt, (New-Object System.Text.UTF8Encoding($false)))
$normDir = Join-Path $spracheDir 'norm'
$altSprDir = Join-Path $spracheDir 'anders'
& $milly --versteckt --stumm --fenster 1280x720 --aufloesung 1280x720 --saat 7 --test-bild hauptmenue --test-bild-nach 0.8 --ausgabe $normDir *> $null
& $milly --versteckt --stumm --fenster 1280x720 --aufloesung 1280x720 --saat 7 --sprache $enProbe --test-bild hauptmenue --test-bild-nach 0.8 --ausgabe $altSprDir *> $null
& $milly --vergleiche (Join-Path $normDir 'hauptmenue.png') (Join-Path $altSprDir 'hauptmenue.png') *> $null
$andersCode = $LASTEXITCODE
Pruefe '17.6 Zentrale Texte (de.toml gueltig, 0 fehlend, Gegenprobe aendert Bild)' `
    ($pyCode -eq 0 -and $andersCode -ne 0) ($pyCheck.Trim() + ", VergleichCode=$andersCode")

# 7. 17.2 Bildformate 16:10, 21:9, 4:3 (in -Kurz nur eine Auswahl, sonst alle wichtigen Menues + HUD)
$formate = @(
    @{ Name = '16zu10'; Groesse = '1680x1050' },
    @{ Name = '21zu9';  Groesse = '2560x1080' },
    @{ Name = '4zu3';   Groesse = '1280x960'  }
)
$bilderListe = if ($Kurz) {
    @('hauptmenue', 'einstellungen_steuerung', 'werkbank', 'fortschritt', 'auswertung', 'hud')
} else {
    @('hauptmenue', 'spielen', 'erster_start', 'pause', 'einstellungen_steuerung', 'einstellungen_anzeige',
      'werkbank', 'loadout', 'fortschritt', 'fortschritt_waffen', 'statistik', 'auswertung', 'koop', 'hud', 'scoreboard')
}
$hudBau = 'primaer=sturmgewehr;taktisch=rauch;perks=schnelle_haende,granatenguertel,zaeh;sturmgewehr:optik=rotpunkt,unterlauf=granatwerfer,abzug=feuermodus_umbau'
$formatFehler = @()
$formatBilder = 0
$formatDir = Join-Path $wurzel 'ergebnisse\m5d_nachweise\schritt17\formate'
foreach ($fmt in $formate) {
    $zielFmt = Join-Path $formatDir $fmt.Name
    New-Item -ItemType Directory -Force $zielFmt | Out-Null
    foreach ($b in $bilderListe) {
        $lauf = Join-Path $zielFmt "lauf_$b"
        $basis = @('--versteckt', '--stumm', '--fenster', $fmt.Groesse, '--aufloesung', $fmt.Groesse, '--saat', '7', '--ausgabe', $lauf)
        $quelle = "$b.png"
        if ($b -eq 'hud') {
            $arg = $basis + @('--szene', 'wellen', '--bau', $hudBau, '--schnell', '--screenshot-takt', '150', '--ende-takt', '150')
            $quelle = 'screenshot.png'
        } elseif ($b -eq 'scoreboard') {
            $arg = $basis + @('--szene', 'wellen', '--bau', $hudBau, '--schnell', '--test-scoreboard', '--screenshot-takt', '150', '--ende-takt', '150')
            $quelle = 'screenshot.png'
        } else {
            $nach = if ($b -eq 'auswertung') { '2.6' } else { '1.0' }
            $arg = $basis + @('--test-bild', $b, '--test-bild-nach', $nach)
            if (Test-Path $bautenKopie) { $arg += @('--bauten', $bautenKopie) }
            if (Test-Path $standKopie) { $arg += @('--fortschritt', $standKopie, '--heute', (Get-Date -Format 'yyyy-MM-dd')) }
            if ($b -eq 'erster_start') { $arg += @('--einstellungen', (Join-Path $lauf 'keine.toml')) }
            elseif (Test-Path $einstKopie) { $arg += @('--einstellungen', $einstKopie) }
            # Koop-Reiter nie gegen den Live-Server abfragen lassen (AGENTS.md Regel 6): lokale, unbelegte Adresse.
            if ($b -eq 'koop') { $arg += @('--server', '127.0.0.1', '--port', '27991') }
        }
        & $milly @arg *> $null
        $c = $LASTEXITCODE
        $datei = Join-Path $lauf $quelle
        $logPfad = Join-Path $lauf 'protokoll.txt'
        $log = if (Test-Path $logPfad) { Get-Content -Raw -Encoding UTF8 $logPfad } else { '' }
        if ($c -ne 0 -or -not (Test-Path $datei) -or ($log -match 'FEHLENDE SYMBOLE') -or ($log -match 'FEHLENDE TEXTE')) {
            $formatFehler += "$($fmt.Name)/$b(Code=$c)"
        } else {
            Copy-Item $datei (Join-Path $zielFmt "$b.png") -Force
            $formatBilder++
        }
    }
}
Pruefe '17.2 Bildformate 16:10, 21:9 und 4:3 ohne Fehler/fehlende Texte oder Symbole' `
    ($formatFehler.Count -eq 0) "$formatBilder Bilder, Fehler=$($formatFehler -join ';')"

# 8. 17.7 Koop-Paket bauen (in Testordner, ohne das echte Paket anzufassen)
$paketTest = Join-Path $aus 'paket_test'
$zipTest = Join-Path $aus 'paket_test.zip'
& (Join-Path $wurzel 'werkzeuge\koop_paket_bauen.ps1') -ZielOrdner $paketTest -ZipZiel $zipTest *> $null
$paketCode = $LASTEXITCODE
$paketGut = ($paketCode -eq 0) -and (Test-Path $zipTest) -and
            (Test-Path (Join-Path $paketTest 'Milly.exe')) -and
            (Test-Path (Join-Path $paketTest 'werte\waffen.toml')) -and
            (Test-Path (Join-Path $paketTest 'assets\schriften')) -and
            (Test-Path (Join-Path $paketTest 'assets\symbole')) -and
            (Test-Path (Join-Path $paketTest 'assets\sprachen\de.toml')) -and
            (Test-Path (Join-Path $paketTest 'assets\milly.svg')) -and
            (Test-Path (Join-Path $paketTest 'paket\quelle.toml')) -and
            (Test-Path (Join-Path $paketTest 'LIESMICH.txt')) -and
            (-not (Test-Path (Join-Path $paketTest 'spielstand.toml'))) -and
            (-not (Test-Path (Join-Path $paketTest 'bauten.toml'))) -and
            (-not (Test-Path (Join-Path $paketTest 'einstellungen.toml')))
Pruefe '17.7 Koop-Paket mit Milly.exe, Schriften, Symbolen, Sprache, ohne Spielerdaten' $paketGut "Code=$paketCode"

# 9. Selbst-Updater-Werkzeuge: Schluessel erzeugen (in Temp) und Update-Ladebild
$updDir = Join-Path $aus 'updater_test'
if (Test-Path $updDir) { Remove-Item -Recurse -Force $updDir }
New-Item -ItemType Directory -Force $updDir | Out-Null
$tmpKey = Join-Path $updDir 'test.key'
$tmpKopf = Join-Path $updDir 'test_schluessel.h'
& $milly --update-schluessel-erzeugen $tmpKey --update-kopf $tmpKopf *> $null
$keyCode = $LASTEXITCODE
$keyGroesse = if (Test-Path $tmpKey) { (Get-Item $tmpKey).Length } else { 0 }
& $milly --versteckt --stumm --fenster 1280x720 --aufloesung 1280x720 --test-bild update --ausgabe (Join-Path $updDir 'bild') *> $null
$updBildCode = $LASTEXITCODE
Pruefe 'Selbst-Updater: Schluessel-Werkzeug (96 Bytes + Kopfdatei) & Update-Ladebild' `
    ($keyCode -eq 0 -and $keyGroesse -eq 96 -and (Test-Path $tmpKopf) -and $updBildCode -eq 0 -and (Test-Path (Join-Path $updDir 'bild\update.png'))) `
    "Key=$keyGroesse B, BildCode=$updBildCode"

# 10. Determinismus: feste Aufnahmen liefern dieselben Spielkern-Pruefsummen wie vor Schritt 17
$kDir = Join-Path $aus 'aufn_kopf'
$fDir = Join-Path $aus 'aufn_fass'
& $milly --versteckt --stumm --schnell --abspielen (Join-Path $wurzel 'werkzeuge\aufnahmen\kopfschuesse.txt') --ausgabe $kDir *> $null
$kLog = if (Test-Path (Join-Path $kDir 'protokoll.txt')) { Get-Content -Raw -Encoding UTF8 (Join-Path $kDir 'protokoll.txt') } else { '' }
& $milly --versteckt --stumm --schnell --abspielen (Join-Path $wurzel 'werkzeuge\aufnahmen\fass_nah.txt') --ausgabe $fDir *> $null
$fLog = if (Test-Path (Join-Path $fDir 'protokoll.txt')) { Get-Content -Raw -Encoding UTF8 (Join-Path $fDir 'protokoll.txt') } else { '' }
Pruefe 'Feste Aufnahmen (kopfschuesse & fass_nah) unveraendert' `
    (($kLog -match 'd9d863a701223223') -and ($fLog -match '61f7ab1c51030d43')) # Soll-Werte seit 27.11.2026, siehe m5d_schritt16_pruefen.ps1

# 11. Echte Spieler-Dateien unberuehrt
$nachher = $echte | ForEach-Object { (Get-FileHash (Join-Path $wurzel $_) -Algorithm SHA256).Hash }
Pruefe 'Echte Spieler-Dateien unberuehrt' (($vorher -join ' ') -eq ($nachher -join ' '))

Write-Host ''
Write-Host "ERGEBNIS: $ok von $gesamt bestanden."
if ($ok -ne $gesamt) { exit 1 }
exit 0
