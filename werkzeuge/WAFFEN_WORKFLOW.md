# Fester 4-Schritte-Waffen-Workflow (Milly)

Dieser Leitfaden ist verbindlich für **alle KI-Agenten**, die eine neue 3D-Waffe bauen oder eine bestehende Waffe optisch überarbeiten.
Er baut direkt auf der **Waffen-Bau-Pipeline** auf (`darstellung\waffen\`, `darstellung\waffen_pruefer.*`, `werkzeuge\waffe_pruefen.py`, `werkzeuge\symbole_aus_modell.py`).

> **Grundregeln:**
> - **Kein neues 3D-Waffenmodell ohne Referenzbild:** Vor Beginn einer neuen Waffe immer zuerst beim Entwickler ein Referenzbild einholen.
> - **Keine externen 3D-Formate / kein TOML-Live-Reload für Geometrie:** Waffen bleiben kompaktes, deterministisches C++20 unter `darstellung\waffen\<kennung>.cpp` (1 Datei pro Waffe).
> - **Alle automatischen Spiel-Starts lautlos & im Sandkasten:** Immer `--versteckt --stumm --sandkasten`, niemals echte Benutzerdateien (`spielstand.toml`, `bauten.toml`, `einstellungen.toml`) anfassen.

---

## Die 4 Pflicht-Schritte

### Schritt (a): Referenzbild aufs 1-cm-Raster legen & Maßtabelle ablesen
Bevor die erste Zeile C++ geschrieben wird:

1. Referenzbild (am besten klare Seitenansicht) auf das kalibrierte 1-cm-Koordinatenraster legen:
   ```powershell
   python werkzeuge\waffe_pruefen.py --raster-vorlage pfad\zum\referenzbild.png --laenge-cm 82 --ausgabe ergebnisse\vorlage_waffe.png
   # Falls die Mündung im Referenzbild nach links zeigt: zusätzlich --ref-spiegeln
   ```
2. Das erzeugte PNG selbst ansehen (`read_file`) und eine kurze **Maßtabelle** in Milly-Waffenkoordinaten aufstellen:
   - **`+Z`**: nach vorn zur Mündung (in Metern; im Raster in cm beschriftet)
   - **`+Y`**: nach oben (Kimme/Korn, Schiene)
   - **`+X`**: seitlich (Waffenmitte liegt auf `x = 0`)
   - Ablesen für: Schaft/Kolben, Gehäuse (Lower/Upper), Griffwinkel & Länge, Abzugsbügel, Magazin, Handschutz, Lauf, Mündung, Visierung sowie die Ankerpunkte für Attachments (`slotAnker`).

---

### Schritt (b): Blockout (grobe Silhouette) bauen & per Referenz-Overlay abgleichen
1. Datei `darstellung\waffen\<kennung>.cpp` anlegen (oder öffnen) und zuerst **nur die Haupt-Baugruppen** (Gehäuse, Schaft, Lauf, Handschutz, Griff, Magazin) als saubere Grundkörper bauen.
2. **LEGO-Andocken statt „Blind-Zahlen“ verwenden** (siehe `darstellung\waffen\bauer.h`):
   - Jede `Bauer`-Methode gibt eine `TeilBox` zurück (`min`/`max`, `links()`, `rechts()`, `unten()`, `oben()`, `hinten()`, `vorn()`, `breite()`, `hoehe()`, `laenge()`, `mitte()`, `groesse()`).
   - Folge-Teile direkt relativ andocken (`ANDOCK_UEBERLAPP = 1 mm` verhindert unbeabsichtigte Luftspalte):
     - `b.darueber(basis, ...)` / `b.aufOberkante(basis, ...)`
     - `b.darunter(basis, ...)` / `b.unterUnterkante(basis, ...)`
     - `b.davor(basis, ...)` / `b.dahinter(basis, ...)`
     - `b.linksAn(basis, ...)` / `b.rechtsAn(basis, ...)`
     - `b.rohrDavor(basis, ...)`
3. Bauen (`werkzeuge\bauen.bat release --ohne-linux --ohne-nas`) und sofort den **Referenz-Vergleich** starten:
   ```powershell
   python werkzeuge\waffe_pruefen.py <kennung> --referenz pfad\zum\referenzbild.png --ausgabe ergebnisse\blockout_<kennung>
   # Optional: --ref-spiegeln, --ref-schwelle <WERT>, --ohne-ingame (im Blockout besonders schnell)
   ```
4. `pruefblatt_<kennung>.png`, `referenz_overlay.png` und `referenz_diff.png` öffnen und prüfen:
   - **Grün** = Treffer, **Rot** = 3D-Modell steht über, **Blau** = Bereich aus Referenz fehlt.
   - Proportionen und Gesamtlänge angleichen, bis die Silhouette sauber passt (Richtwert: hohe IoU-Deckung, keine verschobenen Baugruppen).

---

### Schritt (c): Details, Grundformen, bewegliche Teile, Attachments & Skins andocken
Sobald das Blockout sitzt, Details sauber aufbauen:

1. **Verfügbare Grundformen & Helfer in `darstellung\waffen\bauer.h`:**
   - `teil` / `stahl` / `polymer` / `blank` (`Form::Quader`, `Form::Fase`)
   - `zylinderZ` / `zylinderY` / `zylinderX` (`Form::Zylinder`)
   - `keil` (`Form::Keil`)
   - `kegelZ` / `kegelY` / `kegelX` (`Form::Kegel`) – z. B. Gefechtskopf-Spitzen, Konen, Kornsockel
   - `kegelstumpfZ` / `kegelstumpfY` / `kegelstumpfX` (`Form::Kegelstumpf`) – z. B. Venturi-Düsen, Mündungs-Übergänge, Optik-Trichter, Gasblöcke
   - `bogen(start, kontrolle, ende, breite, dicke, segmente, ...)` – quadratische Bézier-Kurve mit einheitlicher Kurvenebene, automatischer Gelenk-Überlappung und Anti-Z-Fight-Breitenversatz für Abzugsbügel, gebogene Magazine, Tragebügel und Armbrust-Wurfarme
2. **Kein Z-Fighting erzeugen:**
   - Zwei Bauteile mit **unterschiedlicher Farbe oder Materialart** dürfen keine koplanaren Außenflächen (`< 0,12 mm`) überlappen lassen.
   - Aufgesetzte Details (Gravuren, Platten, Schienen, Abzeichen, Leuchtpunkte) immer mindestens **0,3–1,0 mm** klar vor die Trägerfläche setzen oder sauber einrücken.
3. **Bewusst schwebende Ausnahmen explizit markieren:**
   - Nur echte Ausnahmen (z. B. frei schwebendes Holovisier-Absehen) in einen Scope `{ auto s = b.schwebend(); ... }` setzen. Alles andere muss physisch verbunden sein!
4. **Alle 41 Skins sauber unterstützen:**
   - Für getarnte Grundflächen immer `b.tarne(hell, dunkel, t.muster())` setzen und bei dunkleren/helleren Skin-Akzenten immer `b.ton(farbe, faktor)` (statt rohem `dunkler(...)`) verwenden, damit bei `Serien-Energie`, `Dunkle Materie`, `Leopard` usw. keine vergessenen flachen Akzentteile entstehen.
5. **Bewegliche Teile & Attachments anbinden:**
   - Prüfen, dass Verschluss (`verschluss`), Spannhebel (`spannhebel`), Pump-Vorderschaft (`pumpAnteil`), Klappschaft (`schaftSichtbar`), Zweibein (`zweibeinAnteil`) und herausgenommenes Magazin (`magazinWeg`) auch in Endstellung keine fremden Teile abreißen oder schweben lassen.
   - Alle kompatiblen Attachments aus `werte\attachments.toml` über `slotAnker(...)` sauber an die Waffe andocken.

---

### Schritt (d): Pflicht-Abnahme (alle 4 Prüfungen)
Eine neue oder überarbeitete Waffe gilt erst dann als fertig, wenn **alle vier** Punkte sauber bestanden und visuell geprüft wurden:

1. **Automatischer 3D-Geometrie- & Skin-Prüfer (0 Fehler):**
   ```powershell
   .\build\release\bin\milly.exe --pruefe-waffen <kennung>
   .\build\release\bin\milly_tests.exe -sf="*test_waffen_geometrie*"
   ```
   Pflicht-Ergebnis: **0 schwebende Inseln**, **0 kritische Z-Fights**, **0 Attachment-Fehler**, **0 Haltungs-Fehler**, **0 vergessene Skin-Akzentteile**.

2. **6-Ansichten-Kontaktbogen + In-Game Handhaltung + ADS-Blick (Prüfbank):**
   ```powershell
   python werkzeuge\waffe_pruefen.py <kennung> --referenz pfad\zum\referenzbild.png
   # Zusätzlich mindestens einen Skin-/Attachment-Check (z. B. Serien-Energie + Optik):
   python werkzeuge\waffe_pruefen.py <kennung> --bau "optik=holo,kosmetik=tarn_serien_energie" --ausgabe ergebnisse\waffe_pruefen\<kennung>_skin
   ```
   Das erzeugte `pruefblatt_<kennung>.png` (alle 6 Studio-Ansichten, 1-cm-Raster, Handhaltung, ADS-Blick & ggf. Referenz-Diff) **selbst ansehen** (`read_file`) und kontrollieren:
   - Keine schwebenden Teile, keine Luftspalte, keine abgeschnittenen Kanten
   - Kimme/Korn im ADS sauber ausgerichtet (kein verdecktes Sichtfeld)
   - Handhaltung greift Griff & Vorderschaft stimmig
   - Skin-Muster läuft durchgehend ohne vergessene farbige Blöcke

3. **Waffen-Symbol aktualisieren & prüfen:**
   ```powershell
   python werkzeuge\symbole_aus_modell.py <kennung>
   ```
   Erzeugtes `assets\symbole\waffe_<kennung>.svg` und Deckungs-% im Protokoll kontrollieren.

4. **Gesamttest laufen lassen:**
   ```powershell
   .\build\release\bin\milly_tests.exe
   ```
   Im Bericht klar nennen: Maße (B×H×L cm), Teilezahl, Geometrie-Prüfergebnis, ggf. Referenz-IoU-%, geprüfte Skins/Attachments und was nicht gelaufen ist.
