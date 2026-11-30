# Prueft die Werkbank mit ECHTEN Eingaben: Das Skript startet das Spiel im Vollbild
# und schickt Tastendruecke und Mausklicks so, wie sie von Tastatur und Maus kaemen.
#
# Ablauf: Schiessstand starten -> B (Werkbank) -> Slot in der Liste anklicken -> Teil
# anklicken -> Slot-Punkt direkt an der Waffe anklicken -> Teil anklicken -> Reiter
# Loadout: Rauchgranate, Pistole umbauen (Schalldaempfer) -> Loadout auf Platz 1
# speichern -> B (weiterspielen) -> schiessen, X, Granate, X -> Taste 2 (Pistole),
# schiessen -> Mausrad (zurueck zur M4A1) -> Esc.
# Danach wird geprueft: Der neue Bau gilt, er steht in der Aufnahme und in der
# Bauten-Datei, und die Aufnahme laeuft beim Abspielen exakt gleich ab.
# Zweiter Start: Der zuletzt benutzte Bau ist wieder an der Waffe; aus der Werkbank
# wird per Knopf auf die Testmap gewechselt.
# Dritter Start (M4b) mit einem Test-Spielstand (Spielerlevel 4, M4A1 Waffenlevel 4): Ein
# gesperrtes Teil und die gesperrte Rauchgranate lassen sich nicht anklicken, ein Perk wird
# per Klick gewaehlt. Der echte Spielstand bleibt unberuehrt. (Den Reiter Fortschritt gibt es in der Werkbank
# seit dem 24.11.2026 nicht mehr: Fortschritt ist ein eigenes Menue.)
#
# ACHTUNG: Waehrend des Laufs (ca. 30 Sekunden) Maus und Tastatur nicht anfassen.
# Aufruf (vom Projektordner aus):
#   powershell -ExecutionPolicy Bypass -File werkzeuge\werkbank_eingaben_pruefen.ps1
# (Ohne Umlaute geschrieben, damit jede PowerShell-Version die Datei richtig liest.)

$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
$wurzel = Split-Path -Parent $PSScriptRoot
Set-Location $wurzel
$milly = Join-Path $wurzel 'build\release\bin\milly.exe'
$aus = Join-Path $wurzel 'ergebnisse\werkbank_eingaben'
if (-not (Test-Path $milly)) { Write-Host 'FEHLER: Das Spiel ist nicht gebaut.'; exit 2 }
if (Test-Path $aus) { Remove-Item -Recurse -Force $aus }
New-Item -ItemType Directory -Force $aus | Out-Null

Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class Eingabe {
    public static void Mausrad(int schritte) { mouse_event(0x0800, 0, 0, (uint)(120 * schritte), UIntPtr.Zero); }
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, uint dx, uint dy, uint data, UIntPtr extra);
    [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
    [DllImport("user32.dll")] public static extern int GetSystemMetrics(int index);
    public static void Taste(byte vk, int ms) { keybd_event(vk, 0, 0, UIntPtr.Zero); System.Threading.Thread.Sleep(ms); keybd_event(vk, 0, 2, UIntPtr.Zero); }
    public static void Klick(int ms) { mouse_event(2, 0, 0, 0, UIntPtr.Zero); System.Threading.Thread.Sleep(ms); mouse_event(4, 0, 0, 0, UIntPtr.Zero); }
    public static void KlickAuf(int x, int y) { SetCursorPos(x, y); System.Threading.Thread.Sleep(150); Klick(60); System.Threading.Thread.Sleep(250); }
}
'@

# Holt das Spielfenster nach vorn und prueft, dass es wirklich vorn ist. Windows erlaubt
# das Umschalten manchmal erst nach einem Tastendruck (Alt); ohne Erfolg bricht der Test
# ab, damit keine Taste in einem anderen Fenster landet (z. B. im Browser oder Chat).
function HoleNachVorn($prozess) {
    for ($versuch = 0; $versuch -lt 20; $versuch++) {
        $prozess.Refresh()
        $fenster = $prozess.MainWindowHandle
        if ($fenster -ne [IntPtr]::Zero) {
            if ([Eingabe]::GetForegroundWindow() -eq $fenster) { return $true }
            if ($versuch -gt 0) { [Eingabe]::Taste(0x12, 30) }   # Alt: erlaubt das Umschalten
            [Eingabe]::SetForegroundWindow($fenster) | Out-Null
        }
        Start-Sleep -Milliseconds 300
    }
    return ([Eingabe]::GetForegroundWindow() -eq $prozess.MainWindowHandle)
}

