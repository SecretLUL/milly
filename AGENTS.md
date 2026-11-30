# Milly – Leitfaden für KI-Agenten

Gilt für **alle KI-Agenten** auf Ammars PC und bei Mitentwicklern.

## 1. Start-Pflicht, Rollen & Sprache

- **Vor jeder Aufgabe & vor jedem Bau:** `git fetch origin` ausführen (auf `main` bei sauberem Arbeitsverzeichnis direkt `git pull`). Gibt es neue Commits auf `origin/main`, fasse sie in 1–2 Sätzen auf Deutsch zusammen; auf einem Feature-Branch melde kurz, falls `origin/main` weiter ist.
- **Team:** **Ammar** (Projektinhaber) und sein **Mitentwickler** steuern beide per KI-Agenten und programmieren nicht selbst. Falls unklar, kurz klären, mit wem du arbeitest (Mitentwickler nie für Ammar halten).
- **Sprache & Nachweise:** Immer auf **verständlichem Deutsch** antworten (Fachbegriffe kurz erklären). Ergebnisse werden an **Tests, Zahlen, Programmausgaben und Screenshots** beurteilt, nicht am Code.
- **Quelle der Wahrheit & Entscheidungsrecht:** Vor jeder Arbeit [`PLAN.md`](PLAN.md) lesen. Endgültige `✅`-Entscheidungen über alles im Spiel Merkbare trifft **Ammar** (bei Mitentwicklern spätestens beim PR). Mitentwickler setzen keine eigenen `✅` in `PLAN.md`.
- **Doku schlank halten:** Neue Einträge im `Entscheidungs-Log` in `PLAN.md` maximal **1–2 kurze Zeilen** (Datum + Entscheidung, keine langen Datei-/Test-Protokolle). Im Abschnitt „Projektstand“ den Ist-Stand **aktualisieren statt anzuhängen**.

## 2. Architektur & Detail-Referenzen

**Milly** ist ein nativer First-Person-PvE-Shooter in **C++20 ohne Engine** (`raylib`, `JoltPhysics`, `miniaudio`, `Dear ImGui` + `rlImGui`, `Recast/Detour`, `ENet`, `toml++`, `nanosvg`, `doctest` — alle gepinnt in `CMakeLists.txt`).

