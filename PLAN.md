# Milly – Spielplan

> **Einzige Quelle der Wahrheit** · Stand: 30.11.2026 · Arbeitstitel „Milly“ (❓ kann sich ändern) · **Protokoll v16** (auf `main`)
> Arbeits-, Team- und Testregeln stehen in [`AGENTS.md`](AGENTS.md); Bau-/Testbefehle in [`tools\DEVELOPER_REFERENCE.md`](tools/DEVELOPER_REFERENCE.md); Referenz-Hardware, NAS & Technik-Fallen in [`tools\TECH_NOTES.md`](tools/TECH_NOTES.md).

**Legende:** ✅ **Entschieden** (von Ammar bestätigt) · 💡 **Vorschlag** (vor Übernahme nach `main` mit Ammar klären) · ❓ **Offen** (vor abhängiger Umsetzung klären). Startwerte in `config\*.toml` legt die KI selbst fest und zeigt sie zum Feintunen.

---

## 1. Aktueller Projektstand (29.11.2026)

- **Abgeschlossene Grundlage (M0–M5d & Ausbau bis 29.11.2026):**
  - **Waffen & Werkbank:** **17 spielbare Waffen** (AR, SMG, Schrot, DMR, Sniper, LMG, Pistolen, Spezialwaffen inkl. M32 GL, RPG-7, Armbrust, M2 Flammenwerfer) + **M134-A2 Minigun** (alle **18/18** sauber im 3D-Geometrie-Prüfer), **41 prozedurale Skins**, **5 Trophäen-Anhänger**, 12 Attachment-Slots mit Gewichtssystem, **4-Ansichten-Werkbank** (Loadout-Dashboard, Text-Waffen-Wechsler, Taktische Blaupause, 2×6 Skins-/Anhänger-Dock) & gehärtete **Waffen-Bau-Pipeline**.
  - **Gameplay, Bosse & Events:** Wellen-Survival auf dem Industriegelände, Schießstand & Wellen-Sandkasten (`B` Werkbank, `F4` Experimentier-Menü), Hardcore-Modus, Spezial-Wellen (Stromausfall mit 8 Lichtdrohnen, Überfall, Juggernaut-Einsatz), Mini-Aufträge (HVT, Nachschub-Kiste), Beute-Drops, **Gegner-Klettern** (286 Off-Mesh-Links), **8 reguläre Gegner** + **4 Wellen-Bosse** (Juggernaut, Pyromane, Phantom, Techniker/Pionier) + **BIG BOSS Kommandant VEX** (alle 10 Wellen, 5,5 m, 3 Phasen, 4 zerstörbare Module, 2-Wellen-Siegerbuff).
  - **Ausrüstung & Killserien:** Tödlich (`[G]`: Splitter, Molotov, C4 + `[H]`, Claymore), Taktik (`[Q]`: Blend, Rauch, Stim-Spritze), **5 Feldausrüstungen** (`[C]`, Zeit-Cooldown + Kill-/Aufhebe-Bonus: Munitionskiste, Plattenkiste, Sanitäter-Station, Spezial-Magazin mit echter Nachlade-Animation, Notfall-Adrenalin), **8 Killserien** frei auf `[5]/[6]/[7]` (UAV, Stör-Impuls, Selbstschuss-Geschütz mit 2-Schritt-Aufstell-Modus, Jäger-Drohnen-Schwarm, Mörserschlag mit grünem Ziellaser, Napalm-Schlag, Kampf-Overdrive, Juggernaut-Anzug mit M134-Minigun). *Killserien-Regel:* jedes Vielfache der Kill-Zahl macht den Platz erneut bereit (kein Stapeln), Killserien-Kills zählen nicht für die Serie, Auslösen gibt kein XP.
  - **Koop, Online & Stabilität:** **Koop bis 10 Spieler** (2×5-Lobby, dynamisches 2-Spalten-HUD, Mehrheitsbeschluss beim Wellenrisiko, 1.-Person-Zuschauen, Ping-System `[V]`, Last-Stand-Pistole), **Protokoll v14** (Worst-Case-Snapshot `1.324 B < 1.350 B MTU`), autoritäre Online-Konten & signierter Selbst-Updater (`Milly.exe`), **Prestige komplett entfernt** (Konto „Artemis“ auf NAS wiederhergestellt), **AMD-OpenGL-Freeze behoben** (VBO-Orphaning, `glFenceSync`, Minimiert-Schutz, Standard „Randloses Fenster“).
