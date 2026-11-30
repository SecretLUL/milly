# M5d, Schritt 14: Pruefpunkt "Der Sandkasten laesst Spielstand und Bauten unberuehrt".
#
# Ablauf ohne Eingaben, verstecktes Fenster, ohne Ton (--test-ablauf): Hauptmenue -> Sandkasten -> Werkbank,
# dort umbauen (andere Primaerwaffe, Rauchgranate, Schalldaempfer) -> zurueck ins Hauptmenue -> beenden.
# Das Spiel speichert dabei wie beim echten Spielen, aber in KOPIEN von Spielstand, Bauten und Einstellungen.
# Erwartet: Die Kopien von Spielstand und Bauten haben danach dieselbe Pruefsumme wie vorher.
# Gegenprobe: derselbe Ablauf ueber den Schiessstand (kein Sandkasten) MUSS die Bauten-Datei aendern,
# sonst wuerde der Pruefpunkt gar nichts merken.
#
#   powershell -ExecutionPolicy Bypass -File werkzeuge\nachweise\m5d_sandkasten_pruefen.ps1
#
# Rueckgabe 0 = alles bestanden. (Ohne Umlaute geschrieben, damit jede PowerShell-Version die Datei richtig liest.)
$ErrorActionPreference = 'Stop'
$wurzel = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Set-Location $wurzel
$milly = Join-Path $wurzel 'build\release\bin\milly.exe'
$aus = Join-Path $wurzel 'ergebnisse\m5d_nachweise\schritt14\sandkasten_pruefung'
if (Test-Path $aus) { Remove-Item $aus -Recurse -Force }
New-Item -ItemType Directory -Force $aus | Out-Null

function Summe([string]$datei) { if (Test-Path $datei) { (Get-FileHash $datei -Algorithm SHA256).Hash } else { 'fehlt' } }
$echte = @('spielstand.toml', 'bauten.toml', 'einstellungen.toml') | Where-Object { Test-Path (Join-Path $wurzel $_) }
$echtVorher = $echte | ForEach-Object { Summe (Join-Path $wurzel $_) }

$fehler = 0
function Melde([string]$name, [bool]$ok, [string]$zusatz) {
    Write-Host ("{0}  {1}{2}" -f $(if ($ok) { 'BESTANDEN' } else { 'FEHLER   ' }), $name, $(if ($zusatz) { "  ($zusatz)" } else { '' }))
    if (-not $ok) { $script:fehler++ }
}

