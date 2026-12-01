# Milly – Entwickler- & Prüf-Referenz

> Nachschlagewerk für Bau-Befehle, Einrichtung auf neuen PCs, Startdateien und Testschalter. Nur bei Bedarf öffnen — verbindliche Regeln stehen in [`AGENTS.md`](../AGENTS.md).

---

## 1. Einrichtung auf einem neuen Windows-PC (x64)

1. **Visual Studio 2022 Build Tools** (oder Visual Studio) mit Workload *Desktopentwicklung mit C++* (`tools\build.bat` findet `cl.exe` automatisch über `vswhere`).
2. **CMake** (≥ 3.24), **Ninja**, **Git** und **GitHub CLI (`gh`, einmalig `gh auth login`)** im `PATH`.
3. *Optional:* **Python 3** (für `tools\weapon_check.py`, `tools\icons_from_model.py`) und **Docker Desktop** (für Linux-Server-Bau & Linux-Kern-Tests in Debian 12).
4. Beim **ersten Bau** lädt CMake alle Bibliotheken aus `CMakeLists.txt` automatisch per `FetchContent` nach `build\` (Internet nötig).

---

## 2. Bau- & Release-Befehle

> **Automatischer NAS-Schutz in `tools\build.bat`:** Prüft `%USERPROFILE%\.ssh\id_ed25519` + `known_hosts`, Branch `main` und `NETZ_PROTOKOLL_VERSION`.
> - Auf Ammars PC (`main`, gleiches Protokoll): baut Windows-Release + Linux-Server in Docker (ohne Tests) und spielt Server + `config\*.toml` mit Staging, Backup, Health-Check und Rollback aufs NAS auf.
> - Bei Protokoll-Wechsel blockiert `tools\build.bat` den NAS-Deploy und verweist auf `release.bat`.
> - Auf Feature-Branches oder Mitentwickler-PCs wird das NAS automatisch übersprungen.
> - **Laufende `Milly.exe` vorher schließen**, sonst bricht `tools\build.bat` mit Exit-Code `3` ab.

| Befehl | Was er tut | Wann benutzen? |
|---|---|---|
| `tools\build.bat` / `tools\build.bat release` | Windows-Release (`Milly.exe`, `milly.exe`, `milly_tests.exe`, `milly_server.exe`); auf Ammars PC auf `main` inkl. Linux-Server & NAS-Deploy | Standard |
| `tools\build.bat release --ohne-linux` / `--ohne-nas` | Nur Windows-Release | Schnelle lokale Schleifen |
| `tools\build.bat kern` | Nur Spielkern, `milly_tests.exe`, `milly_server.exe` | Schnelle Kern-/Test-Schleifen |
| `tools\build.bat debug` / `tools\build.bat asan` | Debug-Build / Debug mit AddressSanitizer | Fehlersuche & Speicherprüfung |
| `cmake -S . -B build\ohnepch -G Ninja -DMILLY_NUR_KERN=ON -DMILLY_PCH=OFF` + `cmake --build build\ohnepch` | Tests ohne vorkompilierte Kopfdateien (PCH) | Prüfen, ob jede Test-Datei ihre Includes selbst angibt |
| `tools\build.bat linux` | Linux-Bau & Linux-Kern-Tests im Docker-Container (Debian 12) | GCC-/Linux-Prüfung unter Windows |
| `./tools/build_linux.sh [release\|debug\|asan\|kern] [--tests]` | Nativer Linux-Build (Client `./Milly`, `milly_server`, `milly_tests`) | Direkt unter Linux |
| `./tools/package_linux.sh` | Packt portables Linux-Paket (`output/Milly-Linux-x86_64.tar.gz`) | Linux-Weitergabe |
| `release.bat` *(nur Ammar, `main`)* | Windows-Release + Smoke-Tests (~4,5 s) + signiertes Freunde-Paket + Linux-Server & NAS-Deploy + GitHub-Push (`--volle-tests`, `--ohne-push`, `--kein-bau`, `--hilfe`). **Ohne Argumente öffnet sich ein Auswahl-Menü** (`tools\release_menu.ps1`, Start erst nach Taste `J`); `--ohne-menue` startet den schnellen Release direkt. Mit `--version vX.Y.Z` zusätzlich öffentlicher `Milly_Setup.exe` (ohne private Server-Adresse, geprüft), Git-Tag & GitHub-Release (startet Docker-Bau) | Vor Release für Freunde & GitHub (öffentliche Version: Patch = nur Fixes, Minor = neue Inhalte/Protokoll-Wechsel) |

---

## 3. Wichtige Prüf- & Test-Kommandos

> **Pflicht:** Automatische `milly.exe`-Läufe **immer** mit `--stumm` (oder `--lautstaerke 0`) und **immer** mit `--sandkasten` oder temporären Dateipfaden (`--fortschritt`, `--bauten`, `--einstellungen` unter `output\...`).

```powershell
# Alle Windows-Kern-Tests (oder gezielt filtern)
.\build\release\bin\milly_tests.exe
.\build\release\bin\milly_tests.exe -sf="*test_waffen_geometrie*"

# Waffen-Bau-Pipeline (Geometrie-Prüfer, 6-Ansichten-Prüfbank, 1-cm-Raster, SVG)
.\build\release\bin\milly.exe --pruefe-waffen alle
python tools\weapon_check.py sturmgewehr
python tools\weapon_check.py sturmgewehr --bau "optik=holo,kosmetik=tarn_serien_energie" --referenz bild.png
python tools\weapon_check.py --raster-vorlage bild.png --laenge-cm 82
python tools\icons_from_model.py <kennung>