$breite = [Eingabe]::GetSystemMetrics(0)
$hoehe = [Eingabe]::GetSystemMetrics(1)

# --- 1. Spiel im Vollbild starten (Schiessstand, nackte Waffe, eigene Bauten-Datei) ---
# Mit --test-werkbank-orte schreibt das Spiel laufend auf, wo die anklickbaren Stellen
# der Werkbank gerade liegen. So klickt das Skript genau dorthin, wohin ein Mensch klicken wuerde.
$bauten = Join-Path $aus 'bauten.toml'
$orteDatei = Join-Path $aus 'werkbank_orte.txt'
$argumente = @('--szene', 'schiessstand', '--esc-beendet', '--vollbild', '--stumm', '--aufnehmen', '--bau', '-', '--bauten', "`"$bauten`"",
               '--einstellungen', "`"$(Join-Path $aus 'einstellungen.toml')`"", '--ausgabe', "`"$aus`"", '--dauer', '40',
               '--test-werkbank-orte')
$spiel = Start-Process -FilePath $milly -ArgumentList $argumente -PassThru -WorkingDirectory $wurzel
Start-Sleep -Milliseconds 3500
if (-not (HoleNachVorn $spiel)) {
    Write-Host 'FEHLER: Das Spielfenster liess sich nicht nach vorn holen. Es wurden keine Tasten geschickt.'
    if (-not $spiel.HasExited) { $spiel.Kill() }
    exit 2
}
Start-Sleep -Milliseconds 800

$geklickt = New-Object System.Collections.Generic.List[string]
function KlickeOrt([string]$name) {
    Start-Sleep -Milliseconds 350   # dem Spiel Zeit geben, die Orte neu aufzuschreiben
    if (-not (Test-Path $orteDatei)) { return }
    foreach ($zeile in (Get-Content $orteDatei)) {
        if ($zeile -match "^$([regex]::Escape($name)) (\d+) (\d+)$") {
            [Eingabe]::KlickAuf([int]$Matches[1], [int]$Matches[2])
            $script:geklickt.Add($name)
            return
        }
    }
}

# --- 2. Werkbank oeffnen und umbauen -------------------------------------------
[Eingabe]::Taste(0x42, 60)           # B
Start-Sleep -Milliseconds 700

KlickeOrt 'slot_muendung'            # Zeile "Muendung" in der linken Liste
KlickeOrt 'teil_schalldaempfer'      # Teil in der rechten Liste
KlickeOrt 'slot_unterlauf'
KlickeOrt 'teil_granatwerfer'
KlickeOrt 'punkt_optik'              # der Slot-Punkt direkt an der Waffe
KlickeOrt 'teil_rotpunkt'
KlickeOrt 'reiter_loadout'           # M4: Reiter "Loadout"
KlickeOrt 'rauch'                    # taktische Granate: Rauch
KlickeOrt 'pistole_umbauen'          # zurueck in den Reiter "Waffe", jetzt mit der Pistole
KlickeOrt 'slot_muendung'
KlickeOrt 'teil_schalldaempfer'
KlickeOrt 'reiter_loadout'           # die gespeicherten Loadouts stehen seit M5d nur noch im Reiter "Loadout"
KlickeOrt 'speichern_1'              # Loadout auf Platz 1 speichern

[Eingabe]::Taste(0x42, 60)           # B: weiterspielen
Start-Sleep -Milliseconds 900

# --- 3. Im Spiel: Schuesse (mit Schalldaempfer), dann X und eine Granate ----------
[Eingabe]::Klick(200)
Start-Sleep -Milliseconds 500
[Eingabe]::Taste(0x58, 60)           # X: Unterlauf-Waffe
Start-Sleep -Milliseconds 700
[Eingabe]::Klick(60)                 # Granate
Start-Sleep -Milliseconds 2500
[Eingabe]::Taste(0x58, 60)           # X: zurueck zum Gewehr
Start-Sleep -Milliseconds 500
[Eingabe]::Taste(0x32, 60)           # Taste 2: Pistole (M4)
Start-Sleep -Milliseconds 700
[Eingabe]::Klick(60)                 # ein Schuss aus der Pistole
Start-Sleep -Milliseconds 400
[Eingabe]::Mausrad(1)                # Mausrad: zurueck zur M4A1
Start-Sleep -Milliseconds 900
[Eingabe]::Taste(0x1B, 60)           # Esc
$null = $spiel.WaitForExit(15000)
if (-not $spiel.HasExited) { $spiel.Kill() }

