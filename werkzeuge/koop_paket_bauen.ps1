# Packt ein eigenstaendiges, sofort spielbares Paket (ergebnisse\Milly_Koop.zip)
# zum Weitergeben — ohne lokalen Spielstand, Bauten oder Einstellungen.
# Startet ueber Milly.exe direkt ins Hauptmenue (mit Erster-Start-Schritt beim ersten Oeffnen).
# Mit -Schluessel wird das Paket zusaetzlich fuer den Selbst-Updater unterschrieben (paket\manifest.txt + .sig).
param(
    [string]$StandardServer = '',
    [int]$StandardPort = 27015,
    [string]$Schluessel = '',
    [UInt64]$Stand = 0,
    [string]$Version = '',
    [string]$ZielOrdner = '',
    [string]$ZipZiel = ''
)

$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
$wurzel = Split-Path -Parent $PSScriptRoot
Set-Location $wurzel

$startExe = Join-Path $wurzel 'build\release\start\Milly.exe'
if (-not (Test-Path $startExe)) {
    $startExe = Join-Path $wurzel 'Milly.exe'
}
if (-not (Test-Path $startExe)) {
    throw 'Milly.exe fehlt. Bitte zuerst werkzeuge\bauen.bat ausfuehren.'
}
$werkzeugExe = Join-Path $wurzel 'build\release\bin\milly.exe'

$paketOrdner = if ($ZielOrdner -ne '') { $ZielOrdner } else { Join-Path $wurzel 'ergebnisse\Milly_Koop' }
$zipPfad = if ($ZipZiel -ne '') { $ZipZiel } else { Join-Path $wurzel 'ergebnisse\Milly_Koop.zip' }
if (Test-Path $paketOrdner) { Remove-Item -Recurse -Force $paketOrdner }
if (Test-Path $zipPfad) { Remove-Item -Force $zipPfad }

New-Item -ItemType Directory -Force $paketOrdner | Out-Null
Copy-Item $startExe (Join-Path $paketOrdner 'Milly.exe')

# MSVC-Laufzeit-DLLs mitliefern, damit das Spiel auf jedem Windows-10/11-PC sofort startet.
foreach ($dll in @('msvcp140.dll', 'vcruntime140.dll', 'vcruntime140_1.dll')) {
    $quelle = Join-Path $env:SystemRoot "System32\$dll"
    if (Test-Path $quelle) { Copy-Item $quelle (Join-Path $paketOrdner $dll) }
}

Copy-Item -Recurse (Join-Path $wurzel 'werte') (Join-Path $paketOrdner 'werte')
Copy-Item -Recurse (Join-Path $wurzel 'assets') (Join-Path $paketOrdner 'assets')

# Quelle fuer den Selbst-Updater (paket\quelle.toml, nur wenn ein Server angegeben wurde).
# Keine einstellungen.toml mitliefern, damit beim ersten Start automatisch der Einstell-Schritt erscheint.
if ($StandardServer -ne '') {
    $paketMeta = Join-Path $paketOrdner 'paket'
    New-Item -ItemType Directory -Force $paketMeta | Out-Null
    @"
# Server fuer automatische Updates (wird beim Start von Milly.exe abgefragt).
server = "$StandardServer"
port = $StandardPort
"@ | Set-Content -Encoding UTF8 (Join-Path $paketMeta 'quelle.toml')
}

$koopHinweis = if ($StandardServer -ne '') {
    "   Fuer Koop ist der Server $StandardServer (Port $StandardPort) vorkonfiguriert."
} else {
    "   Fuer Koop einfach eine Server-Adresse im Koop-Menue eingeben (z. B. 127.0.0.1:27015 oder eigenen Server laut SELF_HOSTING.md)."
}

@"
Milly
=====

So startest du:
1. Diesen gesamten Ordner entpacken bzw. per Milly_Setup.exe installieren (nicht direkt aus einer ZIP starten!).
2. "Milly.exe" doppelklicken.
   (Falls Windows SmartScreen warnt: "Weitere Informationen" -> "Trotzdem ausfuehren".)
3. Beim ersten Start stellst du kurz Maus-Empfindlichkeit, Sichtfeld und deinen Namen ein.
4. Im Hauptmenue unter "SPIELEN" findest du Solo (Wellen), Koop beitreten, Schiessstand und Sandkasten.
$koopHinweis

Automatische Updates:
Wenn ein Update-Server in paket\quelle.toml hinterlegt ist, fragt Milly.exe beim Start kurz nach einer neuen Version.
Dein Spielstand, deine Bauten und deine Einstellungen bleiben dabei immer erhalten. (Esc ueberspringt ein Update.)

Steuerung im Spiel (in den Einstellungen frei umbelegbar):
- WASD: Laufen | Umschalt: Sprinten / Atem anhalten | Leertaste: Springen & Klettern | Strg: Ducken / Rutschen
- Linksklick: Feuern | Rechtsklick: Zielen | R: Nachladen | V: Feuermodus | X: Unterlauf-Waffe | 1/2/Mausrad: Waffe wechseln
- E: Panzerplatte einsetzen ODER gedrueckt halten (3 s), um einen liegenden Mitspieler aufzuheben
- F: Messer | G: Splittergranate | Q: Blend- oder Rauchgranate | I: Waffe ansehen | Tab: Scoreboard
- B: Werkbank (in der Lobby und vor Welle 1) | F1: Einstellungen | F12: Screenshot | Esc: Pause-Menue

Tipp bei schwacher Grafikkarte:
In den Einstellungen unter "Bild" die Grafikstufe auf "Mittel" oder "Niedrig" stellen.
"@ | Set-Content -Encoding UTF8 (Join-Path $paketOrdner 'LIESMICH.txt')

if ($Schluessel -ne '') {
    if (-not (Test-Path $werkzeugExe)) {
        throw 'build\release\bin\milly.exe fehlt (wird zum Unterschreiben gebraucht). Bitte zuerst werkzeuge\bauen.bat ausfuehren.'
    }
    if ($Stand -eq 0) { $Stand = [UInt64](Get-Date -Format 'yyyyMMddHHmm') }
    if ($Version -eq '') { $Version = Get-Date -Format 'dd.MM.yyyy HH:mm' }
    & $werkzeugExe --update-paket $paketOrdner --update-schluessel $Schluessel --update-stand $Stand --update-version $Version
    if ($LASTEXITCODE -ne 0) { throw "Paket unterschreiben fehlgeschlagen (Code $LASTEXITCODE)." }
}

$zipDir = Split-Path -Parent $zipPfad
if ($zipDir -ne '' -and -not (Test-Path $zipDir)) { New-Item -ItemType Directory -Force $zipDir | Out-Null }
Compress-Archive -Path (Join-Path $paketOrdner '*') -DestinationPath $zipPfad -CompressionLevel Optimal
$groesseMB = [math]::Round((Get-Item $zipPfad).Length / 1MB, 2)
Write-Host "FERTIG: $zipPfad ($groesseMB MB)"