# Verstecktes, lautloses Menü-Prüfbild (z. B. Werkbank, Hauptmenü, Fortschritt, Koop, Lobby)
.\build\release\bin\milly.exe --versteckt --stumm --sandkasten --test-bild werkbank --bau "primaer=sturmgewehr;sturmgewehr:kosmetik=tarn_magma" --fenster 1920x1080 --aufloesung 1920x1080 --ausgabe output\test_werkbank

# Verstecktes, lautloses In-Game-Bild (Schießstand; Taste I = Bit 1048576, Taste 2 = Bit 262144)
.\build\release\bin\milly.exe --versteckt --stumm --schnell --sandkasten --szene schiessstand --bau "primaer=sturmgewehr;sturmgewehr:kosmetik=tarn_magma" --test-tasten 1048576 --screenshot-takt 45 --ende-takt 46 --fenster 1920x1080 --aufloesung 1920x1080 --ausgabe output\test_inspektion

# Lokaler Koop-Server für Tests (ohne --daten für lokale Testschalter)
.\build\release\bin\milly_server.exe --koop --port 27990 --koop-dauer 30

# Volle Prüf-Flotte (nur bei Meilensteinen / großen Änderungen)
powershell -ExecutionPolicy Bypass -File tools\checks.ps1
powershell -ExecutionPolicy Bypass -File tools\checks.ps1 -OhneLinux

# Alle verfügbaren Optionen anzeigen
.\build\release\bin\milly.exe --hilfe
.\build\release\bin\milly_server.exe --hilfe
```

### Häufige Testschalter
- **Szenen & Bots:** `--szene wellen|schiessstand|testmap`, `--erzeuge-aufnahme DATEI --saat N --takte N`, `--abspielen DATEI`, `--versteckt --schnell --stumm`, `--screenshot-takt N --ende-takt N`.
- **Menü-Bilder (`--test-bild NAME`):** `hauptmenue`, `spielen`, `pause`, `frage`, `werkbank`, `loadout`, `fortschritt`, `fortschritt_waffen`, `statistik`, `einstellungen`, `einstellungen_steuerung|bild|ton|anzeige|konflikt|standard`, `auswertung`, `koop`, `lobby` (mit `--server`/`--port`), `symbole`, `ladebild`, `hauptmenue_online`, `profil`, `profil_banner`, `profil_skin`, `profil_accessoires` (Spieler-Profil: **nicht** mit `--sandkasten`, sonst fehlt die Profilkarte – stattdessen `--fortschritt`/`--bauten` auf Kopien unter `output\`).
- **Spezial-Schalter:** `--test-gegner`, `--test-gegner-neu`, `--test-scoreboard`, `--test-panzerung X`, `--test-rauch x,y,z`, `--test-kamera`, `--test-blick`, `--test-profil-drehung GRAD` (Figur der Profil-Seite drehen, 180 = von hinten), `--test-ort`, `--test-ohne-effekte`, `--test-ohne-anzeige`, `--test-ablauf werkbank_test|sandkasten|schiessstand` (immer mit Kopien für `--fortschritt`, `--bauten`, `--einstellungen`), `--heute JJJJ-MM-TT`.
- **Server-Testschalter (nur lokal ohne `--daten`):** `--test-killserien-bereit`, `--test-gegner`.
- **Protokoll-Prüfung:** Im Ausgabelog prüfen auf `Symbole: keins fehlt` und `Texte: keins fehlt`.

---

## 4. Ordner- & Startdateien-Übersicht

| Pfad | Inhalt |
|---|---|
| `core\` | Deterministischer 60-Hz-Spielkern ohne Grafik/Sound (Windows & Linux bitgleich) |
| `client\` | Fenster, OpenGL-Zeichner, 3D-Waffen (`client\weapons\*.cpp`), Effekte, Sound (`miniaudio`), HUD & Menüs (`Dear ImGui`) |
| `server\` | `milly_server` (Headless-Koop-/Online-Solo-Server & Lasttest) |
| `config\` | Spielzahlen als TOML (`waffen`, `attachments`, `fortschritt`, `gegner`, `spieler`, `perks`, `wellen`) mit Live-Reload |
| `assets\` | GLSL-330-Shader (`shader\`), Sounds (`sounds\`), SVGs (`icons\`, Kennung → Datei in `ids.toml`), Schriften (`fonts\`), UI-Texte (`lang\de.toml`), `LICENSES.md` |
| `tests\` | Automatische `doctest`-Kern-Tests |
| `tools\` | Prüf-Flotte (`checks.ps1`), Waffen-Workflow (`WEAPON_WORKFLOW.md`, `weapon_check.py`, `icons_from_model.py`), Docker/NAS-Skripte, Nachweise, Hilfs-Starts (`start\`) |
| `archiv\` | Abgeschlossene Meilensteine & ältere Logs (nur zum Nachschlagen) |

**Startdateien für Menschen:** `Milly.exe` im Projektordner (Hauptmenü ohne Konsole); Hilfs-Starts unter `tools\start\` (`Start Game.bat`, `Start Shooting Range.bat`, `Start Sandbox.bat`, `Start Local Co-op Server.bat`, `Run Checks.bat`, `Start Stress Test.bat`).
