# Koop: Sieht jeder Spieler Skin, Accessoires, Profilbild und Banner des anderen? (Spieler-Profil, 30.11.2026)
# Startet einen Koop-Server NUR auf diesem PC (127.0.0.1, Port 27992 - nie Ammars NAS) und zwei versteckte, lautlose
# Spiele mit --test-bild koop_runde: Beide treten bei, starten die Runde, schauen sich gegenseitig an und speichern je
# ein Bild (Spieler A mit offener Tab-Tabelle). Die echten Dateien des Spielers werden nicht angefasst (--sandkasten,
# eigene Bauten-Dateien mit der Zeile "aussehen = ...").
#
#   powershell -ExecutionPolicy Bypass -File werkzeuge\nachweise\koop_profil_pruefen.ps1
#
# Ergebnis: ergebnisse\koop_profil\a\koop_runde.png und ...\b\koop_runde.png.
# (Ohne Umlaute geschrieben, damit jede PowerShell-Version die Datei richtig liest.)
param(
    [int]$Port = 27992,
    [string]$AussehenA = 'skin=skin_wueste,kopf=kopf_cowboyhut,gesicht=gesicht_sonnenbrille,bild=bild_vex,banner=banner_tiger',
    [string]$AussehenB = 'skin=skin_bauleiter,kopf=kopf_baerenohren,ruecken=ruecken_teddy,bild=bild_kampfbaer,banner=banner_magma'
)

$ErrorActionPreference = 'Stop'
$wurzel = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Set-Location $wurzel
$bin = Join-Path $wurzel 'build\release\bin'
$aus = Join-Path $wurzel 'ergebnisse\koop_profil'
if (Test-Path $aus) { Remove-Item -Recurse -Force $aus }
New-Item -ItemType Directory -Force $aus | Out-Null

function Starte-Spiel([string]$Name, [string]$Aussehen, [string]$Ordner, [bool]$Tabelle) {
    $bauten = Join-Path $aus "bauten_$Name.toml"
    Set-Content -Encoding ascii $bauten @("aktuell = `"primaer=sturmgewehr`"", "aussehen = `"$Aussehen`"")
    $argumente = @(
        '--test-bild', 'koop_runde', '--test-bild-nach', '4', '--versteckt', '--stumm', '--sandkasten',
        '--fenster', '1280x720', '--aufloesung', '1280x720', '--server', '127.0.0.1', '--port', "$Port", '--name', $Name,
        '--bauten', $bauten, '--ausgabe', $Ordner)
    if ($Tabelle) { $argumente += '--test-scoreboard' }
    return Start-Process -FilePath (Join-Path $bin 'milly.exe') -WindowStyle Hidden -PassThru `
        -RedirectStandardOutput (Join-Path $aus "$Name.log") -ArgumentList $argumente
}

$server = Start-Process -FilePath (Join-Path $bin 'milly_server.exe') -ArgumentList '--koop', '--port', "$Port", '--alles-frei', `
    '--koop-dauer', '90' -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $aus 'koop_server.log')
try {
    Start-Sleep -Milliseconds 800
    $a = Starte-Spiel 'SpielerA' $AussehenA (Join-Path $aus 'a') $true
    Start-Sleep -Milliseconds 1500
    $b = Starte-Spiel 'SpielerB' $AussehenB (Join-Path $aus 'b') $false
    foreach ($p in @($a, $b)) { if (-not $p.WaitForExit(80000)) { $p.Kill() } }
} finally {
    if (-not $server.HasExited) { $server.Kill() }
}
foreach ($s in @('a', 'b')) {
    $prot = Join-Path $aus "$s\protokoll.txt"
    if (Test-Path $prot) {
        Write-Output "--- Spiel $s ---"
        Select-String -Path $prot -Pattern 'Koop-|FEHLEND|keins fehlt' | ForEach-Object { $_.Line }
    } else {
        Write-Output "--- Spiel ${s}: KEIN Protokoll ---"
    }
}
Get-ChildItem $aus -Recurse -Filter *.png | ForEach-Object { $_.FullName }
