# Milly – Technik-Notizen, Build-Hinweise & bekannte Fallen

> Ausgelagerte technische Referenz. Nur öffnen bei Build-, Grafik-, Physik-, NavMesh- oder Server-Fragen.

---

## 1. Build-Umgebung & Server-Deploy (Überblick)

- **Windows-Werkzeuge:** VS 2022 Build Tools (`cl.exe` nicht im `PATH`, wird per `vcvars64.bat` / `tools\build.bat` geladen), CMake 4.x, Ninja, Git, Python 3.12 (für Hilfsskripte), optional Docker Desktop (WSL2-Backend; Image `milly-linux` auf Debian 12 für Linux-Server & Linux-Kern-Tests) und Inno Setup 6 (`ISCC.exe`) für `Milly_Setup.exe`.
- **Projekt-Repository:** `https://github.com/SecretLUL/milly` (GNU GPL-3.0).
- **Dedizierter Linux-Server (`milly_server`):** Kann per Docker-Compose (`milly-server` für UDP 27015 + Konto-API 8770 + optional `milly-web` für die statische Website) betrieben werden; eigene Server-/SSH-Zugangsdaten gehören lokal in `tools/nas_local.psd1` (wird von Git ignoriert, Vorlage in `tools/nas_local.example.psd1`).
- **SSH-Regel:** Server-Skripte nutzen ausschließlich SSH-Schlüsseldateien (`%USERPROFILE%\.ssh\id_ed25519`), niemals Passwörter anfordern oder eintippen.

### Regel für sichtbare / Vollbild-Läufe & Benchmarks
- Entwickler nutzen den PC oft nebenbei weiter (z. B. anderes Spiel).
- **Vor jedem Vollbild-Lauf, Lauf mit Ton oder Test mit echten Eingaben** (`workbench_inputs_check.ps1`, `Start Stress Test.bat`, `--vollbild`, `--messen`) per `Get-Process` prüfen, ob ein Spiel/Vollbildprogramm läuft — falls ja, nachfragen oder auf `--versteckt --stumm` ausweichen.
- Grafik-Tests brauchen eine angemeldete Windows-Desktop-Sitzung. FPS-Messungen sind nur ohne Fremdlast aussagekräftig.

---

## 2. Baukasten (C++20 ohne Engine, `CMakeLists.txt` gepinnt)

| Aufgabe | Bibliothek | Lizenz | Hinweis |
|---|---|---|---|
| Fenster, Eingabe, OpenGL 4.3 | **raylib** 6.2 (ohne `raudio`) | zlib | rohe Mausdaten, Render-Targets |
| 3D-Audio | **miniaudio** 0.11.26 | MIT-0 / PD | direkt eingebunden (nicht raylibs Kopie) |
| Physik & Kollision | **Jolt Physics** 5.7.0 | MIT | `CharacterVirtual`, Trefferzonen, Ragdolls; Linux braucht GCC ≥ 12 |
| Menüs & HUD | **Dear ImGui** 1.93.0 + **rlImGui** | MIT / zlib | eigenes Styling + SVG-Symbole |
| Wegfindung | **Recast/Detour** (`9f4ce64`) | zlib | NavMesh + 286 Off-Mesh-Kletter-Links |
| Netzwerk | **ENet** v1.3.18 (`2662c0d`) | MIT | UDP zuverlässig/unzuverlässig, 1.350-B-MTU-Limit |
| HTTPS-Konto-Client (Linux) | **libcurl** (Systembibliothek) | curl/MIT | Windows nutzt `WinHTTP`; Linux linkt optional `CURL::libcurl` |
| Werte-Dateien | **toml++** | MIT | Live-Reload per `std::filesystem` |
| SVG-Symbole | **nanosvg** (`239e102`) | zlib | rendert eigene `assets\icons\*.svg` |
| Kern-Tests | **doctest** 2.5.3 | MIT | Windows & Linux bitgleich |

---

## 3. Bekannte technische Fallen (im Projekt verifiziert)

### Grafik, OpenGL & AMD-Treiber
- **Kein raylib-Headless für Screenshots & kein direktes Auslesen aus verstecktem Fenster:** Immer ins Render-Target (Textur) zeichnen und als PNG speichern (sonst Software-Renderer ohne Shader bzw. Fehler bei AMD-Treibern).
- **AMD-OpenGL-Freeze-Schutz (28.11.2026):** Instanz-, Rauch-/Feuer- und Lichtkegel-VBOs nutzen **Buffer-Orphaning** (`glBufferData(NULL, GL_STREAM_DRAW)` + `glBufferSubData`), plus **`glFenceSync`-Rahmenbremse** (max. 2 Frames voraus) und **Minimiert-Schutz** (kein 3D-Draw/`SwapBuffers` bei 0×0). Standard-Fenstermodus für neue Installationen ist **Randloses Fenster** statt exklusivem Vollbild.
- **Pixelgleiche Test-Screenshots:** Auf demselben PC gilt 0 abweichende Pixel bei reproduzierbaren Aufnahmen. Effekte/Zufall in `client\` hängen nur vom Takt (`zeitBild`) und einer vom Kern getrennten Zufallsfolge ab.

### Recast/Detour (Gegner-Navigation, `core\navigation.cpp`)
- **`separationWeight` ist ein Tempo in m/s**, kein Faktor — wirkt über volle `collisionQueryRange` (4,8 m). Bei Werten ≥ Lauftempo blockieren langsame Gegner (z. B. Gepanzerte) einander dauerhaft. Unser Wert: `0.5`.
- **Stehende Läufer (`halteAn`) weichen niemandem aus:** Auf Treppen/in Türen erst `Navigation::istEng` prüfen (`Spiel::bleibeStehen`).
- **Blockierte Ziele:** `Navigation::unterwegs` zählt „nah am Ziel & kein Fortschritt“ als angekommen.
- **`requestMoveTarget` nicht dauernd für dasselbe Ziel neu aufrufen:** Wirft den Pfad weg und füllt die Path-Queue (8 Plätze). Immer über `Navigation::setzeZiel`.
- **NavMesh-Änderungen (`rcMarkBoxArea`):** Ändern die Polygonzahl und damit Kern-Prüfsummen fester Aufnahmen.

### Determinismus, Netzwerk & Linux
- **Linux-Client & -Server-Build:** Nativ unter Linux per `./tools/build_linux.sh release` (GCC ≥ 12, X11, OpenGL 4.3, optional `libcurl`). Unter Windows baut `tools\build.bat linux` weiterhin den Linux-Server & Kern-Tests im Docker-Container (`milly-linux`, Debian 12).
- **Snapshot-Budget:** ENet-Snapshots strikt unter **1.350 Bytes MTU** halten (auch im 10-Spieler-Boss-Worst-Case).
- **Werte-Tests:** Neue Felder in `config\*.toml` immer in `core\values.cpp` (`pruefeAbschnitte`) validieren.
