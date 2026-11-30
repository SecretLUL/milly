# M5d, Schritt 16: Bilder von Anzeige, Werkbank, Loadout, Auswertung, Fortschritt/Statistik und der Symbol-Uebersicht
# in drei Aufloesungen (verstecktes Fenster, ohne Ton). Mit -Programm laesst sich ein gesicherter frueherer Stand
# aufnehmen (Vorher-nachher-Vergleich). Die echten Dateien des Spielers werden nur gelesen (Pruefsummen am Ende).
#
#   powershell -ExecutionPolicy Bypass -File werkzeuge\nachweise\m5d_schritt16_bilder.ps1 -Ziel nachher
#   ... -Programm ergebnisse\m5d_nachweise\schritt16\vorher_programm\milly.exe -Ziel vorher -Bilder werkbank,loadout,fortschritt,auswertung,hud
#
# Ergebnis: ergebnisse\m5d_nachweise\schritt16\<Ziel>\<Aufloesung>\<Bild>.png
# (Ohne Umlaute geschrieben, damit jede PowerShell-Version die Datei richtig liest.)
param(
    [string]$Programm = '',
    [string]$Ziel = 'nachher',
    # Ordner mit den Werte-Dateien (leer = die des Projekts). Ein aelteres Programm braucht die Werte von damals:
    # Es kennt neuere Eintraege nicht (z. B. "platz" in perks.toml) und startet sonst nicht.
    [string]$Werte = '',
    # fortschritt, fortschritt_waffen, statistik: die drei Reiter des Fortschritt-Menues (eigenes Menue seit dem 24.11.2026);
    # pause_fortschritt: dasselbe Menue, aus der Pause geoeffnet.
    [string[]]$Bilder = @('symbole', 'werkbank', 'loadout', 'fortschritt', 'fortschritt_waffen', 'statistik', 'pause_fortschritt',
                          'auswertung', 'hud', 'hud_kills', 'scoreboard'),
    [string[]]$Aufloesungen = @('1280x720', '1920x1080', '2560x1440')
)

$ErrorActionPreference = 'Stop'
# Mit "-File" kommt eine Liste wie a,b,c als ein einziger Text an: hier wieder zerlegen.
$Bilder = @($Bilder | ForEach-Object { $_ -split ',' } | Where-Object { $_ -ne '' })
$Aufloesungen = @($Aufloesungen | ForEach-Object { $_ -split ',' } | Where-Object { $_ -ne '' })
$wurzel = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Set-Location $wurzel
$milly = if ($Programm -ne '') { (Resolve-Path $Programm).Path } else { Join-Path $wurzel 'build\release\bin\milly.exe' }
$aus = Join-Path $wurzel "ergebnisse\m5d_nachweise\schritt16\$Ziel"
New-Item -ItemType Directory -Force $aus | Out-Null

$echte = @('spielstand.toml', 'bauten.toml', 'einstellungen.toml') | Where-Object { Test-Path (Join-Path $wurzel $_) }
$vorher = $echte | ForEach-Object { (Get-FileHash (Join-Path $wurzel $_) -Algorithm SHA256).Hash }

# Kopien: Das Spiel darf in ihnen schreiben, in den echten nie.
$kopien = Join-Path $aus 'kopien'
New-Item -ItemType Directory -Force $kopien | Out-Null
foreach ($d in $echte) { Copy-Item (Join-Path $wurzel $d) (Join-Path $kopien $d) -Force }
$bauten = Join-Path $kopien 'bauten.toml'
$stand = Join-Path $kopien 'spielstand.toml'
$aufnahme = Join-Path $wurzel 'werkzeuge\aufnahmen\kopfschuesse.txt'
# Das Loadout des Spielers (wie beim echten Start): steht als "aktuell" in bauten.toml.
$spielerBau = '-'
if (Test-Path $bauten) {
    $zeile = Get-Content $bauten | Where-Object { $_ -match '^aktuell\s*=\s*"(.*)"' } | Select-Object -First 1
    if ($zeile -match '^aktuell\s*=\s*"(.*)"') { $spielerBau = $Matches[1] }
}
# Ein Loadout, das moeglichst viele Anzeigen zeigt (Feuermodi, Unterlauf-Waffe, Rauchgranate, Perks).
$hudBau = 'primaer=sturmgewehr;taktisch=rauch;perks=schnelle_haende,granatenguertel,zaeh;sturmgewehr:optik=rotpunkt,unterlauf=granatwerfer,abzug=feuermodus_umbau'

$fehler = 0
foreach ($g in $Aufloesungen) {
    $ordner = Join-Path $aus $g
    New-Item -ItemType Directory -Force $ordner | Out-Null
    foreach ($b in $Bilder) {
        $lauf = Join-Path $ordner "lauf_$b"
        $basis = @('--versteckt', '--stumm', '--fenster', $g, '--aufloesung', $g, '--saat', '7', '--ausgabe', $lauf)
        if ($Werte -ne '') { $basis += @('--werte', (Resolve-Path $Werte).Path) }
        $quelle = "$b.png"
        if ($b -eq 'hud') {
            $argumente = $basis + @('--szene', 'wellen', '--bau', $hudBau, '--schnell', '--screenshot-takt', '150', '--ende-takt', '150')
            $quelle = 'screenshot.png'
        } elseif ($b -eq 'hud_kills') {
            $argumente = $basis + @('--abspielen', $aufnahme, '--test-ort', '0,0,4', '--test-blick', '0,0', '--test-gegner', '--schnell',
                                    '--screenshot-takt', '184', '--ende-takt', '184')
            $quelle = 'screenshot.png'
        } elseif ($b -eq 'scoreboard') {
            $argumente = $basis + @('--szene', 'wellen', '--bau', $hudBau, '--schnell', '--test-scoreboard', '--screenshot-takt', '150', '--ende-takt', '150')
            $quelle = 'screenshot.png'
        } else {
            # Die Auswertung braucht laenger: Ihre XP-Balken fuellen sich erst (etwa zwei Sekunden).
            $nach = if ($b -eq 'auswertung') { '3.0' } else { '1.2' }
            $argumente = $basis + @('--test-bild', $b, '--bauten', $bauten, '--bau', $spielerBau, '--test-bild-nach', $nach)
            if (Test-Path $stand) { $argumente += @('--fortschritt', $stand, '--heute', (Get-Date -Format 'yyyy-MM-dd')) }
        }
        $text = & $milly @argumente 2>&1 | Out-String
        $code = $LASTEXITCODE
        $datei = Join-Path $lauf $quelle
        if ($code -ne 0 -or -not (Test-Path $datei)) {
            Write-Host "FEHLER (Code $code): $g $b"
            Write-Host (($text -split "`n" | Select-Object -Last 6) -join "`n")
            $fehler++
            continue
        }
        Copy-Item $datei (Join-Path $ordner "$b.png") -Force
        Write-Host "$g  $b  ok"
    }
}

$nachher = $echte | ForEach-Object { (Get-FileHash (Join-Path $wurzel $_) -Algorithm SHA256).Hash }
if (($vorher -join ' ') -ne ($nachher -join ' ')) { Write-Host 'FEHLER: Eine echte Datei des Spielers hat sich geaendert!'; exit 1 }
if ($fehler -gt 0) { Write-Host "$fehler Bilder fehlen."; exit 1 }
Write-Host "Fertig: $aus"