- **Letzter Stand auf lokalem `main` (`80b0eec`, 29.11.2026):** Merge von `feat/feld-killserien` (3 Feldausrüstungen, 5 Killserien, M134-Minigun, Killserien-Fix, Protokoll v14) lokal gebaut & geprüft (`milly_tests.exe`: 481/486 grün, 5 vorbestehende rote Tests; `--pruefe-waffen alle`: 18/18 sauber; 2-Client-Koop- & Werkbank-Prüfbilder sauber). **Offen:** Linux-Bau/-Tests, `release.bat` / NAS-Deploy & Push auf `origin/main` (nach Ammars Freigabe).
- **Refactoring Phase 2–6 (30.11.2026, lokaler Branch `refactor/phase2-6`, uncommittet):** Phasen 2–6 fertig (toter Code, Header-Entkopplung & PCH, ~80 Helfer-Kopien zentral, RPG auf `Bauer` inkl. Trophäen-Fix, Koop-Sichtprüfung −34 %; aufgeteilt: `main.cpp` 5.840→2.216, `scene_frame.cpp` 5.016→1.375, `effects.cpp` 3.564→504, `bewegeGranaten` 815→42 Zeilen); **offen:** Ammars Schlussprüfung (Linux-Bau, Prüf-Flotte, ASan, ohne PCH, manueller Spieltest), dann Commit. Bericht: `output\refactor_bericht.md`.
- **Spieler-Profil (30.11.2026, lokaler Branch `feat/profil`, uncommittet, Protokoll v15):** Profilkarte oben rechts im Hauptmenü (Profilbild + Banner, Level, Online-Status) und Profil-Seite mit 4 Reitern und drehbarer 3D-Vorschau; erster Inhalt **15 Skins (7 männliche + 8 weibliche, dazu der Standard), 12 Accessoires, 19 Profilbilder (4 handgezeichnet), 11 Banner** in `werteortschritt.toml` (`[profil.<id>]`), freischaltbar über Level/Statistik (rückwirkend) und neue Zähler (Boss-Siege, Hardcore-Welle, Wiederbelebungen). Mitspieler sehen Skin/Accessoires an der Figur sowie Bild/Banner in Lobby, Tab-Tabelle und Auswertung (Daten nur im Hallo/LobbyZustand, Snapshot unverändert). **Offen:** Ammars Spieltest & Feintuning der Schwellen, Linux-Bau, `release.bat`/NAS-Deploy (Protokoll-Sprung), Arme der Ich-Ansicht passend zum Skin (eigener Schritt).
- **Englische Übersetzung (30.11.2026, lokal auf `main`, uncommittet):** Spiel startet auf Englisch, Deutsch bleibt unter Einstellungen → Anzeige → Sprache wählbar (`sprache` in `settings.toml`, `--sprache de|en`). Texte in `assets\lang\en.toml` (gleiche Schlüssel wie `de.toml`) und `en_terms.toml` (Namen aus `config\`, Kern- und Code-Texte über `Tw()`); `config\`, Kern und Protokoll unverändert. Webseite `docs\` englisch, deutsch unter `docs\de\`; README/SELF_HOSTING/llms.txt englisch, deutsche Fassungen unter `docs\de\`. **Offen:** Ammars Durchsicht der Begriffe, NAS-Deploy der Webseite, Linux-Bau, Prüf-Flotte (Soll-Bilder sind jetzt englisch).
- **Englische Ordner- und Dateinamen (30.11.2026, lokal auf `main`, uncommittet):** `kern`→`core`, `darstellung`→`client`, `werte`→`config`, `werkzeuge`→`tools`, `ergebnisse`→`output`, `herunterladen`→`downloads`, Unterordner (`assets/lang|icons|fonts|profile`, `client/weapons`, `docs/images|fonts`, `tools/checks|recordings`) und 302 Dateien (Quelltext, Skripte, Werte-Dateien, Shader, Doku). Auch Symbol-, Sound- und Profilbild-Dateien sowie die Spielerdateien (`save.toml`, `settings.toml`, `builds.toml`, `session.toml`) heißen englisch; Symbol-Kennungen ordnet `assets\icons\ids.toml` den Dateien zu. Unverändert: Schalter, TOML-Schlüssel, Bezeichner im Code, Ordner auf dem NAS/im Container. **Offen:** Linux-/Docker-Bau, Prüf-Flotte, Installer-/Update-Test, Abgleich mit offenen Feature-Branches.
- **Bekannte offene Kleinigkeiten:**
  1. 5 vorbestehende rote Kern-Tests (Rückstoß-/RPG-Tests aus früherem Stand) bereinigen.
  2. Online-Flug der eigenen M32-GL-Granate prüfen (`alter` im Snapshot).
  3. Soll-Prüfsummen der 2 festen Aufnahmen vor der nächsten vollen Prüf-Flotte aktualisieren.
  4. `tools\workbench_inputs_check.ps1` bei Bedarf auf das 4-Ansichten-Layout umstellen.
- **Archiv (ältere Stände & Logs):** Abgeschlossene ältere Meilensteine und Logs bis 29.11.2026 liegen gesichert im privaten Archiv-Repository (`SecretLUL/milly-archiv`).

---

## 2. Spiel-Design (bestätigte Grundregeln)

### Vision & Technik-Leitplanken
- ✅ **Schneller nativer PvE-Militär-Shooter** (C++20 ohne Engine), heutiges Setting (Spezialeinheit vs. fiktive Söldnerarmee), **Low-Poly-Stil** (alle 3D-Modelle selbst per Code gebaut).
- ✅ **Spaßprojekt ohne Geld** (später frei veröffentlichen, kein Klon eines bestehenden Spiels).
- ✅ **Pitch:** Rein, schnell ballern, Waffe hochleveln, neues Attachment dranschrauben, nochmal rein.
- ✅ **Smoothness & Performance:** Rohe Mausdaten, freies FPS-Limit (30–500 / Unbegrenzt), Vsync, FOV bis 140°, 4 Grafikstufen + Einzelschalter. Ziel: ≥ 165 FPS 1%-Lows auf Ammars Referenz-PC (1440p) und ≥ 60 FPS auf schwächeren PCs.

### Spielablauf, Gefühl & Kampf
- ✅ **Bewegung & Gunplay:** Laufen, Sprinten, Springen, Ducken, Sliden, Klettern (Mantle), Hitscan-Treffer mit Trefferzonen (Kopf/Körper/Gliedmaßen), lernbarer Rückstoß, ADS-Zoom, Durchschlag.
- ✅ **Dopamin-Feedback:** Hitmarker (rot bei Kill), eigene Headshot-/Kill-Sounds, sichtbares Treffer-Zucken & physikalische Ragdolls, XP-Popups, Serien-Ansagen, Kill-Feed mit Waffen-/Killserien-Symbolen, Medaillen, dezenter Headshot-Ruck.
- ✅ **Gesundheit & Panzerung:** 150 HP (Regeneration nach ~4 s) + 3 Panzerplatten à 60 (per `[E]` einsetzen, ~1 s). Solo: Tod = Rundenende. Koop (1–10 Spieler): Am Boden mit Last-Stand-Pistole (~30 s Ausbluten, ~3 s Aufheben), sonst Wiedereinstieg nächste Welle; lineare Gegner-Skalierung (bis 56 gleichzeitig aktiv).
- ✅ **Wellenpause:** ~18 s ohne Menü-Zwang; Munition, Panzerung, Granaten und explodierte Fässer werden aufgefüllt. Alle 5 Wellen Zwischenziel-Bonus, alle 10 Wellen Endboss **Kommandant VEX**.
- ✅ **Loadout:** Primärwaffe (`1`), Sekundärwaffe (`2`, Pistole oder Spezialwaffe), optional 3. Platz (`3`) via Perk **„Waffenmeister“**, Messer (`F`), Tödlich (`G`), Taktik (`Q`), Feldausrüstung (`C`), 3 feste Perk-Plätze (Tempo / Ausrüstung / Überleben) & 3 Killserien (`5`/`6`/`7`).

### Waffen, Attachments, Gegner, Progression & Maps
- ✅ **Waffen & Namen:** Echte Waffennamen stehen ausschließlich in `config\*.toml` (leicht änderbar vor Veröffentlichung). Neue Waffen nur nach **Pflicht-Referenzbild** & **4-Schritte-Workflow** (`tools\WEAPON_WORKFLOW.md`).
- ✅ **Attachments:** Alle Slots gleichzeitig belegbar; **Gewichtssystem** bremst Zielen/Tempo als natürlichen Preis. Jedes Teil hat ≥ 1 spürbaren Vorteil, ist 3D-sichtbar, über `config\attachments.toml` live-ladbar und per Test geprüft. Verhaltens-Attachments: Schalldämpfer (leiser + eigener Klang), Wärmebild (durch Rauch), Zweibein (auf Kante/Boden), Unterlauf-Werfer/-Schrot, Laser (Gegner sehen Strahl), Taschenlampe (blendet nah), Spezialmunition, Feuermodus-Umbau, Umbau-Kits.
- ✅ **Gegner-Grundsätze:** Starre Einzelteile (prozedural bewegt, Treffer pro Teil, Ragdoll beim Tod). Alle neuen Gegner-Waffen sollen grundsätzlich auch für Spieler ausrüstbar sein. **Gegner-Granaten verletzen keine Gegner.**
- ✅ **Progression (3 Säulen, ohne Prestige):** Waffenlevel (Attachments), Spielerlevel bis 100 (Gameplay-Freischaltungen bis 55, Veteranen-Kosmetik bis 100), Herausforderungen (Tarnmuster, Trophäen-Anhänger, tägliche & wöchentliche Aufgaben). Online-Spielstände autoritär auf dem Server.
- ✅ **Maps:** Erste Map = Industriegelände (mehrere Ebenen, explodierende Fässer, offene durchschießbare Geländer). Weitere PvE-Maps bewusst **ganz am Ende** (Richtungen: U-Bahn/Parkhaus, Container-Hafen/Frachtschiff, Schnee-Außenposten).

---

## 3. Offene Ausbau-Pläne

### 3.1 Phase 3 – PvP-Modus: 1v1 & FFA *(✅ vollständig durchgeplant am 28.11.2026 – noch offen)*

Alle Zahlen sind Startwerte in `config\` zum Feintunen:

- **✅ Modus 1 – 1v1 (Runden-Duell):**
  - **Ablauf:** **First to 7 Runden**, je **1 Leben/Runde**, **Seitenwechsel nach jeder Runde**, **60 s Rundenzeit** mit **Tiebreaker-Zone in der Mitte** (erhöhtes Podest) gegen Campen.
  - **Map – „Killhouse / Trainingshalle“ (~30 × 22 m):** Symmetrische taktische 3-Lane-Halle mit Holzkisten, Schießscharten, Kletterkanten und erhöhtem Mittel-Podest.
  - **Sonderregeln:** **Keine Auto-Heilung**, **keine Killserien & keine Feldausrüstung**. Optionaler Lobby-Schalter **„Gleiche Zufallswaffe“** (Gunfight-Style).
- **✅ Modus 2 – FFA (Free-for-All / Jeder gegen Jeden):**
  - **Ablauf:** **Bis zu 8 Spieler**, **First to 25 Kills** (oder **8 Minuten**), schneller **2-s-Respawn** am sichersten Punkt fern von Gegnern.
  - **Map – „Fracht-Terminal / Hafen-Depot“ (~60 × 50 m):** Offener Frachthof mit Containern, 2-stöckigem Kontrollhaus, Verladerampe, Laufstegen, Kletter-Routen und **freiem Himmel** (für Mörserschläge) – abgestimmt auf SMG, AR, Schrotflinte & Sniper.
  - **Sonderregeln:** **Auto-Heilung** (nach 4 s), **1,5 s Spawn-Schutz** (endet bei eigenem Schuss), **Killserien** (mit angepassten PvP-Kill-Kosten) und **Munitionskiste** (`[C]`) aktiv.
- **✅ Gemeinsame PvP-Regeln (1v1 & FFA):**
  - **100 HP, keine Panzerplatten** (Platten-Perks ohne Effekt im PvP).
  - **Klassisches Gunplay:** Eigenes Werkbank-Loadout (Waffen, Attachments, Skins, Anhänger). **RPG-7, M32 GL und Claymores gesperrt**; reguläre Waffen, Granaten (Splitter, Molotov, C4, Blend, Rauch, Stim) & Perks erlaubt.
  - **Sichtbarkeit & Feedback:** Gegner mit gut sichtbaren **roten Akzenten/Leuchtstreifen**; **roter Nametag nur beim direkten Anvisieren** (nie durch Wände/Rauch); **„Getötet von“-Anzeige** (Name, Waffe, Rest-HP).
  - **Lobby & Fortschritt:** Eigener PvP-Bereich im „Spielen“-Menü auf dem Server (`1v1` / `FFA`, **öffentlich** oder **privat mit Raum-Code**), **„Rematch“-Knopf**, **keine KI-Bots**. Volle Waffen-/Spieler-XP & allgemeine Tarnmuster + Match-Sieg-Bonus (`+500 XP`) + **eigene PvP-Statistik** (Siege, K/D).

### 3.2 Weitere offene Features & Technik-Punkte

- **✅ Juggernaut-Minigun in den Loot-Drops** *(vorgemerkt 28.11.2026)*: Seltene Beute-Drops (Legendäre Leih-Waffen) können auch die M134-Minigun droppen.
- **✅ Freeze-Wächter (Watchdog) in `client\message_win.cpp`** *(eingeplant 26.11.2026)*: Hintergrund-Thread überwacht Frame-Heartbeat; hängt der Hauptthread > ~8 s (außerhalb Laden/Update), schreibt er `output\haenger_<Datum>_<Uhrzeit>.txt` (Aufrufkette + letzte Logs) und `.dmp`, bevor Windows wegen `AppHang` abbricht.
- **Schießstand-Zeitparcours** *(offen aus 24.11.-Paket)*: Klappziele + Bestzeit-Tafel auf dem Schießstand.
- **✅ Zweiter PvE-Modus „Missionen“** *(später, sobald Kern-Ausbau steht)*: Kurze Einsätze mit Ziel (Ziel ausschalten, Objekt sichern, Extraktion).
- **✅ Weitere PvE-Maps** *(ganz am Ende)*: U-Bahn/Parkhaus, Container-Hafen/Frachtschiff, Schnee-Außenposten.

### 3.3 Veröffentlichung auf GitHub (Öffentliches Repo, Release & Self-Hosting) *(✅ umgesetzt am 30.11.2026)*

- **✅ Grundsatz – Self-Hosting statt zentralem Live-Server:** Öffentliches Repo/Release ohne fest verdrahteten Produktiv-Server. Spieler spielen lokal oder hosten `milly_server` selbst (eigener PC, eigenes NAS oder VPS).
- **✅ Laien-Guide fürs Self-Hosting:** Schritt-für-Schritt-Anleitung in [`SELF_HOSTING.md`](SELF_HOSTING.md) für (1) eigenen Windows-PC (LAN / Portfreigabe / Tailscale/ZeroTier), (2) eigenes NAS (`docker-compose`, UDP 27015 + optionale Konto-API) und (3) Linux-VPS (Build, Firewall, HTTPS-Reverse-Proxy).
- **✅ Entkopplung, Lizenz & Release v1.0:** Server-Defaults auf `127.0.0.1:27015` / leer umgestellt, private Server-Konfig nach `.gitignore` (`tools/nas_local.psd1`), frisches öffentliches Repo `SecretLUL/milly` unter **GNU GPL-3.0** (`Ammar Nashar (SecretLUL)`), altes privates Repo als `SecretLUL/milly-archiv` archiviert, Windows-Installer `Milly_Setup.exe` (Inno Setup 6), Landingpage unter `docs/`.

---

## 4. Ideen-Parkplatz (`💡` noch nicht entschieden)

- **Allgemein:** Zerstörbare Umgebung · Nachtsicht-Attachment & Nacht-Maps · Extraction-light / Roguelite-Runs · Mehr „Fass-Momente“ (zischende Gasflaschen/Drucktanks, anschießbare Stromkästen/Wasserpfützen mit Kurz-Stun) · Eigene englische Ping-Voice-Lines & eigene tiefe Juggernaut-Stimme · Optionaler VEX-Trophäen-Anhänger/Skin · Automatisches Koop-Aufheben in der Sanitäter-Station · Fahrzeuge (eher nein).
- **💡 Feldausrüstungen (`[C]`):**
  - **Trophy-System:** Dreibein-Radar, fängt 4–5 Gegner-Granaten/Grenadier-Geschosse in ~9 m ab.
  - **Klapp-Deckung:** Brusthohe Stahl-/Kevlar-Deckung mit Sichtschlitz, optional als Zweibein-Auflage.
  - **EMP-Störimpuls (Feld):** ~10-m-Impuls gegen Spezialisten (öffnet Schildträger, stört Juggernaut/Bomber, 2–3 s Stun).
  - **Sensor-Bake:** Sonar-Welle alle ~2,5 s (~22 m), markiert Gegner durch Rauch/Wände/Stromausfall.
  - **Lockvogel-Sender (Decoy):** Imitiert 10–12 s Schüsse & lenkt Gegner-KI ab.
- **💡 Killserien (`[5]`/`[6]`/`[7]`):**
  - **Versorgungs-Abwurf (4–5 Kills):** Fallschirm-Kiste mit zufälliger höherer Killserie, Leih-Waffe oder Vollversorgung.
  - **Präzisions-Luftschlag (8–10 Kills):** Per Ziellaser markierte Schneise (~35 × 6 m) mit Jet-Bordkanone (*BRRRT*).
  - **Erweitertes UAV (11–12 Kills):** Längere Aufklärung + Spezialisten-Marker + Team-Bonus (+15–20 % Schwachstellen-Schaden).
  - **Kampfhubschrauber (13–14 Kills):** Kreist ~30–35 s mit Bordkanone & Suchscheinwerfer.
  - **Taktischer Großschlag / „Wellen-Räumung“ (25 Kills ohne Tod):** 5 s Alarmsirene → räumt alle aktiven Gegner spektakulär weg + Bonus-XP.

---

## 5. Offene Fragen

| # | Frage | Spätestens bei |
|---|---|---|
| 2 | Scharfschützengewehr: echte Kugel-Flugzeit statt Hitscan? *(✅ Vorerst Hitscan, 22.11.)* | größeren Maps |
| 3 | Controller-Unterstützung? | nach v1 |
| 6 | Windows SmartScreen / Code-Signing für `Milly.exe`? | breiterer Weitergabe |
| 7 | Endgültiger Spielname (Arbeitstitel „Milly“)? | jederzeit |

---

## 6. Entscheidungs-Log (ab 29.11.2026)

> **Regel:** Neue Einträge kurz halten (1–2 Zeilen: Datum, `✅` Entscheidung, ggf. kurzer Grund). Ältere Logs bis 29.11.2026 liegen in `SecretLUL/milly-archiv`.

- **30.11.2026: 💡 Englisch als Standardsprache, Deutsch als Option in den Einstellungen (wartet auf Ammars ✅):** Spiel, Webseite und öffentliche Doku übersetzt; interne Doku, Code und Protokollzeilen bleiben deutsch.

- **30.11.2026: ✅ Umbau: Waffenwerte-Karte statt Praxis-Leiste:** 6 Balken wie im Wechsler (neu: Handhabung) mit grün/roter Vorschau beim Überfahren + „Außerdem“-Zeilen; `[1]`/Knopf klappt die Details-Spalte auf, Waffe rückt nach links, Teile bleiben wechselbar.

- **30.11.2026: ✅ 23 neue Medaillen (gesamt 33) + Bronze/Silber/Gold-Stufen (Protokoll v16):** Alle 23 neuen Szenario-Medaillen inkl. eigener SVG-Symbole, Stufenrahmen, Scroll-Vitrine und sparsamer Snapshot-Codierung umgesetzt.

- **30.11.2026: ✅ Spielerlevel-Cap auf 100 (Variante 2):** 3-Phasen-XP-Kurve bis 19.639.000 XP, alle Gameplay-Freischaltungen über Level 1–55 entzerrt (Juggernaut-Anzug Lv 55) und Veteranen-Kosmetik bis Level 100.

- **30.11.2026: ✅ Öffentliches GitHub-Repo `v1.0` (GNU GPL-3.0) & Self-Hosting:** Altes privates Repo als `milly-archiv` archiviert, Heimnetz-/NAS-Defaults entkoppelt, `README.md`, `SELF_HOSTING.md`, `LICENSE`, `docs/`-Landingpage & `Milly_Setup.exe` veröffentlicht.

- **30.11.2026: ✅ Spieler-Profil:** Profilkarte (Bild + Banner) ersetzt die Konto-Leiste; Skins, Accessoires, Bilder & Banner freischaltbar (Level/Statistik rückwirkend + neue Zähler Boss-Siege/Hardcore-Welle/Wiederbelebungen); Mitspieler sehen alles (Protokoll v15, nur Lobby-Paket); KONTO-Knopf liegt auf der Profil-Seite, ANMELDEN offline auf der Karte; Arme der Ich-Ansicht folgen separat.
- **30.11.2026: ✅ Weibliche Charakter-Skins:** 8 weibliche Skins (so viele wie männliche; 4 seriös, 4 bunt/albern inkl. Rosa „Zuckerwatte“) über `figur = "weiblich"` + `haar` im Katalog – nur Aussehen (Haare/Zopf, Taille), Trefferzonen & Protokoll v15 unverändert; Freischalt-Schwellen sind Startwerte.
- **30.11.2026: ✅ VEX-Koop-Balance:** ein Koop-Faktor +50 %/Spieler für Leben, Schild, Module, Leibwächter & Modul-Bonus (`config/waves.toml [boss_welle]`); Beitritt/Verlassen im Kampf rechnet anteilig um; Mörser (max. 4, rotierend) & Raketen verteilt auf mehrere Spieler.
- **30.11.2026: ✅ VEX-Untertitel im Film-/Kampagnen-Stil:** schlicht „**VEX:** …“ mittig auf 75 % Bildhöhe – Name extra-fett & rot, Satz weiß (normaler Schriftschnitt), leicht schwarzer Hintergrund; keine Box/Kopfzeile/Anführungszeichen mehr.
- **30.11.2026: ✅ Rückstoß-Feinschliff KRISS Vector & M249:** Vector wieder flacher (`0.95°/0.85°`, Kameraruck `1.25`) und M249 spürbar wuchtiger als M4A1 (`1.55°/1.20°`, Kameraruck `2.35`, Test-Schwellen angepasst).
- **30.11.2026: Refactoring Phase 2–6 umgesetzt** (siehe Projektstand); Spielkern-Prüfsummen, Waffen-, Effekt-, Boss- und Menübilder vorher/nachher gleich.
- **30.11.2026: ✅ RPG-7 ohne Unterlauf-Griffe** (hat schon 2 Griffe); Griff-Teile bleiben. RPG-Freischaltung: Schnellziel-Griff Lv 3→2, Sturm-Schaft Lv 14→13 (jedes Level bringt weiter ein Teil).
- **29.11.2026: ✅ `AGENTS.md` und `PLAN.md` token-freundlich entschlackt:** Historische Logs/Projektstände/abgeschlossene M5-&-Boss-Pläne 1:1 nach `archiv\` verschoben, Bau-/Test- & Technik-Referenzen nach `tools\DEVELOPER_REFERENCE.md` und `tools\TECH_NOTES.md` ausgelagert und „Schlank-bleiben“-Regel in `AGENTS.md` verankert.