# --- 3b. Zweiter Start: Der zuletzt benutzte Bau wird geladen; aus der Werkbank auf die Testmap wechseln ---
$aus2 = Join-Path $aus 'zweiter_start'
$orteDatei = Join-Path $aus2 'werkbank_orte.txt'
$argumente2 = @('--szene', 'schiessstand', '--esc-beendet', '--vollbild', '--stumm', '--aufnehmen', '--bauten', "`"$bauten`"",
                '--einstellungen', "`"$(Join-Path $aus 'einstellungen.toml')`"", '--ausgabe', "`"$aus2`"", '--dauer', '40',
                '--test-werkbank-orte')
$spiel2 = Start-Process -FilePath $milly -ArgumentList $argumente2 -PassThru -WorkingDirectory $wurzel
Start-Sleep -Milliseconds 3500
if (-not (HoleNachVorn $spiel2)) {
    Write-Host 'FEHLER: Das Spielfenster liess sich beim zweiten Start nicht nach vorn holen. Es wurden keine Tasten geschickt.'
    if (-not $spiel2.HasExited) { $spiel2.Kill() }
    exit 2
}
Start-Sleep -Milliseconds 800
[Eingabe]::Taste(0x42, 60)           # B
Start-Sleep -Milliseconds 700
$vorher = $geklickt.Count
KlickeOrt 'zur_testmap'              # Knopf "Zur Testmap mit Soldaten"
$wechselGeklickt = $geklickt.Count -eq $vorher + 1
Start-Sleep -Milliseconds 1200
[Eingabe]::Klick(250)                # ein paar Schuesse auf der Testmap
Start-Sleep -Milliseconds 800
[Eingabe]::Taste(0x1B, 60)           # Esc
$null = $spiel2.WaitForExit(15000)
if (-not $spiel2.HasExited) { $spiel2.Kill() }

# --- 3c. Dritter Start (M4b): Spielstand auf Spielerlevel 4, Schloesser und Perks ------------
$aus3 = Join-Path $aus 'dritter_start'
New-Item -ItemType Directory -Force $aus3 | Out-Null
$spielstand3 = Join-Path $aus3 'spielstand.toml'
@'
version = 1
spieler_xp = 25000
saat = 4242

[waffen.sturmgewehr]
xp = 14000
kills = 130
tarnmuster = []
'@ | Set-Content -Encoding UTF8 $spielstand3
$stempel3 = (Get-FileHash $spielstand3).Hash
$orteDatei = Join-Path $aus3 'werkbank_orte.txt'
$argumente3 = @('--szene', 'schiessstand', '--esc-beendet', '--vollbild', '--stumm', '--aufnehmen', '--bau', '-', '--bauten', "`"$(Join-Path $aus3 'bauten.toml')`"",
                '--fortschritt', "`"$spielstand3`"", '--heute', '2026-11-21',
                '--einstellungen', "`"$(Join-Path $aus 'einstellungen.toml')`"", '--ausgabe', "`"$aus3`"", '--dauer', '40',
                '--test-werkbank-orte')
$spiel3 = Start-Process -FilePath $milly -ArgumentList $argumente3 -PassThru -WorkingDirectory $wurzel
Start-Sleep -Milliseconds 3500
if (-not (HoleNachVorn $spiel3)) {
    Write-Host 'FEHLER: Das Spielfenster liess sich beim dritten Start nicht nach vorn holen. Es wurden keine Tasten geschickt.'
    if (-not $spiel3.HasExited) { $spiel3.Kill() }
    exit 2
}
Start-Sleep -Milliseconds 800
[Eingabe]::Taste(0x42, 60)           # B
Start-Sleep -Milliseconds 700
$vorher3 = $geklickt.Count
KlickeOrt 'slot_optik'
KlickeOrt 'teil_zf_8x'               # gesperrt (ab Waffenlevel 16): darf nichts tun
KlickeOrt 'teil_holo'                # frei (Waffenlevel 4)
KlickeOrt 'reiter_loadout'
KlickeOrt 'rauch'                    # gesperrt (ab Spielerlevel 6): darf nichts tun
KlickeOrt 'perk_1'                   # Auswahlfeld fuer Perk-Platz 1 aufklappen
KlickeOrt 'perkwahl_sprintreflex'
$klicks3 = $geklickt.Count - $vorher3
Start-Sleep -Milliseconds 600
[Eingabe]::Taste(0x42, 60)           # B: weiterspielen
Start-Sleep -Milliseconds 900
[Eingabe]::Taste(0x1B, 60)           # Esc
$null = $spiel3.WaitForExit(15000)
if (-not $spiel3.HasExited) { $spiel3.Kill() }