function Ablauf([string]$name) {
    $ordner = Join-Path $aus $name
    New-Item -ItemType Directory -Force $ordner | Out-Null
    # Ausgangslage: Kopien der echten Dateien; gibt es keine, ein fester Spielstand aus diesem Skript.
    foreach ($d in 'spielstand.toml', 'bauten.toml', 'einstellungen.toml') {
        $quelle = Join-Path $wurzel $d
        if (Test-Path $quelle) { Copy-Item $quelle (Join-Path $ordner $d) -Force }
    }
    $bauten = Join-Path $ordner 'bauten.toml'
    if (-not (Test-Path $bauten)) { Set-Content $bauten 'aktuell = "primaer=sturmgewehr"' -Encoding ascii }
    $stand = Join-Path $ordner 'spielstand.toml'
    $einst = Join-Path $ordner 'einstellungen.toml'
    # Vorlauf: Beim ersten Start an einem neuen Tag wuerfelt das Spiel die Aufgaben des Tages neu und speichert das.
    # Das hat nichts mit dem Sandkasten zu tun; deshalb erst einmal starten, dann die Pruefsummen nehmen.
    & $milly --test-ablauf sandkasten --versteckt --stumm --fenster 1280x720 --aufloesung 1280x720 --saat 7 `
        --fortschritt $stand --bauten $bauten --einstellungen $einst --heute (Get-Date -Format 'yyyy-MM-dd') `
        --ausgabe (Join-Path $ordner 'vorlauf') 2>&1 | Out-Null
    $vorher = @{ stand = (Summe $stand); bauten = (Summe $bauten) }
    $text = & $milly --test-ablauf $name --versteckt --stumm --fenster 1280x720 --aufloesung 1280x720 --saat 7 `
        --fortschritt $stand --bauten $bauten --einstellungen $einst --heute (Get-Date -Format 'yyyy-MM-dd') --ausgabe $ordner 2>&1 | Out-String
    $code = $LASTEXITCODE
    $protokoll = if (Test-Path (Join-Path $ordner 'protokoll.txt')) { Get-Content (Join-Path $ordner 'protokoll.txt') -Raw -Encoding UTF8 } else { $text }
    return @{ code = $code; vorher = $vorher; stand = (Summe $stand); bauten = (Summe $bauten); protokoll = $protokoll; bautenText = (Get-Content $bauten -Raw) }
}

# --- Sandkasten: nichts darf sich aendern ---
$s = Ablauf 'sandkasten'
Melde 'Sandkasten: Ablauf lief durch' ($s.code -eq 0 -and $s.protokoll -match 'Ablauf: im Hauptmen') "Code $($s.code)"
Melde 'Sandkasten: wurde ein- und wieder ausgeschaltet' (($s.protokoll -match 'Sandkasten an') -and ($s.protokoll -match 'Sandkasten aus')) ''
Melde 'Sandkasten: der Umbau galt im Spiel' ($s.protokoll -match 'Ablauf: zur.ck ins Hauptmen. \(Loadout im Spiel: primaer=scharfschuetze') ''
Melde 'Sandkasten: der Weg zurueck lief ueber das Pause-Menue' ($s.protokoll -match 'Szenenwechsel: wellen') ''
$vor = [regex]::Match($s.protokoll, 'Loadout vorher: (\S+)\)').Groups[1].Value
$nach = [regex]::Match($s.protokoll, 'Loadout jetzt: (\S+)\)').Groups[1].Value
Melde 'Sandkasten: zurueck im Hauptmenue gilt wieder das echte Loadout' ($vor -ne '' -and $vor -eq $nach) ''
Melde 'Sandkasten: spielstand.toml unveraendert (Pruefsumme)' ($s.vorher.stand -eq $s.stand) "$($s.stand.Substring(0, [Math]::Min(12, $s.stand.Length)))"
Melde 'Sandkasten: bauten.toml unveraendert (Pruefsumme)' ($s.vorher.bauten -eq $s.bauten) "$($s.bauten.Substring(0, 12))"

# --- Im Sandkasten umbauen und das Spiel dort beenden (ohne zurueck ins Hauptmenue): auch dann aendert sich nichts ---
$b = Ablauf 'sandkasten_beenden'
Melde 'Sandkasten beenden: Ablauf lief durch' ($b.code -eq 0 -and $b.protokoll -match 'Ablauf: Spiel im Sandkasten beenden') "Code $($b.code)"
Melde 'Sandkasten beenden: der Umbau galt im Spiel' ($b.protokoll -match 'Spiel im Sandkasten beenden \(Loadout im Spiel: primaer=scharfschuetze') ''
Melde 'Sandkasten beenden: spielstand.toml unveraendert (Pruefsumme)' ($b.vorher.stand -eq $b.stand) ''
Melde 'Sandkasten beenden: bauten.toml unveraendert (Pruefsumme)' ($b.vorher.bauten -eq $b.bauten) ''

# --- Gegenprobe ueber den Schiessstand: Der Umbau muss gespeichert werden ---
$g = Ablauf 'schiessstand'
Melde 'Gegenprobe Schiessstand: Ablauf lief durch' ($g.code -eq 0 -and $g.protokoll -match 'Ablauf: im Hauptmen') "Code $($g.code)"
Melde 'Gegenprobe Schiessstand: bauten.toml hat sich geaendert' ($g.vorher.bauten -ne $g.bauten) ''
Melde 'Gegenprobe Schiessstand: der Umbau steht als "aktuell" in der Datei' ($g.bautenText -match 'aktuell = "primaer=scharfschuetze') ''

# --- Die echten Dateien des Spielers ---
$echtNachher = $echte | ForEach-Object { Summe (Join-Path $wurzel $_) }
Melde 'Die echten Dateien des Spielers sind unberuehrt' (($echtVorher -join ' ') -eq ($echtNachher -join ' ')) ''

Write-Host ''
if ($fehler -eq 0) { Write-Host 'Alle Pruefpunkte bestanden.'; exit 0 }
Write-Host "$fehler Pruefpunkt(e) fehlgeschlagen. Protokolle: $aus"
exit 1