- `core\` – deterministischer 60-Hz-Spielkern **ohne** Grafik/Sound (bitgleich Windows & Linux).
- `client\` – OpenGL-Zeichner, 3D-Waffen (`client\weapons\*.cpp`), Effekte, Sound, HUD & Menüs.
- `server\` – `milly_server` (Headless-Server & Lasttest für Windows/Linux).
- `config\*.toml` – alle Spielzahlen mit Live-Reload; `assets\lang\de.toml` – zentrale deutsche UI-Texte (`T(...)`/`Tf(...)`); `tests\` – `doctest`-Kern-Tests.

**Nur bei Bedarf lesen (nicht pauschal laden):**
- Bau-, Einrichtungs-, Test- & Prüfbild-Befehle: [`tools\DEVELOPER_REFERENCE.md`](tools/DEVELOPER_REFERENCE.md)
- Ammars Referenz-PC (gilt **nicht** für Mitentwickler!) & bekannte Technik-Fallen: [`tools\TECH_NOTES.md`](tools/TECH_NOTES.md)
- Verbindlicher 4-Schritte-Waffen-Workflow: [`tools\WEAPON_WORKFLOW.md`](tools/WEAPON_WORKFLOW.md)

## 3. Goldene Regeln

1. **Testläufe immer lautlos (Pflicht!):** Jeder automatische/versteckte Start von `milly.exe` MUSS `--stumm` (oder `--lautstaerke 0`) setzen. Vor Vollbild-, Ton- oder Eingabe-Tests per `Get-Process` prüfen, ob ein Spiel läuft (sonst nachfragen oder `--versteckt --stumm` nutzen).
2. **Benutzerdateien nie anfassen:** `save.toml`, `builds.toml`, `settings.toml`, `session.toml` im Projektordner nie überschreiben → immer `--sandkasten` oder Kopien unter `output\` (`--fortschritt`, `--bauten`, `--einstellungen`).
3. **Prüfen mit Augenmaß:** Bei kleinen Änderungen genügen Bau (`tools\build.bat release --ohne-linux`), `build\release\bin\milly_tests.exe` und ein gezielter Testlauf bzw. ein verstecktes Prüfbild (PNG **selbst ansehen**!). Volle Prüf-Flotte (`tools\checks.ps1`) + ASan nur bei Meilensteinen oder breiten Kern-/Renderer-Änderungen. Im Bericht immer klar sagen, was gelaufen ist und was nicht.
4. **Determinismus im Spielkern:** In `core\` keine Wanduhr (`std::chrono`), kein `std::random_device`, keine adressabhängigen Reihenfolgen — Zufall nur über `Saat`. Grafik-Zufall/Animationen sauber getrennt in `client\` (`zeitBild`).
5. **Werte, Texte, Assets & Bibliotheken:** Zahlen in `config\*.toml` (in `core\values.cpp` validieren), UI-Texte in `assets\lang\de.toml` (im Log prüfen: `Symbole: keins fehlt` und `Texte: keins fehlt`). Neue Assets nur frei/CC0/selbst erstellt + Eintrag in `assets\LICENSES.md`. Keine neue Bibliothek ohne Rückfrage.
6. **Multiplayer & Server lokal testen (Protokoll v15):** Niemals automatische Tests gegen produktive Live-Server fahren. Änderungen lokal offline, im Sandkasten oder gegen lokalen `milly_server.exe --koop` (`127.0.0.1`) prüfen. Protokoll-Änderungen vorher abstimmen; ENet-Snapshots unter **1.350 B MTU** halten.
7. **Waffen-Regel (Pflicht-Referenzbild & 4-Schritte-Workflow):** Eine neue 3D-Waffe erst anlegen/bauen, wenn der Entwickler ein **Referenzbild** geliefert hat (sonst zuerst nachfragen). Bei jeder neuen/überarbeiteten Waffe zwingend [`tools\WEAPON_WORKFLOW.md`](tools/WEAPON_WORKFLOW.md) befolgen: (a) `--raster-vorlage`, (b) Blockout + Referenz-Overlay/IoU, (c) Details/LEGO-Andocken ohne Z-Fighting (`b.schwebend()` für bewusste Ausnahmen, `b.ton(...)` für Skin-Akzente), (d) Abnahme per `milly.exe --pruefe-waffen <kennung>`, `weapon_check.py` (Bilder selbst ansehen), `icons_from_model.py` und `milly_tests.exe`.

## 4. Bauen & Git-Workflow

- **Standard-Bau:** `tools\build.bat release` (schnell nur Windows: `tools\build.bat release --ohne-linux`; nur Kern/Tests: `tools\build.bat kern`). Laufende `Milly.exe` vorher schließen (sonst Exit-Code `3`).
- **NAS-Schutz:** `tools\build.bat` erkennt automatisch Ammars PC + Branch `main` + passendes Protokoll (spielt nur dann Linux-Server aufs NAS auf; auf Feature-Branches/Mitentwickler-PCs wird NAS übersprungen). Komplette Releases für Freunde & GitHub nur auf Ammars PC per `release.bat`.
- **`main`-Schutz (GitHub Free sperrt `main` nicht!):**
  - **Mitentwickler:** Niemals direkt auf `main` committen oder pushen! Immer eigenen Branch anlegen, testen, pushen und per `gh pr create` einen Pull Request nach `main` stellen. Merge nach `main` nur nach Ammars OK. `PLAN.md` auf Feature-Branches möglichst nicht unnötig umschreiben.
  - **Kein Force-Push auf `main`** und keine fremden Commits umschreiben.
- **Git-Konflikte:** Sofort anhalten, auf Deutsch erklären, niemals fremde Arbeit stillschweigend verwerfen (`--ours`/`--theirs`).
- **Nie committen:** `save*.toml`, `builds.toml`, `settings.toml`, `session.toml`, `Milly.exe`, `build/`, `output/`, `downloads/`, private Schlüssel (`*.pem`, `*.key`, `*.pfx`, `*.p12`, `.env`). *(`client\update_key.h` enthält nur den öffentlichen Schlüssel.)*
