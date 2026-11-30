# Fremde Dateien in Milly: Quelle und Lizenz

Jede Datei im Projekt, die nicht selbst erstellt ist, steht hier mit Quelle und Lizenz
(PLAN.md, Abschnitt 9 „Grafik & Sounds“). Stand: 23.11.2026 (M5c, Schritte 11–13: Klang-Technik, geschichtete Schüsse, Treffer-/Kill- & Welt-Klänge, Umgebung, Musik-Kandidaten, Akzente & Gegner-Funk).

Alle Sounds unten stehen unter **CC0 1.0** (Creative Commons Zero): frei nutzbar ohne
Namensnennung, auch bei Weitergabe. Lizenztext: https://creativecommons.org/publicdomain/zero/1.0/

Die Lizenz wurde am 20.11.2026 auf der jeweiligen Seite gelesen. Bei Kenney liegt sie
zusätzlich als `License.txt` im heruntergeladenen Paket.

## Sounds (`assets/sounds/`)

| Datei im Projekt | Quelle | Urheber | Lizenz | Was daran geändert wurde |
|---|---|---|---|---|
| `schuss_1.wav`, `schuss_2.wav` | „The Free Firearm Sound Library“, Datei `AR-15/D_32P.wav` (AR-15, Nahaufnahme). https://opengameart.org/content/the-free-firearm-sound-library | Ben Jaszczak und Mitwirkende, eingereicht von bart | CC0 | Zwei Einzelschüsse ausgeschnitten, ausgeblendet, von 24 Bit/96 kHz auf 16 Bit/48 kHz umgerechnet |
| `gegner_schuss_1.wav`, `gegner_schuss_2.wav` | dieselbe Bibliothek, Datei `AK-47/C_31P.wav` (AK-47, mittlere Entfernung) | wie oben | CC0 | Wie oben, zusätzlich auf Mono gemischt |
| `schrot_1.wav`, `schrot_2.wav` | dieselbe Bibliothek, Datei `Nova/O_21P.wav` (Benelli Nova, Pump-Schrotflinte, Nahaufnahme) | wie oben | CC0 | Zwei Einzelschüsse ausgeschnitten, ausgeblendet, auf 16 Bit/48 kHz umgerechnet |
| `nachladen.wav` | „Gun reload sounds“, Datei `assaultriflereload1_0.wav`. https://opengameart.org/content/gun-reload-sounds | SpringySpringo | CC0 | unverändert, nur umbenannt |
| `schuss_mp_1.wav`, `schuss_mp_2.wav` (M4) | „The Free Firearm Sound Library“, Datei `Carl Gustav M45/G_31P.wav` (9-mm-Maschinenpistole, Nahaufnahme) | wie `schuss_1.wav` | CC0 | Zwei Einzelschüsse ausgeschnitten, ausgeblendet, auf 16 Bit/48 kHz umgerechnet |
| `schuss_pistole_1.wav`, `schuss_pistole_2.wav` (M4) | dieselbe Bibliothek, Datei `Walther PPQ/X_39P.wav` (9-mm-Pistole, Nahaufnahme) | wie oben | CC0 | wie oben |
| `schuss_schrot_1.wav`, `schuss_schrot_2.wav` (M4) | dieselbe Bibliothek, Datei `Model 12/K_22P.wav` (Winchester Model 12, Pump-Schrotflinte, Nahaufnahme) | wie oben | CC0 | wie oben |
| `schuss_sniper_1.wav`, `schuss_sniper_2.wav` (Sniper-Einschub, 22.11.2026; neu geschichtet am 23.11.2026) | „The Free Firearm Sound Library“, Dateien `Tikka/W_29P.wav` und `W_24P.wav` (Tikka T3 .30-06, nah und mittel) sowie `Mosin Nagant/M_21P.wav` und `M_26P.wav` (Mosin Nagant 7,62×54, nah und mittel) | wie `schuss_1.wav` | CC0 | Zwei Schüsse je Datei hochpassgefiltert (ohne Infraschall unter 35 Hz), auf den Knall ausgerichtet, teils leicht tiefer gestimmt, mit Nachhall und einem im Code erzeugten Tiefbass-Druckstoß geschichtet, auf 16 Bit/48 kHz umgerechnet |
| `nachladen_pistole.wav` (M4) | „Gun reload sounds“, Datei `gunreload1.wav` | SpringySpringo | CC0 | unverändert, nur umbenannt |
| `schritt_1.ogg` bis `schritt_5.ogg` | „Impact Sounds“ 1.0, Dateien `footstep_concrete_000` bis `_004`. https://kenney.nl/assets/impact-sounds | Kenney (www.kenney.nl) | CC0 | unverändert, nur umbenannt |
| `einschlag_1.ogg` bis `einschlag_5.ogg` | „Impact Sounds“ 1.0, Dateien `impactMining_000` bis `_004` | Kenney | CC0 | unverändert, nur umbenannt |
| `treffer_koerper_1.ogg` bis `treffer_koerper_5.ogg` | „Impact Sounds“ 1.0, Dateien `impactSoft_medium_000` bis `_004` | Kenney | CC0 | unverändert, nur umbenannt |
| `landung_1.ogg` bis `landung_3.ogg` | „Impact Sounds“ 1.0, Dateien `impactSoft_heavy_000` bis `_002` | Kenney | CC0 | unverändert, nur umbenannt |
| `schaden_1.ogg` bis `schaden_3.ogg` | „Impact Sounds“ 1.0, Dateien `impactPunch_heavy_000` bis `_002` | Kenney | CC0 | unverändert, nur umbenannt |
| `metall_klang_1.ogg` bis `metall_klang_3.ogg` | „Impact Sounds“ 1.0, Dateien `impactMetal_light_000` bis `_002` | Kenney | CC0 | unverändert, nur umbenannt |
| `platte_bruch_1.ogg`, `platte_bruch_2.ogg` | „Impact Sounds“ 1.0, Dateien `impactPlate_heavy_000` und `_001` | Kenney | CC0 | unverändert, nur umbenannt |
| `explosion_1.wav` | „Mechanical Explosion“, Datei `mechanical_explosion.wav`. https://opengameart.org/content/mechanical-explosion | Spring Spring | CC0 | unverändert, nur umbenannt |
| `explosion_2.wav` | „Chunky Explosion“, Datei `Chunky Explosion.mp3`. https://opengameart.org/content/chunky-explosion | Joth | CC0 | von MP3 in 16-Bit-WAV umgewandelt (mit ffmpeg), nach 3,5 s abgeschnitten (danach fast still), letzte Sekunde ausgeblendet |
| `granate_abprall_1.wav` bis `granate_abprall_3.wav` | „Metal Impact Sounds“, Dateien `clink1.wav` bis `clink3.wav`. https://opengameart.org/content/metal-impact-sounds | BMacZero (Brian MacIntosh) | CC0 | unverändert, nur umbenannt |
| `helm_treffer_1.wav`, `helm_treffer_2.wav` | „Metal Impact Sounds“, Dateien `bing1.wav` und `bong1.wav` | BMacZero (Brian MacIntosh) | CC0 | unverändert, nur umbenannt |
| `messer_treffer_1.ogg`, `messer_treffer_2.ogg` | „RPG Audio“ 1.0, Dateien `knifeSlice` und `knifeSlice2`. https://kenney.nl/assets/rpg-audio | Kenney | CC0 | unverändert, nur umbenannt |
| `granate_stift.ogg` | „RPG Audio“ 1.0, Datei `metalLatch` | Kenney | CC0 | unverändert, nur umbenannt |
| `aufheben.ogg` | „RPG Audio“ 1.0, Datei `cloth1` | Kenney | CC0 | unverändert, nur umbenannt |
| `pumpe_zurueck.ogg`, `pumpe_vor.ogg` (M4) | „RPG Audio“ 1.0, Dateien `metalLatch` und `metalClick` | Kenney | CC0 | unverändert, nur umbenannt; das Spiel spielt beide nacheinander und tiefer ab (Pumpen der Schrotflinte) |
| `patrone.ogg` (M4) | „RPG Audio“ 1.0, Datei `beltHandle1` | Kenney | CC0 | unverändert, nur umbenannt (Patrone einschieben) |
| `waffe_ziehen.ogg` (M4) | „RPG Audio“ 1.0, Datei `handleSmallLeather` | Kenney | CC0 | unverändert, nur umbenannt (Waffenwechsel) |
| `platte_klett.wav` | „202 More Sound Effects“, Datei `Velcro/Velcro_01.wav` aus `MoreSounds.zip`. https://opengameart.org/content/202-more-sound-effects | OwlishMedia | CC0 | unverändert, nur umbenannt |
| `blend_knall.ogg` | „25 CC0 bang / firework SFX“, Datei `bang_06.ogg` aus `25-CC0-bang-sfx.zip`. https://opengameart.org/content/25-cc0-bang-firework-sfx | rubberduck | CC0 | unverändert, nur umbenannt |
| `schuss_1..4.wav`, `schuss_mp_1..3.wav`, `schuss_schrot_1..2.wav`, `schrot_1..2.wav`, `gegner_schuss_1..3.wav` (M5c, 23.11.2026) | „The Free Firearm Sound Library“ (Nah- und Mittel-Aufnahmen von AR-15, Carl Gustav M45, Model 12, Nova, AK-47) + Kenney „RPG Audio“ (`metalClick`, `metalLatch`) | Ben Jaszczak u. a. / Kenney | CC0 | Nach dem L115A3-Schichtverfahren hochpassgefiltert (ohne Infraschall), aus Nah-, Mittel-, Mechanik- und Druck-Schicht gemischt und auf einheitliche Lautheit gebracht (16 Bit/48 kHz) |
| `schuss_pistole_1..3.wav` (M5c; überarbeitet 26.11.2026) | „The Free Firearm Sound Library“ (`Walther PPQ/X_39P.wav`, `X_31P.wav` + Tiefmitten-Körper aus `1911/A_42P.wav`) + Kenney „RPG Audio“ (`metalClick`) | Ben Jaszczak u. a. / Kenney | CC0 | Zwei-Bus-Schichtung (kräftigerer 9-mm-Tiefmitten-Körper 150–460 Hz + knackiger Walther-PPQ-Snap & Schlitten-Klick), Hochpass 48 Hz, weicher Limiter auf ca. −1,2 dBFS (16 Bit/48 kHz Stereo) |
| `schuss_deagle_1..3.wav` (26.11.2026) | „The Free Firearm Sound Library“ (`1911/A_42P.wav` & `A_34P.wav`, `1917/B_24P.wav` & `B_16P.wav`, `Arisaka/E_25P.wav` & `E_18P.wav`, `Model 12/K_22P.wav`), OGA „25 CC0 bang / firework SFX“ (`cannon_01..03.ogg`), Kenney „RPG Audio“ (`metalLatch.ogg`) & „Impact Sounds“ (`impactMetal_heavy_000.ogg`) | Ben Jaszczak u. a. / rubberduck / Kenney | CC0 | Drei-Bus-Schichtung für .50-AE-Handkanone: straffer Sub-Bass- & 12-Gauge-/Kanonen-Druck (50–250 Hz), aggressiver .45/.30-06-Knall & schwerer Stahl-Schlitten, realistischer Donner-/Hall-Tail (1,38 s), Hochpass 34 Hz, weicher Limiter bei −0,75 dBFS (16 Bit/48 kHz Stereo) |
| `alt_schuss.wav`, `alt_schuss_mp.wav`, `alt_schuss_schrot.wav`, `alt_schuss_pistole.wav` (M5c) | dieselbe Bibliothek (je 1 alte Einzel-Nahaufnahme) | wie oben | CC0 | Referenz-Schnitt vor M5c für den Vergleich Alt vs. Neu in der Klangprobe |
| `hitmarker_1..3.wav`, `hitmarker_panzer_1..2.wav`, `kopfschuss_1..2.wav`, `kill_1..2.wav`, `kopfschuss_kill_1..2.wav`, `serie.wav`, `medaille.wav`, `level_aufstieg.wav`, `herzschlag.wav` (M5c) | Kenney „Impact Sounds“ (`impactGeneric_light`, `impactPlate_*`, `impactGlass_*`, `impactMetal_light`, `impactPunch_heavy`, `impactSoft_heavy`, `impactBell_heavy`), Kenney „RPG Audio“ (`metalClick`, `metalLatch`, `bookPlace`, `handleCoins`), OGA „Metal Impact Sounds“ (`clink1..2`, `bing1`), OGA „25 CC0 bang / firework SFX“ (`cannon_01..03`, `bang_04`) | Kenney / BMacZero / rubberduck | CC0 | Geschichtet, gefiltert, teils mit gesättigtem Druckstoß und warmem Oberton-Glanz kombiniert, auf 16 Bit/48 kHz und einheitliche Lautheit gebracht |
| `huelse_messing_1..3.wav`, `huelse_schrot_1..2.wav`, `einschlag_metall_1..3.wav`, `einschlag_holz_1..3.wav`, `querschlaeger_1..3.wav`, `kugel_zisch_1..3.wav`, `koerper_fall_1..3.wav`, `waffe_fall_1..2.wav`, `stoff_sprint_1..3.wav`, `rutschen_1..2.wav`, `menue_klick.wav`, `menue_hover.wav`, `magazin_knapp_1..2.wav`, `durchladen_1..2.wav`, `atem_ein.wav`, `atem_aus.wav` (M5c) | Kenney „Impact Sounds“ (`impactMetal_*`, `impactWood_*`, `impactPlank_*`, `impactSoft_*`, `impactGeneric_light`), Kenney „RPG Audio“ (`handleCoins*`, `dropLeather`, `cloth*`, `clothBelt*`, `metalPot*`, `beltHandle2`, `metalClick`, `metalLatch`, `drawKnife1`, `bookFlip1`), OGA „Metal Impact Sounds“ (`clink1..3`); `kugel_zisch` & `atem_*` im Code aus gefiltertem Rauschen erzeugt | Kenney / BMacZero / im Code | CC0 | Gefiltert, geschichtet, auf 16 Bit/48 kHz und einheitliche Lautheit gebracht |
| `umgebung_wind.ogg` (M5c, Schritt 13) | Im Code aus gefiltertem Stereo-Rauschen erzeugt (`werkzeuge\sounds_schritt13.py`) | Eigenwerk | CC0 | Reiner Außen-Wind ohne Musik/Melodie (55–1150 Hz, leichte Böen), nahtloser 14-s-Loop, −24 dBFS, 48 kHz OGG |
| `umgebung_industrie.ogg` (M5c, Schritt 13) | „Factory ambiance“, Datei `Factory.ogg`. https://opengameart.org/content/factory-ambiance | yd | CC0 | Gefiltert (32–1750 Hz), nahtloser 14-s-Loop (2,5-s-Überblendung), auf −24 dBFS normiert, 48 kHz OGG |
| `umgebung_halle.ogg` (M5c, Schritt 13) | „30 CC0 SFX loops“, Dateien `ambient_01.ogg` und `ambient_03.ogg` aus `sfx_loops.zip`. https://opengameart.org/content/30-cc0-sfx-loops | rubberduck | CC0 | Gemischt, Tiefpass 1100 Hz, nahtloser 12-s-Loop (2,2-s-Überblendung), auf −24 dBFS normiert, 48 kHz OGG |
| `musik_menue.ogg` (M5c, Schritt 13) | „Pondering the Cosmos“, Datei `Ruskerdax - Pondering the Cosmos_0.mp3`. https://opengameart.org/content/pondering-the-cosmos | Ruskerdax | CC0 | Seit dem 24.11.2026 fast das ganze Stück als Loop (2,1 s bis 285,2 s, 283 s lang): Dort kommt das Stück selbst wieder bei seinem ruhigen Anfang an; Naht auf den Abtastwert abgeglichen und über 2,5 s überblendet. Hochpass 28 Hz, Lautstärke wie beim früheren 78-s-Ausschnitt, 48 kHz OGG |
| `akzent_welle.ogg`, `akzent_ende.ogg` (M5c, Schritt 13) | Im Code erzeugte atmosphärische Analog-Synth-Akzente (`werkzeuge\sounds_schritt13.py`, passend zu `musik_menue.ogg`) | Eigenwerk | CC0 | Tief-Impact/Sub-Drop + warmer/düsterer Analog-Synth-Akkord mit Stereo-Hall, 48 kHz OGG |
| `gegner_funk_kontakt_1..7.wav`, `gegner_funk_granate_1..5.wav`, `gegner_funk_kampf_1..10.wav` (M5c, Schritt 13) | Eigene englische Sprachaufnahmen von Ammar (`meine_stimmen.wav`, `meine_stimmen2.wav` & `meine_stimmen3.wav`) + Funkrauschen aus „Static“ (`ScatterNoise1.mp3`, https://opengameart.org/content/static) | Ammar Nashar / xhunterko (Funkrauschen) | Eigenwerk / CC0 | Automatisch geschnitten, Taktik-Funk-Bandpass (380–3400 Hz), leichte Sättigung, Squelch-Knacken & leichte Pitch-/Helm-Variationen (`werkzeuge\stimmen_verfremden.py`) |
| `gegner_ausruestung_1..3.wav` (M5c, Schritt 13) | Kenney „RPG Audio“ 1.0 (`clothBelt`, `clothBelt2`, `cloth2`, `handleSmallLeather`, `metalClick`, `metalLatch`). https://kenney.nl/assets/rpg-audio | Kenney | CC0 | Geschichtet, Bandpass 260–5500 Hz, auf −20 dBFS normiert, 16 Bit/48 kHz Mono |
| `gegner_schmerz_1..8.wav` (M5c, Schritt 13) | Eigene Aufnahmen von Ammar (`herunterladen\eigene_stimmen\meine_stimmen.wav` & `meine_stimmen2.wav`) | Ammar Nashar | Eigenwerk | Geschnitten, natürliche Präsenz-EQ (110–6800 Hz), leichte Kompression & Pitch-Variation (`werkzeuge\stimmen_verfremden.py`) |
| `bomber_schrei_1..3.wav`, `bomber_ruf_1..3.wav` (25.11.2026) | Eigene Sprachaufnahmen des Mitentwicklers („AAAAAAAA“ und „FOR OUR LEADER“) | Mitentwickler | Eigenwerk | Aus einer Aufnahme zugeschnitten, in 3 Stimm-Varianten (heiser gebrüllt, tief brüllend, klar druckvoll) mit Schrei-Präsenz-EQ, Kompressor, Sättigung & kurzem Hof-Hall bearbeitet und auf ca. −12 dBFS (16 Bit/48 kHz Mono) normiert |
| `pyro_flamme.wav`, `pyro_tank_explosion.wav`, `phantom_teleport.wav`, `phantom_katana_ziehen.wav`, `phantom_katana_hieb.wav`, `sentry_aufbau.wav`, `sentry_ziel.wav`, `sentry_schuss.wav`, `drohne_explosion.wav`, `emp_explosion.wav` (28.11.2026, Phase-1-Bosse) | Prozedural für Milly im Code (Python/NumPy/SciPy) erzeugt – keine fremden Aufnahmen | Eigenwerk | CC0 | Selbst synthetisierte, mehrschichtige Boss-Effekte (Pyromane, Phantom, Techniker/Pionier inkl. Sentry Guns, Schutz-Drohne & EMP), Hochpass-gefiltert, weich begrenzt, 16 Bit/48 kHz Mono PCM WAV |
| `boss_juggernaut_*_1..2.wav` (6), `boss_pyro_*_1..2.wav` (6), `boss_phantom_*_1..2.wav` (6), `boss_techniker_*_1.wav` (5), `boss_vex_*_1.wav` (10) (30.11.2026, 33 Boss-Stimmen) | Eigene englische Sprachaufnahmen von Ammar (`juggernaut.wav`, `pyromane.wav`, `phantom.wav`, `techniker.wav`, `vex.wav`) + Funkrauschen aus „Static“ (`ScatterNoise1.mp3`, https://opengameart.org/content/static) | Ammar Nashar / xhunterko (Funkrauschen) | Eigenwerk / CC0 | Automatisch geschnitten, pro Boss charakteristisch verfremdet (Vollhelm-Sub-Funk, Gasmasken-Resonanz, Schatten-Dopplung + Hall, Digital-Headset-Piep, Mech-PA-Hallenlautsprecher) mit `werkzeuge\boss_stimmen_verfremden.py` (16 Bit/48 kHz Mono WAV) |

Die Rohdaten aller Pakete liegen nur lokal im Ordner `herunterladen\` (nicht in Git).
Die Skripte `werkzeuge\sounds_vorbereiten.py`, `werkzeuge\sounds_schritt13.py` und `werkzeuge\stimmen_verfremden.py` erzeugen daraus die Dateien oben.

**Im Code erzeugt (keine fremden Dateien):** Hitmarker-Ton, Kill-Ton, Headshot-Ton, leeres Klicken, Testton,
Abschuss des Granatwerfers und das Klicken beim Umschalten (M2); Luftzug bei Messer und Wurf, Pfeifton nach der
Blendgranate, Zischen der Rauchgranate, Signale zu Beginn und Ende einer Welle und das leise Signal beim Entdecken (M3);
alle 15 prozeduralen Boss-Klänge für Kommandant VEX (`VexAnkuendigung`, `VexDuesen`, `VexLandung`, `VexPhaseWechsel`,
`VexOverdrive`, `VexLaser`, `VexFackel`, `VexRaketen`, `VexStromausfallHack`, `VexSchildUeberladung`, `VexSchildBruch`,
`VexModulZerstoert`, `VexExoSprung`, `VexLeibwaechterRuf`, `VexBesiegt` in `darstellung/ton_events.cpp`, Eigenwerk / CC0, 28.11.2026).
Die Explosion war bis M2 im Code erzeugt; seit M3 kommt sie aus `explosion_1.wav` und `explosion_2.wav`.

**Aus einer Datei oben errechnet:** Der Schuss mit Schalldämpfer entsteht beim Start des Spiels aus
`schuss_1.wav` und `schuss_2.wav` (dumpfer gefiltert und gekürzt). Es gibt dafür keine eigene Datei.
Seit M4 genauso für MP5, Remington 870 und Glock 17 (aus `schuss_mp_*`, `schuss_schrot_*` und `schuss_pistole_*`),
seit dem Sniper-Einschub auch für die L115A3 (aus `schuss_sniper_*`) und für die Desert Eagle (aus `schuss_deagle_*`).

## Shader

`assets/shader/szene.fs` beruht auf dem raylib-Beispiel `shaders_shadowmap_rendering`
(zlib-Lizenz, Copyright (c) 2023-2025 TheManTheMythTheGameDev). Der Shader wurde stark verändert.

## Schrift

Seit M5d (Schritt 14, 24.11.2026) bringt das Spiel eigene Schriften mit (`assets/schriften/`), alle unter der
**SIL Open Font License 1.1** (frei nutzbar und weitergebbar, auch zusammen mit dem Spiel; der Lizenztext liegt
jeweils als `OFL_….txt` daneben). Geladen am 23.11.2026 aus dem Google-Fonts-Archiv
(https://github.com/google/fonts, Ordner `ofl/`), unverändert. **Zurzeit liegen drei Kandidaten bei; nach Ammars
Wahl bleibt nur die gewählte Familie im Projekt.**

| Dateien im Projekt | Schrift | Urheber (laut Lizenzdatei) | Lizenz | Geändert |
|---|---|---|---|---|
| `BarlowSemiCondensed-Medium.ttf`, `BarlowSemiCondensed-SemiBold.ttf`, `OFL_BarlowSemiCondensed.txt` | Barlow Semi Condensed (Ordner `ofl/barlowsemicondensed`) | The Barlow Project Authors (https://github.com/jpt/barlow), 2017 | SIL OFL 1.1 | nein |
| `Rajdhani-Medium.ttf`, `Rajdhani-Bold.ttf`, `OFL_Rajdhani.txt` | Rajdhani (Ordner `ofl/rajdhani`) | Indian Type Foundry, 2014 | SIL OFL 1.1 | nein |
| `ChakraPetch-Medium.ttf`, `ChakraPetch-SemiBold.ttf`, `OFL_ChakraPetch.txt` | Chakra Petch (Ordner `ofl/chakrapetch`) | The Chakra Petch Project Authors (https://github.com/m4rc1e/Chakra-Petch), 2018 | SIL OFL 1.1 | nein |

Fehlt die mitgelieferte Datei, lädt das Spiel ersatzweise die Windows-Schrift „Segoe UI“ vom PC des Spielers
(`C:\Windows\Fonts`); fehlt auch sie, die eingebaute Schrift von raylib.

## Symbole

Alle Symbole in `assets/symbole/` (SVG-Dateien, seit M5d, Schritt 16, 24.11.2026; ergänzt am 28.11.2026 um die 3 Phase-1-Boss-Symbole `gegner_pyromane.svg`, `gegner_phantom.svg`, `gegner_techniker.svg`, das Phase-2-Endboss-Symbol `gegner_vex.svg` sowie am 29.11.2026 um das Perk-Symbol `perk_sanitaeter.svg` und die 8 Symbole der neuen Feld-Ausrüstungen & Killserien `feld_sanitaeter.svg`, `feld_spezialmagazin.svg`, `feld_adrenalin.svg`, `streak_stoerimpuls.svg`, `streak_sentry.svg`, `streak_drohnen.svg`, `streak_napalm.svg`, `streak_juggernaut.svg`) sind für Milly selbst gezeichnet (Eigenwerk / CC0).
Es stammt keines aus dem Internet oder aus einem Symbol-Paket; sie brauchen deshalb keine fremde Lizenz.

## Profilbilder

Die farbigen Profilbilder in `assets/profil/` (SVG-Dateien, Spieler-Profil, 30.11.2026: `bild_milly.svg`,
`bild_kampfbaer.svg`, `bild_kommandant.svg`, `bild_blutmond.svg`) sind für Milly selbst gezeichnet (Eigenwerk / CC0).
Alle übrigen Profilbilder und die Banner erzeugt das Spiel aus den Symbolen und den Tarnmustern.
Die 12 Accessoire-Symbole `assets/symbole/profil_*.svg` (30.11.2026) sind ebenfalls selbst gezeichnet (Eigenwerk / CC0).

## Bibliotheken

**nanosvg** (liest die Symbol-Dateien und malt sie aus, seit M5d, Schritt 16): zwei Kopfdateien (`nanosvg.h`,
`nanosvgrast.h`), beim Bauen geladen von https://github.com/memononen/nanosvg (Commit `239e102`). Autor: Mikko Mononen.
Lizenz: zlib. Von Ammar am 24.11.2026 als neue Bibliothek freigegeben.


**stb_vorbis** (liest OGG-Dateien): steckt als Datei `extras/stb_vorbis.c` im miniaudio-Paket und wird von dort
mit eingebaut. Autor: Sean Barrett. Lizenz: Public Domain oder MIT. Es ist keine zusätzliche Bibliothek, die
eigens geladen wird, aber ein eigener Baustein, der nicht einzeln im Baukasten von PLAN.md steht.

**ma_reverb_node / verblib** (Raum-Hall, M5c, Schritt 11): steckt als `extras/nodes/ma_reverb_node/` direkt im
miniaudio-Paket und wird von dort mit eingebaut (basiert auf Freeverb). Autor: Philip Bennefall. Lizenz: MIT-0 oder Public Domain. Keine zusätzliche externe Bibliothek.

Die Bibliotheken (raylib, miniaudio, Dear ImGui, rlImGui, Jolt Physics, toml++, doctest)
werden beim Bauen geladen und liegen nicht im Projekt. Ihre Lizenzen stehen in PLAN.md, Anhang B.
