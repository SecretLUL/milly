# Koop: Sieht jeder Spieler die echte Waffe des anderen (Waffe in der Hand, Teile, Skin)? (25.11.2026)
# Startet einen Koop-Server NUR auf diesem PC (127.0.0.1, Port 27991 - nie Ammars NAS) und zwei versteckte, lautlose
# Spiele mit --test-bild koop_runde: Beide treten bei, starten die Runde, schauen sich gegenseitig an und speichern je
# ein Bild. Die echten Dateien des Spielers werden nicht angefasst (--sandkasten, eigene Bauten-Dateien).
#
#   powershell -ExecutionPolicy Bypass -File werkzeuge\nachweise\koop_waffen_pruefen.ps1
#
# Ergebnis: ergebnisse\koop_waffen\a\screenshot... und ...\b\... mit protokoll.txt (Zeilen "Koop-Mitspieler ...").
# (Ohne Umlaute geschrieben, damit jede PowerShell-Version die Datei richtig liest.)
param(
    [int]$Port = 27991,
    [string]$BauA = 'primaer=dmr;dmr:kosmetik=tarn_gold,optik=zf_4x',
    [string]$BauB = 'primaer=sturmgewehr_leise;sturmgewehr_leise:kosmetik=tarn_magma,optik=rotpunkt',
    # Optional fester Blick fuer Spieler B als "GIER,NEIGUNG" in Grad (z. B. '90,-4'): Dann schaut B zur Seite statt
    # zu A, und A sieht den Laser von B quer durchs Bild.
    [string]$BlickB = ''
)

$ErrorActionPreference = 'Stop'
$wurzel = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Set-Location $wurzel
$bin = Join-Path $wurzel 'build\release\bin'
$aus = Join-Path $wurzel 'ergebnisse\koop_waffen'
if (Test-Path $aus) { Remove-Item -Recurse -Force $aus }
New-Item -ItemType Directory -Force $aus | Out-Null

function Starte-Spiel([string]$Name, [string]$Bau, [string]$Ordner, [string]$Blick = '') {
    $argumente = @(
        '--test-bild', 'koop_runde', '--test-bild-nach', '4', '--versteckt', '--stumm', '--sandkasten',
        '--fenster', '1280x720', '--aufloesung', '1280x720', '--server', '127.0.0.1', '--port', "$Port", '--name', $Name,
        '--bau', "`"$Bau`"", '--bauten', (Join-Path $aus "bauten_$Name.toml"), '--ausgabe', $Ordner)
    if ($Blick -ne '') { $argumente += @('--test-blick', $Blick) }
    return Start-Process -FilePath (Join-Path $bin 'milly.exe') -WindowStyle Hidden -PassThru `
        -RedirectStandardOutput (Join-Path $aus "$Name.log") -ArgumentList $argumente
}

$server = Start-Process -FilePath (Join-Path $bin 'milly_server.exe') -ArgumentList '--koop', '--port', "$Port", '--alles-frei', `
    '--koop-dauer', '90' -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $aus 'koop_server.log')
try {
    Start-Sleep -Milliseconds 800
    $a = Starte-Spiel 'SpielerA' $BauA (Join-Path $aus 'a')
    Start-Sleep -Milliseconds 1500
    $b = Starte-Spiel 'SpielerB' $BauB (Join-Path $aus 'b') $BlickB
    foreach ($p in @($a, $b)) { if (-not $p.WaitForExit(80000)) { $p.Kill() } }
} finally {
    if (-not $server.HasExited) { $server.Kill() }
}
foreach ($s in @('a', 'b')) {
    $prot = Join-Path $aus "$s\protokoll.txt"
    if (Test-Path $prot) {
        Write-Output "--- Spiel $s ---"
        Select-String -Path $prot -Pattern 'Koop-' | ForEach-Object { $_.Line }
    } else {
        Write-Output "--- Spiel ${s}: KEIN Protokoll ---"
    }
}