# --- 4. Auswerten ----------------------------------------------------------------
$bestanden = 0; $gesamt = 0
$zeilen = New-Object System.Collections.Generic.List[string]
function Melde([string]$name, [bool]$ok, [string]$detail) {
    $script:gesamt++
    if ($ok) { $script:bestanden++ }
    $text = "$(if ($ok) { '[ OK ]' } else { '[FEHL]' }) $name"
    if ($detail) { $text += "  ->  $detail" }
    Write-Host $text
    $script:zeilen.Add($text)
}

$protokoll = if (Test-Path (Join-Path $aus 'protokoll.txt')) { Get-Content (Join-Path $aus 'protokoll.txt') -Raw -Encoding UTF8 } else { '' }
$aufnahme = Join-Path $aus 'aufnahme.txt'
$kopf = if (Test-Path $aufnahme) { (Get-Content $aufnahme -TotalCount 12) -join "`n" } else { '' }
$erwartet = 'primaer=sturmgewehr;taktisch=rauch;sturmgewehr:optik=rotpunkt,muendung=schalldaempfer,unterlauf=granatwerfer;pistole:muendung=schalldaempfer'

Melde 'Taste B oeffnet die Werkbank' ($protokoll -match 'Werkbank ge\S+ffnet') ''
Melde 'Alle zwoelf Stellen der Werkbank wurden gefunden und angeklickt' ($vorher -eq 12) (($geklickt | Select-Object -First 12) -join ', ')
$neuerBau = ''
if ($protokoll -match 'Neues Loadout ab Takt (\d+): (\S+)') { $neuerBau = $Matches[2] }
Melde 'Klicks in Liste, an der Waffe und im Reiter Loadout ergeben das Loadout' ($neuerBau -eq $erwartet) "Loadout nach der Werkbank: $neuerBau"
Melde 'Der Umbau steht in der Aufnahme' ($kopf -match "bau_wechsel \d+ $([regex]::Escape($erwartet))") ''
$datei = if (Test-Path $bauten) { Get-Content $bauten -Raw } else { '' }
Melde 'Das Loadout ist als "zuletzt benutzt" und auf Platz 1 gespeichert' (($datei -match "aktuell = `"$([regex]::Escape($erwartet))`"") -and ($datei -match "platz_1 = `"$([regex]::Escape($erwartet))`"")) ''

$schuesse = 0
if ($protokoll -match 'Runde: \d+ XP, \d+ Kills, \d+ Kopfsch\S+, (\d+) Sch') { $schuesse = [int]$Matches[1] }
Melde 'Nach der Werkbank: Schuesse aus dem Gewehr und eine Granate (Taste X)' ($schuesse -ge 3) "$schuesse Schuesse"
# M4: Taste 2 und Mausrad stehen als gedrueckte Tasten in der Aufnahme (Bit 18 = Taste 2, Bit 19 = Mausrad).
$taste2 = $false; $rad = $false
if (Test-Path $aufnahme) {
    foreach ($z in (Get-Content $aufnahme)) {
        if ($z -match '^(\d+) ') { $t = [uint32]$Matches[1]; if ($t -band 262144) { $taste2 = $true }; if ($t -band 524288) { $rad = $true } }
    }
}
Melde 'Taste 2 und Mausrad kommen im Spiel an (Waffenwechsel, M4)' ($taste2 -and $rad) "Taste 2: $taste2, Mausrad: $rad"

$summeLive = ''
if ($protokoll -match 'summe des Spielkerns: ([0-9a-f]{16})') { $summeLive = $Matches[1] }
$wieder = & $milly --abspielen $aufnahme --versteckt --schnell --stumm --aufloesung 1280x720 --ausgabe (Join-Path $aus 'abspielen') 2>&1 | Out-String
$summeWieder = ''
if ($wieder -match 'summe des Spielkerns: ([0-9a-f]{16})') { $summeWieder = $Matches[1] }
Melde 'Die Aufnahme laeuft beim Abspielen exakt gleich ab (gleiche Pruefsumme, mit Umbau)' ($summeLive -ne '' -and $summeLive -eq $summeWieder) "$summeLive / $summeWieder"

# Zweiter Start
$protokoll2 = if (Test-Path (Join-Path $aus2 'protokoll.txt')) { Get-Content (Join-Path $aus2 'protokoll.txt') -Raw -Encoding UTF8 } else { '' }
Melde 'Beim naechsten Start ist das zuletzt benutzte Loadout wieder da' ($protokoll2 -match "Loadout: $([regex]::Escape($erwartet))") ''
Melde 'Aus der Werkbank geht es per Knopf auf die Testmap, mit demselben Loadout' ($wechselGeklickt -and ($protokoll2 -match "Szenenwechsel: spiel \(Loadout: $([regex]::Escape($erwartet))\)")) ''
$aufnahme2 = Join-Path $aus2 'aufnahme.txt'
$kopf2 = if (Test-Path $aufnahme2) { (Get-Content $aufnahme2 -TotalCount 8) -join "`n" } else { '' }
$summeLive2 = ''
if ($protokoll2 -match 'summe des Spielkerns: ([0-9a-f]{16})') { $summeLive2 = $Matches[1] }
$wieder2 = & $milly --abspielen $aufnahme2 --versteckt --schnell --stumm --aufloesung 1280x720 --ausgabe (Join-Path $aus2 'abspielen') 2>&1 | Out-String
$summeWieder2 = ''
if ($wieder2 -match 'summe des Spielkerns: ([0-9a-f]{16})') { $summeWieder2 = $Matches[1] }
Melde 'Nach dem Wechsel: Die Aufnahme gehoert zur Testmap und laeuft beim Abspielen exakt gleich ab' (($kopf2 -match 'szene spiel') -and $summeLive2 -ne '' -and $summeLive2 -eq $summeWieder2) "$summeLive2 / $summeWieder2"

# Dritter Start (M4b)
$protokoll3 = if (Test-Path (Join-Path $aus3 'protokoll.txt')) { Get-Content (Join-Path $aus3 'protokoll.txt') -Raw -Encoding UTF8 } else { '' }
$erwartet3 = 'primaer=sturmgewehr;perks=sprintreflex;sturmgewehr:optik=holo'
Melde 'M4b: Test-Spielstand geladen (Spielerlevel 4)' ($protokoll3 -match 'Spielstand: .*spielstand\.toml, Spielerlevel 4 \(25000 XP\)') ''
Melde 'M4b: alle sieben Stellen gefunden und angeklickt (Teile, Reiter, Perk-Auswahl)' ($klicks3 -eq 7) (($geklickt | Select-Object -Skip $vorher3) -join ', ')
$bau3 = ''
if ($protokoll3 -match 'Neues Loadout ab Takt (\d+): (\S+)') { $bau3 = $Matches[2] }
Melde 'M4b: gesperrtes Teil und gesperrte Rauchgranate bleiben aus, freies Teil und Perk per Klick dran' ($bau3 -eq $erwartet3) "Loadout nach der Werkbank: $bau3"
$bauten3 = if (Test-Path (Join-Path $aus3 'bauten.toml')) { Get-Content (Join-Path $aus3 'bauten.toml') -Raw } else { '' }
Melde 'M4b: das Loadout mit Perk steht in der Bauten-Datei' ($bauten3 -match "aktuell = `"$([regex]::Escape($erwartet3))`"") ''
$aufnahme3 = Join-Path $aus3 'aufnahme.txt'
$kopf3 = if (Test-Path $aufnahme3) { (Get-Content $aufnahme3 -TotalCount 12) -join "`n" } else { '' }
Melde 'M4b: der Umbau mit Perk steht in der Aufnahme' ($kopf3 -match "bau_wechsel \d+ $([regex]::Escape($erwartet3))") ''
$geschrieben3 = (Test-Path $spielstand3) -and ((Get-Content $spielstand3 -Raw) -match 'spieler_xp = 25000') -and ((Get-FileHash $spielstand3).Hash -ne $stempel3)
Melde 'M4b: der Test-Spielstand wurde beim Beenden geschrieben (Aufgaben gezogen, XP unveraendert)' $geschrieben3 ''

$schluss = "$bestanden von $gesamt Pruefungen mit echten Eingaben bestanden"
Write-Host ''
Write-Host $schluss
(@("Milly - Werkbank mit echten Eingaben - $(Get-Date -Format 'dd.MM.yyyy HH:mm:ss')", "Bildschirm: $breite x $hoehe", '') + $zeilen + @('', $schluss)) |
    Set-Content -Encoding UTF8 (Join-Path $aus 'ergebnis.txt')
if ($bestanden -eq $gesamt) { exit 0 } else { exit 1 }
