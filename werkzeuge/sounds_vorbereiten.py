"""Bereitet die heruntergeladenen Sound-Pakete für das Spiel auf (Stand M5c, Schritt 12).

Quelle sind die Rohdaten im Ordner `herunterladen\\` (nicht in Git). Das Ergebnis
landet in `assets\\sounds\\`. Herkunft und Lizenz jeder Datei stehen in
`assets\\LIZENZEN.md`.

Was das Skript tut:
  * Schüsse (M5c): Alle Waffen werden nach dem L115A3-Schichtverfahren aus
    Nah- und Mittel-Aufnahmen (ohne Infraschall unter 35 Hz), feiner Mechanik,
    straffem Druckstoß und Nachhall geschichtet und auf einheitliche aktive
    Lautheit gebracht. Zusätzlich entsteht je eine `alt_schuss_*.wav`-Referenz
    (alte Einzelaufnahme) für die Klangprobe im Spiel (Alt vs. Neu).
  * Treffer & Kills („Dopamin“, M5c): Hitmarker, Panzerung, Kopfschuss, Kill,
    Kopfschuss-Kill, Serien, Medaille, Levelaufstieg und Herzschlag entstehen
    geschichtet aus echten CC0-Geräuschen statt reiner Sinus-Töne.
  * Neue Kampf- und Weltklänge (M5c): Hülsen (Messing & Schrot), Einschläge je
    Untergrund (Beton, Metall, Holz), Querschläger, Kugel-Zischen, fallende
    Körper & Waffen, Stoffrascheln, Rutschen, Menü-Klicks, Durchladen, Atmen,
    Magazin-knapp-Klick.
  * Explosion 2: Aus MP3 über ffmpeg in 16-Bit-WAV umgewandelt.

Aufruf (vom Projektordner aus):  python werkzeuge\\sounds_vorbereiten.py
Braucht Python 3, numpy und ffmpeg im Suchpfad.
"""
import argparse
import shutil
import subprocess
import sys
import wave
from pathlib import Path

import numpy as np

WURZEL = Path(__file__).resolve().parent.parent
ROH = WURZEL / "herunterladen"
ZIEL = WURZEL / "assets" / "sounds"
WAFFEN = ROH / "oga_firearm" / "inhalt" / "Prepared SFX Library"
KENNEY = ROH / "kenney_impact" / "inhalt" / "Audio"
NACHLADEN = ROH / "oga_reload"
EXPLOSION_MECHANISCH = ROH / "oga_mechanical_explosion"
EXPLOSION_DICK = ROH / "oga_chunky_explosion"
KENNEY_RPG = ROH / "kenney_rpg_audio" / "inhalt" / "Audio"
METALL = ROH / "oga_metal_impact"
HAUSHALT = ROH / "oga_202_more" / "inhalt"
KNALL = ROH / "oga_bang" / "inhalt"


def setze_roh_ordner(pfad):
    """Setzt den Rohdaten-Ordner (Standard: herunterladen/ im Projektordner)."""
    global ROH, WAFFEN, KENNEY, NACHLADEN, EXPLOSION_MECHANISCH, EXPLOSION_DICK, KENNEY_RPG, METALL, HAUSHALT, KNALL
    ROH = Path(pfad)
    WAFFEN = ROH / "oga_firearm" / "inhalt" / "Prepared SFX Library"
    KENNEY = ROH / "kenney_impact" / "inhalt" / "Audio"
    NACHLADEN = ROH / "oga_reload"
    EXPLOSION_MECHANISCH = ROH / "oga_mechanical_explosion"
    EXPLOSION_DICK = ROH / "oga_chunky_explosion"
    KENNEY_RPG = ROH / "kenney_rpg_audio" / "inhalt" / "Audio"
    METALL = ROH / "oga_metal_impact"
    HAUSHALT = ROH / "oga_202_more" / "inhalt"
    KNALL = ROH / "oga_bang" / "inhalt"

ZIEL_RATE = 48000
MP3_RATE = 44100


def lies_wav(datei):
    """Liest eine WAV-Datei (16 oder 24 Bit) als Zahlen von -1 bis 1, Form (Samples, Kanäle)."""
    with wave.open(str(datei), "rb") as w:
        kanaele, breite, rate, anzahl = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        roh = w.readframes(anzahl)
    if breite == 2:
        daten = np.frombuffer(roh, dtype="<i2").astype(np.float64) / 32768.0
    elif breite == 3:
        b = np.frombuffer(roh, dtype=np.uint8).reshape(-1, 3).astype(np.int32)
        werte = b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16)
        werte = np.where(werte >= 1 << 23, werte - (1 << 24), werte)
        daten = werte.astype(np.float64) / float(1 << 23)
    else:
        raise ValueError(f"{datei}: {breite * 8} Bit wird nicht unterstützt")
    return daten.reshape(-1, kanaele), rate


def lies_audio(datei, ffmpeg, mono=False):
    """Liest WAV oder OGG als 48 kHz Float-Array, Form (Samples, Kanäle)."""
    if datei.suffix.lower() == ".wav":
        daten, rate = lies_wav(datei)
        if rate == 2 * ZIEL_RATE:
            daten = halbiere_rate(daten)
        elif rate != ZIEL_RATE:
            if ffmpeg is None:
                raise RuntimeError(f"{datei}: Rate {rate} Hz braucht ffmpeg")
            daten = lies_ffmpeg(datei, ffmpeg, 1 if mono else 2)
        if mono and daten.shape[1] > 1:
            daten = daten.mean(axis=1, keepdims=True)
        elif not mono and daten.shape[1] == 1:
            daten = np.repeat(daten, 2, axis=1)
        return daten
    if ffmpeg is None:
        raise RuntimeError(f"{datei}: OGG-Verarbeitung braucht ffmpeg")
    return lies_ffmpeg(datei, ffmpeg, 1 if mono else 2)


def lies_ffmpeg(datei, ffmpeg, kanaele=2, rate=ZIEL_RATE):
    """Dekodiert beliebige Audio-Dateien über ffmpeg zu Float64 [-1, 1]."""
    if not datei.exists():
        raise FileNotFoundError(datei)
    befehl = [
        ffmpeg, "-nostdin", "-v", "error", "-i", str(datei),
        "-f", "s16le", "-ac", str(kanaele), "-ar", str(rate), "-",
    ]
    roh = subprocess.run(befehl, capture_output=True, check=True).stdout
    daten = np.frombuffer(roh, dtype="<i2").astype(np.float64) / 32768.0
    return daten.reshape(-1, kanaele)


def schreibe_wav(datei, daten, rate=ZIEL_RATE):
    """Schreibt Zahlen von -1 bis 1 als 16-Bit-WAV."""
    if daten.ndim == 1:
        daten = daten[:, None]
    daten = np.clip(daten, -1.0, 1.0)
    ganz = np.round(daten * 32767.0).astype("<i2")
    with wave.open(str(datei), "wb") as w:
        w.setnchannels(daten.shape[1])
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(ganz.tobytes())


def halbiere_rate(daten):
    """96 kHz -> 48 kHz: erst glätten (Tiefpass), dann jedes zweite Sample nehmen."""
    kern = np.array([-0.012, 0.0, 0.074, 0.0, -0.188, 0.0, 0.626, 1.0, 0.626, 0.0, -0.188, 0.0, 0.074, 0.0, -0.012])
    kern = kern / kern.sum()
    geglaettet = np.stack([np.convolve(daten[:, k], kern, mode="same") for k in range(daten.shape[1])], axis=1)
    return geglaettet[::2]


def finde_schuesse(daten, rate):
    """Liefert die Start-Samples aller Schüsse (laute Stellen mit Pause davor)."""
    betrag = np.abs(daten).max(axis=1)
    fenster = rate // 200  # 5 ms
    huelle = betrag[: len(betrag) // fenster * fenster].reshape(-1, fenster).max(axis=1)
    schwelle = 0.30 * huelle.max()
    starts, letzter_lauter = [], -10**9
    for i, wert in enumerate(huelle):
        if wert > schwelle:
            if i - letzter_lauter > int(0.6 * 200):  # mindestens 0,6 s Ruhe davor
                starts.append(i * fenster)
            letzter_lauter = i
    return starts


def schneide_schuss(daten, rate, start, dauer, mono, lautheit):
    """Alter einfacher Schnitt (nur noch für Alt-Vergleich in der Klangprobe)."""
    anfang = max(start - int(0.004 * rate), 0)
    stueck = daten[anfang : anfang + int(dauer * rate)].copy()
    if rate == 2 * ZIEL_RATE:
        stueck = halbiere_rate(stueck)
    elif rate != ZIEL_RATE:
        raise ValueError(f"unerwartete Abtastrate {rate}")
    if mono:
        stueck = stueck.mean(axis=1, keepdims=True)
    n = len(stueck)
    ein = min(int(0.001 * ZIEL_RATE), n)
    stueck[:ein] *= np.linspace(0.0, 1.0, ein)[:, None]
    aus = int(0.4 * n)
    stueck[n - aus :] *= (np.linspace(1.0, 0.0, aus) ** 2)[:, None]
    spitze = np.abs(stueck).max()
    if spitze > 0:
        stueck *= lautheit / spitze
    return stueck


def hochpass(daten, rate, grenze):
    """Zweistufiger kausaler Hochpass (12 dB/Oktave) ohne Vor-Einschwingen."""
    rc = 1.0 / (2.0 * np.pi * grenze)
    dt = 1.0 / rate
    a = rc / (rc + dt)
    aus = daten.copy()
    for _ in range(2):
        dx = np.empty_like(aus)
        dx[0] = aus[0]
        dx[1:] = aus[1:] - aus[:-1]
        y = np.zeros_like(aus)
        vor = np.zeros(aus.shape[1])
        for i in range(len(aus)):
            vor = a * (vor + dx[i])
            y[i] = vor
        aus = y
    return aus


def tiefpass(daten, rate, grenze):
    """Zweistufiger kausaler Tiefpass (12 dB/Oktave)."""
    rc = 1.0 / (2.0 * np.pi * grenze)
    dt = 1.0 / rate
    a = dt / (rc + dt)
    aus = daten.copy()
    for _ in range(2):
        y = np.zeros_like(aus)
        vor = np.zeros(aus.shape[1])
        for i in range(len(aus)):
            vor = vor + a * (aus[i] - vor)
            y[i] = vor
        aus = y
    return aus


def bandpass(daten, rate, tief_hz, hoch_hz):
    return tiefpass(hochpass(daten, rate, tief_hz), rate, hoch_hz)


def tonhoehe(daten, faktor):
    """Ändert die Tonhöhe durch lineares Umrechnen (< 1 = tiefer, > 1 = höher)."""
    n_neu = max(1, int(len(daten) / faktor))
    t_alt = np.arange(len(daten))
    t_neu = np.arange(n_neu) * faktor
    return np.stack([np.interp(t_neu, t_alt, daten[:, k]) for k in range(daten.shape[1])], axis=1)


def lege_auf(ziel, quelle, versatz_s=0.0, faktor=1.0):
    """Mischt `quelle` ab `versatz_s` Sekunden in `ziel` ein."""
    s = int(round(versatz_s * ZIEL_RATE))
    if s >= len(ziel):
        return
    q = quelle
    if q.shape[1] != ziel.shape[1]:
        if q.shape[1] == 1 and ziel.shape[1] == 2:
            q = np.repeat(q, 2, axis=1)
        elif q.shape[1] == 2 and ziel.shape[1] == 1:
            q = q.mean(axis=1, keepdims=True)
    if s < 0:
        q = q[-s:]
        s = 0
    laenge = min(len(ziel) - s, len(q))
    if laenge > 0:
        ziel[s : s + laenge] += faktor * q[:laenge]


def blende(daten, ein_s=0.001, aus_s=0.03):
    """Weiches Ein- und Ausblenden gegen Knacken."""
    n = len(daten)
    ein = min(int(ein_s * ZIEL_RATE), n)
    if ein > 1:
        daten[:ein] *= np.linspace(0.0, 1.0, ein)[:, None]
    aus = min(int(aus_s * ZIEL_RATE), n)
    if aus > 1:
        daten[n - aus :] *= (np.linspace(1.0, 0.0, aus) ** 2)[:, None]
    return daten


def normalisiere_lautheit(daten, ziel_rms_db, max_spitze=0.94):
    """Bringt den aktiven Kernbereich auf einheitliche Lautheit (dBFS RMS) ohne Übersteuerung."""
    betrag = np.abs(daten).max(axis=1)
    spitze = float(betrag.max())
    if spitze < 1e-6:
        return daten
    aktiv = daten[betrag > 0.05 * spitze]
    rms = float(np.sqrt(np.mean(aktiv ** 2))) if len(aktiv) > 0 else float(np.sqrt(np.mean(daten ** 2)))
    if rms < 1e-6:
        return daten
    ziel_rms = 10.0 ** (ziel_rms_db / 20.0)
    faktor = ziel_rms / rms
    aus = daten * faktor
    if np.abs(aus).max() > max_spitze:
        aus = max_spitze * np.tanh(aus / max_spitze)
        sp = float(np.abs(aus).max())
        if sp > max_spitze:
            aus *= max_spitze / sp
    return aus


def trimme_start(daten, schwelle=0.06, vorlauf_s=0.001):
    """Schneidet Stille am Anfang ab, damit Transienten exakt sitzen."""
    betrag = np.abs(daten).max(axis=1)
    sp = float(betrag.max())
    if sp < 1e-6:
        return daten
    idx = int(np.argmax(betrag > schwelle * sp))
    anfang = max(idx - int(vorlauf_s * ZIEL_RATE), 0)
    return daten[anfang:].copy()


def schneide_ausgerichtet(quelle, nummer, dauer):
    """Schneidet einen Schuss hochpassgefiltert und auf den genauen Knall-Beginn ausgerichtet aus."""
    daten, rate = lies_wav(quelle)
    starts = finde_schuesse(daten, rate)
    if nummer >= len(starts):
        nummer = nummer % len(starts)
    s = starts[nummer]
    vor = max(s - int(0.05 * rate), 0)
    nach = min(s + int((dauer + 0.12) * rate), len(daten))
    stueck = daten[vor:nach]
    if rate == 2 * ZIEL_RATE:
        stueck = halbiere_rate(stueck)
    elif rate != ZIEL_RATE:
        raise ValueError(f"unerwartete Abtastrate {rate}")
    stueck = hochpass(stueck, ZIEL_RATE, 35.0)
    anfang_fenster = np.abs(stueck[: int(0.12 * ZIEL_RATE)]).max(axis=1)
    knall = int(np.argmax(anfang_fenster > 0.20 * anfang_fenster.max()))
    anfang = max(knall - int(0.003 * ZIEL_RATE), 0)
    n = int(dauer * ZIEL_RATE)
    erg = np.zeros((n, 2))
    verfuegbar = min(n, len(stueck) - anfang)
    erg[:verfuegbar] = stueck[anfang : anfang + verfuegbar]
    spitze = np.abs(erg).max()
    if spitze > 0:
        erg /= spitze
    return erg


def druckstoss(n, f_start, f_ende, abkling_f, abkling_amp, staerke, start_s=0.002):
    """Straffer Tiefbass-Druckstoß (ohne Infraschall-Matsch)."""
    t = np.arange(n) / ZIEL_RATE
    ts = np.maximum(t - start_s, 0.0)
    phase = 2.0 * np.pi * (f_ende * ts + (f_start - f_ende) * (1.0 - np.exp(-ts * abkling_f)) / abkling_f)
    huelle = np.where(t >= start_s, np.minimum((t - start_s) / 0.0018, 1.0) * np.exp(-ts * abkling_amp), 0.0)
    welle = staerke * huelle * np.sin(phase)
    return np.stack([welle, welle], axis=1)


def bereite_geschichtete_waffe(
    zielname, nah_pfad, mit_pfad, paare, dauer, mech,
    f_start, f_ende, druck_amp, druck_abkling,
    nah_gew=1.0, mit_gew=0.85, mech_gew=0.14, mech_pitch=1.35,
    extra_pfad=None, extra_gew=0.0, extra_pitch=0.94,
    stereo_refl=0.14, mono=False, ziel_rms_db=-10.5, hp_hz=35.0,
):
    """Schichtet Nah-, Mittel-, Mechanik- und Druck-Ebene für volle, satte Waffenschüsse."""
    n = int(dauer * ZIEL_RATE)
    dateien = []
    for idx, (i_nah, i_mit) in enumerate(paare):
        nah = schneide_ausgerichtet(nah_pfad, i_nah, dauer)
        mit = schneide_ausgerichtet(mit_pfad, i_mit, dauer)
        # Feine Variation pro Variante, damit Dauerfeuer lebendig klingt
        v_pitch = 1.0 + ((idx % 3) - 1) * 0.012
        nah_v = tonhoehe(nah, v_pitch)
        mit_v = tonhoehe(mit, 1.0 - ((idx % 2) * 0.015))

        mix = np.zeros((n, 2))
        lege_auf(mix, nah_v, 0.0, nah_gew)
        lege_auf(mix, mit_v, 0.004, mit_gew)
        if extra_pfad is not None and extra_gew > 0.0:
            ex = tonhoehe(schneide_ausgerichtet(extra_pfad, idx, dauer), extra_pitch)
            lege_auf(mix, ex, 0.002, extra_gew)
        if mech is not None and mech_gew > 0.0:
            m = hochpass(tonhoehe(mech, mech_pitch * (1.0 + 0.03 * (idx % 2))), ZIEL_RATE, 1500.0)
            m = m[: min(len(m), int(0.055 * ZIEL_RATE))]
            lege_auf(mix, m, 0.003, mech_gew)
        if druck_amp > 0.0:
            mix += druckstoss(n, f_start, f_ende, 32.0, druck_abkling, druck_amp)
        if stereo_refl > 0.0 and not mono:
            d_l, d_r = int(0.024 * ZIEL_RATE), int(0.035 * ZIEL_RATE)
            mix[d_l:, 0] += stereo_refl * mit[: n - d_l, 1]
            mix[d_r:, 1] += stereo_refl * mit[: n - d_r, 0]

        mix = hochpass(mix, ZIEL_RATE, hp_hz)
        if mono:
            mix = mix.mean(axis=1, keepdims=True)
        mix = np.tanh(1.38 * mix)
        blende(mix, 0.0008, min(0.28, dauer * 0.35))
        mix = normalisiere_lautheit(mix, ziel_rms_db, 0.95)
        ziel = ZIEL / f"{zielname}_{idx + 1}.wav"
        schreibe_wav(ziel, mix, ZIEL_RATE)
        dateien.append(ziel.name)
    print(f"  {zielname} (geschichtet) -> {', '.join(dateien)}")


def begrenze_weich(daten, max_spitze=0.917):
    """Transparenter Soft-Clipper / Limiter ohne hartes Clipping (linear bis 72 % der Decke)."""
    schwelle = 0.72 * max_spitze
    betrag = np.abs(daten)
    ueber = np.maximum(betrag - schwelle, 0.0)
    reserve = max_spitze - schwelle
    neu = np.where(betrag <= schwelle, betrag, schwelle + reserve * np.tanh(ueber / reserve))
    aus = np.sign(daten) * neu
    sp = float(np.abs(aus).max())
    if sp > max_spitze:
        aus *= max_spitze / sp
    return aus


def bereite_deagle_schuesse(ffmpeg, zielname="schuss_deagle"):
    """Wuchtige .50-AE-Handkanone (Desert Eagle): Sub-Bass-Druck, scharfer Knall, schwerer Stahl-Schlitten & Donner-Tail."""
    dauer = 1.38
    n = int(dauer * ZIEL_RATE)
    mech_riegel = trimme_start(lies_audio(KENNEY_RPG / "metalLatch.ogg", ffmpeg, mono=False))
    met_heavy = trimme_start(lies_audio(KENNEY / "impactMetal_heavy_000.ogg", ffmpeg, mono=False))
    kanonen = [trimme_start(lies_audio(KNALL / f"cannon_0{i + 1}.ogg", ffmpeg, mono=False)) for i in range(3)]
    dateien = []

    for idx in range(3):
        p45_nah = schneide_ausgerichtet(WAFFEN / "1911" / "A_42P.wav", idx % 2, dauer)
        p45_mit = schneide_ausgerichtet(WAFFEN / "1911" / "A_34P.wav", (idx + 1) % 2, dauer)
        r30_nah = schneide_ausgerichtet(WAFFEN / "1917" / "B_24P.wav", idx % 2, dauer)
        r30_mit = schneide_ausgerichtet(WAFFEN / "1917" / "B_16P.wav", idx % 2, dauer)
        ari_nah = schneide_ausgerichtet(WAFFEN / "Arisaka" / "E_25P.wav", idx % 2, dauer)
        ari_mit = schneide_ausgerichtet(WAFFEN / "Arisaka" / "E_18P.wav", (idx + 1) % 2, dauer)
        sg_nah = schneide_ausgerichtet(WAFFEN / "Model 12" / "K_22P.wav", idx % 2, dauer)
        vp = 1.0 + ((idx % 3) - 1) * 0.014

        # Bus A: Massiver .50-AE-Tiefbass- & Brustdruck (45–250 Hz, straff kontrolliert)
        bus_tief = np.zeros((n, 2))
        bus_tief += druckstoss(n, 148.0 * vp, 48.0, 26.0, 14.5, 0.72, start_s=0.0015)
        sg_tief = bandpass(tonhoehe(sg_nah, 0.89 * vp)[:n], ZIEL_RATE, 48.0, 250.0)
        kan_tief = bandpass(tonhoehe(kanonen[idx % 3], 0.88 * vp), ZIEL_RATE, 45.0, 210.0)
        lege_auf(bus_tief, sg_tief * np.exp(-np.arange(len(sg_tief)) / ZIEL_RATE * 8.5)[:, None], 0.0, 0.90)
        lege_auf(bus_tief, kan_tief * np.exp(-np.arange(len(kan_tief)) / ZIEL_RATE * 12.0)[:, None], 0.002, 0.44)
        bus_tief = np.tanh(1.42 * hochpass(bus_tief, ZIEL_RATE, 35.0))

        # Bus B: Explosiver Handkanonen-Körper, scharfer Mündungs-Crack & schwerer Stahl-Schlitten
        bus_knall = np.zeros((n, 2))
        lege_auf(bus_knall, hochpass(tonhoehe(p45_nah, 0.86 * vp)[:n], ZIEL_RATE, 120.0), 0.0, 1.45)
        lege_auf(bus_knall, hochpass(tonhoehe(r30_nah, 0.90 * vp)[:n], ZIEL_RATE, 110.0), 0.0, 1.15)
        lege_auf(bus_knall, hochpass(tonhoehe(ari_nah, 0.98 * vp)[:n], ZIEL_RATE, 380.0), 0.0, 1.10)
        snap1 = bandpass(tonhoehe(p45_nah, 1.04 * vp)[:n], ZIEL_RATE, 2000.0, 11000.0)
        snap2 = bandpass(tonhoehe(ari_nah, 1.06 * vp)[:n], ZIEL_RATE, 2400.0, 11000.0)
        lege_auf(bus_knall, snap1 * np.exp(-np.arange(len(snap1)) / ZIEL_RATE * 36.0)[:, None], 0.0, 1.45)
        lege_auf(bus_knall, snap2 * np.exp(-np.arange(len(snap2)) / ZIEL_RATE * 40.0)[:, None], 0.0, 1.10)
        m1 = bandpass(tonhoehe(mech_riegel, 0.98 * vp), ZIEL_RATE, 1100.0, 8200.0)[: int(0.065 * ZIEL_RATE)]
        m2 = bandpass(tonhoehe(met_heavy, 1.22 * vp), ZIEL_RATE, 1500.0, 9000.0)[: int(0.070 * ZIEL_RATE)]
        lege_auf(bus_knall, m1, 0.002, 0.40)
        lege_auf(bus_knall, m2, 0.007, 0.28)
        bus_knall = np.tanh(1.42 * bus_knall)

        # Bus C: Realistischer, ausklingender Donner-/Hall-Tail (Stereo-Erstreflexionen)
        bus_tail = np.zeros((n, 2))
        t_r30 = tonhoehe(r30_mit, 0.89 * vp)[:n]
        t_ari = tonhoehe(ari_mit, 0.93 * vp)[:n]
        t_p45 = tonhoehe(p45_mit, 0.86 * vp)[:n]
        lege_auf(bus_tail, t_r30, 0.005, 1.02)
        lege_auf(bus_tail, t_ari, 0.011, 0.85)
        lege_auf(bus_tail, t_p45, 0.004, 0.55)
        d_l, d_r = int(0.028 * ZIEL_RATE), int(0.043 * ZIEL_RATE)
        bus_tail[d_l:, 0] += 0.34 * t_r30[: n - d_l, 1]
        bus_tail[d_r:, 1] += 0.34 * t_r30[: n - d_r, 0]
        d_l2, d_r2 = int(0.072 * ZIEL_RATE), int(0.094 * ZIEL_RATE)
        tail_dunkel = tiefpass(t_ari, ZIEL_RATE, 1900.0)
        bus_tail[d_l2:, 0] += 0.24 * tail_dunkel[: n - d_l2, 0]
        bus_tail[d_r2:, 1] += 0.24 * tail_dunkel[: n - d_r2, 1]
        bus_tail = hochpass(bus_tail, ZIEL_RATE, 45.0)

        mix = 0.78 * bus_tief + 1.08 * bus_knall + 0.78 * bus_tail
        mix = hochpass(mix, ZIEL_RATE, 34.0)
        blende(mix, 0.0006, 0.36)
        # Weicher Limiter bei -0,75 dBFS (~0,917) -> kein Clipping, voller Punch
        mix = begrenze_weich(mix * 1.25, max_spitze=0.917)

        ziel = ZIEL / f"{zielname}_{idx + 1}.wav"
        schreibe_wav(ziel, mix, ZIEL_RATE)
        dateien.append(ziel.name)
    print(f"  {zielname} (.50 AE geschichtet) -> {', '.join(dateien)}")


def bereite_glock_schuesse(mech_klick, zielname="schuss_pistole"):
    """Kräftiger, trockener 9-mm-Schuss (Glock 17): präsenter Tiefmitten-Körper + knackiger Snap, klar unterhalb der Deagle."""
    dauer = 0.68
    n = int(dauer * ZIEL_RATE)
    paare = [(0, 0), (1, 1), (2, 0)]
    dateien = []

    for idx, (i_nah, i_mit) in enumerate(paare):
        ppq_nah = schneide_ausgerichtet(WAFFEN / "Walther PPQ" / "X_39P.wav", i_nah, dauer)
        ppq_mit = schneide_ausgerichtet(WAFFEN / "Walther PPQ" / "X_31P.wav", i_mit, dauer)
        p45_nah = schneide_ausgerichtet(WAFFEN / "1911" / "A_42P.wav", idx % 2, dauer)

        vp = 1.0 + ((idx % 3) - 1) * 0.012
        nah_v = tonhoehe(ppq_nah, vp)[:n]
        mit_v = tonhoehe(ppq_mit, 1.0 - (idx % 2) * 0.015)[:n]

        # Bus A: Straffer 9-mm-Tiefmitten-Körper (150–460 Hz), spürbar voller ohne Bass-Wummern
        bus_koerper = np.zeros((n, 2))
        koerper45 = bandpass(tonhoehe(p45_nah, 1.05 * vp)[:n], ZIEL_RATE, 150.0, 460.0)
        lege_auf(bus_koerper, koerper45 * np.exp(-np.arange(len(koerper45)) / ZIEL_RATE * 15.5)[:, None], 0.0, 0.85)
        bus_koerper += druckstoss(n, 240.0 * vp, 96.0, 38.0, 31.0, 0.34, start_s=0.0012)
        bus_koerper = np.tanh(1.28 * hochpass(bus_koerper, ZIEL_RATE, 56.0))

        # Bus B: Authentischer 9-mm-Snap (Walther PPQ) + präziser Schlitten-Klick + kompakter Nachklang
        bus_snap = np.zeros((n, 2))
        lege_auf(bus_snap, nah_v, 0.0, 1.26)
        lege_auf(bus_snap, mit_v, 0.0035, 0.92)
        snap9 = bandpass(nah_v, ZIEL_RATE, 2000.0, 9600.0)
        lege_auf(bus_snap, snap9 * np.exp(-np.arange(len(snap9)) / ZIEL_RATE * 54.0)[:, None], 0.0, 0.55)
        m = hochpass(tonhoehe(mech_klick, 1.56 * (1.0 + 0.03 * (idx % 2))), ZIEL_RATE, 1500.0)[: int(0.050 * ZIEL_RATE)]
        lege_auf(bus_snap, m, 0.0025, 0.24)
        d_l, d_r = int(0.022 * ZIEL_RATE), int(0.032 * ZIEL_RATE)
        bus_snap[d_l:, 0] += 0.12 * mit_v[: n - d_l, 1]
        bus_snap[d_r:, 1] += 0.12 * mit_v[: n - d_r, 0]

        mix = 0.70 * bus_koerper + 1.00 * bus_snap
        mix = hochpass(mix, ZIEL_RATE, 48.0)
        mix = np.tanh(1.44 * mix)
        blende(mix, 0.0006, 0.22)
        # Weicher Limiter bei -1,16 dBFS (~0,875) -> sauberer Headroom, kein Clipping
        mix = begrenze_weich(mix * 1.16, max_spitze=0.875)

        ziel = ZIEL / f"{zielname}_{idx + 1}.wav"
        schreibe_wav(ziel, mix, ZIEL_RATE)
        dateien.append(ziel.name)
    print(f"  {zielname} (9mm geschichtet) -> {', '.join(dateien)}")


def bereite_sniper_schuesse(zielname, dauer, lautheit, erwartet):
    """Bestätigter wuchtiger Großkaliber-Schuss der L115A3 (von Ammar am 23.11.2026 bestätigt)."""
    tikka_nah_pfad = WAFFEN / "Tikka" / "W_29P.wav"
    tikka_mit_pfad = WAFFEN / "Tikka" / "W_24P.wav"
    mosin_nah_pfad = WAFFEN / "Mosin Nagant" / "M_21P.wav"
    mosin_mit_pfad = WAFFEN / "Mosin Nagant" / "M_26P.wav"
    n = int(dauer * ZIEL_RATE)
    t = np.arange(n) / ZIEL_RATE
    dateien = []
    for idx in range(erwartet):
        tikka_nah = schneide_ausgerichtet(tikka_nah_pfad, idx, dauer)
        tikka_mit = schneide_ausgerichtet(tikka_mit_pfad, idx, dauer)
        mosin_nah = schneide_ausgerichtet(mosin_nah_pfad, idx, dauer)
        mosin_mit = schneide_ausgerichtet(mosin_mit_pfad, idx, dauer)

        koerper = 1.05 * tonhoehe(mosin_nah, 0.86)[:n] + 0.65 * tonhoehe(tikka_nah, 0.92)[:n]
        knall = 1.00 * mosin_mit[:n]
        hall_tief = tonhoehe(tikka_mit, 0.90)[:n]
        hall = np.zeros((n, 2))
        d0 = int(0.008 * ZIEL_RATE)
        hall[d0:] += 0.92 * hall_tief[: n - d0]
        d_l, d_r = int(0.036 * ZIEL_RATE), int(0.051 * ZIEL_RATE)
        hall[d_l:, 0] += 0.24 * hall_tief[: n - d_l, 1]
        hall[d_r:, 1] += 0.24 * hall_tief[: n - d_r, 0]
        ts = np.maximum(t - 0.003, 0.0)
        phase = 2.0 * np.pi * (46.0 * ts + (115.0 - 46.0) * (1.0 - np.exp(-ts * 28.0)) / 28.0)
        huelle = np.where(t >= 0.003, np.minimum((t - 0.003) / 0.002, 1.0) * np.exp(-ts * 17.0), 0.0)
        druck = 0.30 * huelle * np.sin(phase)
        tief = np.stack([druck, druck], axis=1)

        mischung = hochpass(koerper + knall + hall + tief, ZIEL_RATE, 32.0)
        mischung = np.tanh(1.50 * mischung)
        blende(mischung, 0.001, 0.45)
        spitze = np.abs(mischung).max()
        if spitze > 0:
            mischung *= lautheit / spitze

        ziel = ZIEL / f"{zielname}_{idx + 1}.wav"
        schreibe_wav(ziel, mischung, ZIEL_RATE)
        dateien.append(ziel.name)
    print(f"  Tikka + Mosin Nagant (geschichtet) -> {', '.join(dateien)}")


def bereite_alt_referenz(quelle, zielname, dauer, mono, lautheit):
    """Schreibt genau 1 alte Einzel-Aufnahme für den Alt-vs.-Neu-Vergleich in der Klangprobe."""
    daten, rate = lies_wav(quelle)
    starts = finde_schuesse(daten, rate)
    stueck = schneide_schuss(daten, rate, starts[0], dauer, mono, lautheit)
    schreibe_wav(ZIEL / zielname, stueck, ZIEL_RATE)


def bereite_dopamin_toene(ffmpeg):
    """M5c, Schritt 12: komplett neue, geschichtete Treffer-, Kill-, Serien- und Medaillen-Töne."""
    print("Dopamin-Töne (Treffer, Panzerung, Kopfschuss, Kill, Serien, Medaille, Levelaufstieg):")

    def lade_m(pfad):
        return trimme_start(lies_audio(pfad, ffmpeg, mono=True))

    def lade_s(pfad):
        return trimme_start(lies_audio(pfad, ffmpeg, mono=False))

    klick = lade_s(KENNEY_RPG / "metalClick.ogg")
    riegel = lade_s(KENNEY_RPG / "metalLatch.ogg")
    muenzen = lade_s(KENNEY_RPG / "handleCoins.ogg")
    glocke0 = lade_s(KENNEY / "impactBell_heavy_000.ogg")
    glocke1 = lade_s(KENNEY / "impactBell_heavy_001.ogg")
    bing = lade_s(METALL / "bing1.wav")

    # 1. Hitmarker normal (3 Varianten): ultrakurzer, trockener, süchtig machender "Tck" (CoD-Stil, kein Sinus-Piep!)
    for i in range(3):
        n = int(0.048 * ZIEL_RATE)
        t = np.arange(n) / ZIEL_RATE
        out = np.zeros((n, 2))
        gen = bandpass(tonhoehe(lade_s(KENNEY / f"impactGeneric_light_00{i}.ogg"), 2.15 + 0.08 * i), ZIEL_RATE, 1500.0, 7500.0)
        buch = bandpass(tonhoehe(lade_s(KENNEY_RPG / f"bookPlace{i + 1}.ogg"), 2.4), ZIEL_RATE, 1800.0, 6500.0)
        kn = bandpass(tonhoehe(klick, 2.3 + 0.1 * i), ZIEL_RATE, 2200.0, 9000.0)
        lege_auf(out, gen, 0.0, 1.15)
        lege_auf(out, buch, 0.0, 0.55)
        lege_auf(out, kn, 0.0, 0.42)
        out *= np.exp(-t * 95.0)[:, None]
        blende(out, 0.0005, 0.012)
        out = normalisiere_lautheit(out, -13.0, 0.88)
        schreibe_wav(ZIEL / f"hitmarker_{i + 1}.wav", out)

    # 2. Hitmarker Panzerung / Helm (2 Varianten): harter Keramik-/Stahl-Klack
    for i in range(2):
        n = int(0.088 * ZIEL_RATE)
        t = np.arange(n) / ZIEL_RATE
        out = np.zeros((n, 2))
        platte = bandpass(tonhoehe(lade_s(KENNEY / f"impactPlate_light_00{i}.ogg"), 1.55), ZIEL_RATE, 1100.0, 8500.0)
        metall = bandpass(tonhoehe(lade_s(KENNEY / f"impactMetal_light_00{i}.ogg"), 1.38), ZIEL_RATE, 1600.0, 9500.0)
        lege_auf(out, platte, 0.0, 1.10)
        lege_auf(out, metall, 0.002, 0.85)
        out += druckstoss(n, 340.0, 150.0, 60.0, 85.0, 0.25, 0.0)
        out *= np.exp(-t * 42.0)[:, None]
        blende(out, 0.0005, 0.022)
        out = normalisiere_lautheit(out, -12.0, 0.90)
        schreibe_wav(ZIEL / f"hitmarker_panzer_{i + 1}.wav", out)

    # 3. Kopfschuss-Treffer (2 Varianten): messerscharfer "Crunch + Helm-Dink"
    for i in range(2):
        n = int(0.195 * ZIEL_RATE)
        t = np.arange(n) / ZIEL_RATE
        out = np.zeros((n, 2))
        glas = bandpass(tonhoehe(lade_s(KENNEY / f"impactGlass_light_00{i}.ogg"), 1.75), ZIEL_RATE, 1800.0, 9500.0)
        platte = bandpass(tonhoehe(lade_s(KENNEY / f"impactPlate_medium_00{i}.ogg"), 1.50), ZIEL_RATE, 1200.0, 7500.0)
        clink = bandpass(tonhoehe(lade_s(METALL / f"clink{i + 1}.wav"), 1.28), ZIEL_RATE, 1700.0, 7200.0)
        lege_auf(out, glas * np.exp(-np.arange(len(glas)) / ZIEL_RATE * 65.0)[:, None], 0.0, 0.80)
        lege_auf(out, platte * np.exp(-np.arange(len(platte)) / ZIEL_RATE * 55.0)[:, None], 0.0, 0.95)
        lege_auf(out, clink * np.exp(-np.arange(len(clink)) / ZIEL_RATE * 16.0)[:, None], 0.005, 0.85)
        out += druckstoss(n, 230.0, 105.0, 45.0, 55.0, 0.28, 0.0)
        blende(out, 0.0005, 0.045)
        out = normalisiere_lautheit(out, -11.5, 0.90)
        schreibe_wav(ZIEL / f"kopfschuss_{i + 1}.wav", out)

    # 4. Normaler Kill (2 Varianten): FETTER WUMMS – gesättigter Kanonen-/Sub-Kick + separater klarer Snap & Glanz
    for i in range(2):
        n = int(0.38 * ZIEL_RATE)
        t = np.arange(n) / ZIEL_RATE
        # Bus A: Fetter tief-mittiger Wumms (wird für sich gesättigt, damit er die Höhen nicht zerdrückt)
        bass = np.zeros((n, 2))
        wumms_src = lade_s(KNALL / ("cannon_01.ogg" if i == 0 else "bang_04.ogg"))
        wumms = tiefpass(tonhoehe(wumms_src, 0.85), ZIEL_RATE, 260.0)
        wumms = wumms[: min(len(wumms), n)] * np.exp(-np.arange(min(len(wumms), n)) / ZIEL_RATE * 9.5)[:, None]
        punch = tiefpass(tonhoehe(lade_s(KENNEY / f"impactPunch_heavy_00{i}.ogg"), 0.86), ZIEL_RATE, 1800.0)
        soft = tiefpass(tonhoehe(lade_s(KENNEY / f"impactSoft_heavy_00{i}.ogg"), 0.78), ZIEL_RATE, 650.0)
        lege_auf(bass, wumms, 0.0, 1.30)
        lege_auf(bass, punch, 0.0, 1.35)
        lege_auf(bass, soft, 0.0, 0.85)
        bass += 0.95 * np.tanh(2.3 * druckstoss(n, 160.0, 46.0, 28.0, 11.5, 0.95, 0.0))
        bass = np.tanh(1.55 * hochpass(bass, ZIEL_RATE, 32.0))

        # Bus B: Knackiger Snap + warme Bestätigung (nach der Bass-Sättigung gemischt -> bleibt glasklar!)
        oben = np.zeros((n, 2))
        snap = bandpass(tonhoehe(riegel, 1.38 + 0.05 * i), ZIEL_RATE, 1200.0, 8800.0)
        met = bandpass(tonhoehe(lade_s(KENNEY / f"impactMetal_light_00{i}.ogg"), 1.24), ZIEL_RATE, 1400.0, 8000.0)
        lege_auf(oben, snap, 0.0, 0.75)
        lege_auf(oben, met, 0.020, 0.65)
        ts = np.maximum(t - 0.024, 0.0)
        huelle = np.where(t >= 0.024, np.minimum(ts / 0.005, 1.0) * np.exp(-ts * 10.0), 0.0)
        glanz = huelle * (0.58 * np.sin(2.0 * np.pi * 587.33 * ts) + 0.42 * np.sin(2.0 * np.pi * 880.0 * ts) + 0.22 * np.sin(2.0 * np.pi * 1760.0 * ts))
        oben[:, 0] += 0.28 * glanz
        oben[int(0.004 * ZIEL_RATE):, 1] += 0.28 * glanz[: n - int(0.004 * ZIEL_RATE)]
        if np.abs(oben).max() > 1e-6:
            oben /= np.abs(oben).max()

        out = 0.92 * bass + 0.55 * oben
        blende(out, 0.0006, 0.08)
        out = np.tanh(1.35 * out)
        sp = float(np.abs(out).max())
        if sp > 1e-6:
            out *= 0.95 / sp
        schreibe_wav(ZIEL / f"kill_{i + 1}.wav", out)

    # 5. Kopfschuss-Kill (2 Varianten): MAXIMALER WUMMS (getrennter Sub-Slam + messerscharfer Crack & Stereo-Ching)
    for i in range(2):
        n = int(0.56 * ZIEL_RATE)
        t = np.arange(n) / ZIEL_RATE
        # Bus A: Massiver Kanonen- & Sub-Drop
        bass = np.zeros((n, 2))
        wumms_src = lade_s(KNALL / ("cannon_02.ogg" if i == 0 else "cannon_03.ogg"))
        wumms = tiefpass(tonhoehe(wumms_src, 0.80), ZIEL_RATE, 300.0)
        wumms = wumms[: min(len(wumms), n)] * np.exp(-np.arange(min(len(wumms), n)) / ZIEL_RATE * 7.2)[:, None]
        punch = tiefpass(tonhoehe(lade_s(KENNEY / f"impactPunch_heavy_00{i + 1}.ogg"), 0.82), ZIEL_RATE, 1900.0)
        lege_auf(bass, wumms, 0.0, 1.45)
        lege_auf(bass, punch, 0.0, 1.35)
        bass += 1.15 * np.tanh(2.5 * druckstoss(n, 175.0, 38.0, 22.0, 7.8, 1.15, 0.001))
        bass = np.tanh(1.65 * hochpass(bass, ZIEL_RATE, 30.0))

        # Bus B: Messerscharfer Helm-/Schädel-Crack + breites Stereo-Metall-Ching (ungedrückt über dem Bass!)
        oben = np.zeros((n, 2))
        crack = bandpass(tonhoehe(lade_s(KENNEY / f"impactPlate_heavy_00{i}.ogg"), 1.32), ZIEL_RATE, 900.0, 9800.0)
        glas = bandpass(tonhoehe(lade_s(KENNEY / f"impactGlass_medium_00{i}.ogg"), 1.50), ZIEL_RATE, 1600.0, 10000.0)
        glocke = bandpass(tonhoehe(glocke0 if i == 0 else glocke1, 1.48), ZIEL_RATE, 1200.0, 8800.0)
        bing_h = bandpass(tonhoehe(bing, 1.44 + 0.04 * i), ZIEL_RATE, 1600.0, 9000.0)
        lege_auf(oben, crack * np.exp(-np.arange(len(crack)) / ZIEL_RATE * 28.0)[:, None], 0.0, 1.40)
        lege_auf(oben, glas * np.exp(-np.arange(len(glas)) / ZIEL_RATE * 38.0)[:, None], 0.0, 1.05)
        ching_l = np.zeros((n, 1))
        ching_r = np.zeros((n, 1))
        g_m = glocke.mean(axis=1, keepdims=True)
        b_m = bing_h.mean(axis=1, keepdims=True)
        lege_auf(ching_l, g_m, 0.015, 1.05)
        lege_auf(ching_r, g_m, 0.021, 1.05)
        lege_auf(ching_l, b_m, 0.017, 0.95)
        lege_auf(ching_r, b_m, 0.023, 0.95)
        oben += np.concatenate([ching_l, ching_r], axis=1) * np.exp(-t * 5.4)[:, None]
        if np.abs(oben).max() > 1e-6:
            oben /= np.abs(oben).max()

        out = 0.95 * bass + 0.70 * oben
        blende(out, 0.0006, 0.13)
        out = np.tanh(1.40 * out)
        sp = float(np.abs(out).max())
        if sp > 1e-6:
            out *= 0.96 / sp
        schreibe_wav(ZIEL / f"kopfschuss_kill_{i + 1}.wav", out)

    # 6. Serien-Stinger (wird im Spiel je Stufe um einen Ganzton höher abgespielt)
    n = int(0.48 * ZIEL_RATE)
    t = np.arange(n) / ZIEL_RATE
    out = np.zeros((n, 2))
    drum = tiefpass(lade_s(KENNEY / "impactSoft_heavy_000.ogg"), ZIEL_RATE, 900.0)
    met_s = bandpass(tonhoehe(lade_s(KENNEY / "impactMetal_light_002.ogg"), 1.35), ZIEL_RATE, 1400.0, 7500.0)
    lege_auf(out, drum, 0.0, 0.85)
    lege_auf(out, met_s, 0.0, 0.45)
    lege_auf(out, met_s, 0.072, 0.55)
    out += druckstoss(n, 118.0, 58.0, 30.0, 18.0, 0.38, 0.0)
    # Warmer, moderner Zwei-Schritt-Impuls (D5 -> A5) mit sanft gefiltertem Obertonspektrum
    def warmer_ton(zeit, start_s, hz, abkling):
        ts = np.maximum(zeit - start_s, 0.0)
        h = np.where(zeit >= start_s, np.minimum(ts / 0.006, 1.0) * np.exp(-ts * abkling), 0.0)
        w = (
            0.55 * np.sin(2.0 * np.pi * hz * ts)
            + 0.28 * np.sin(2.0 * np.pi * 2.0 * hz * ts)
            + 0.12 * np.sin(2.0 * np.pi * 3.0 * hz * ts)
            + 0.05 * np.sin(2.0 * np.pi * 4.0 * hz * ts)
        )
        return h * w
    ton_a = warmer_ton(t, 0.0, 587.33, 12.0)
    ton_b = warmer_ton(t, 0.072, 880.0, 7.5)
    stinger = np.stack([ton_a + ton_b, ton_a * 0.92 + ton_b * 1.04], axis=1)
    stinger = tiefpass(stinger, ZIEL_RATE, 3200.0)
    out += 0.34 * stinger
    blende(out, 0.001, 0.11)
    out = normalisiere_lautheit(out, -12.0, 0.88)
    schreibe_wav(ZIEL / "serie.wav", out)

    # 7. Medaille: edler Münz-/Abzeichen-Akzent + kristalliner Glanz
    n = int(0.42 * ZIEL_RATE)
    t = np.arange(n) / ZIEL_RATE
    out = np.zeros((n, 2))
    m_clink = bandpass(tonhoehe(muenzen, 1.18), ZIEL_RATE, 1500.0, 9500.0)
    g_glanz = bandpass(tonhoehe(glocke1, 1.95), ZIEL_RATE, 1800.0, 9000.0)
    lege_auf(out, m_clink, 0.0, 0.90)
    lege_auf(out, g_glanz, 0.042, 0.50)
    gl = warmer_ton(t, 0.045, 1174.66, 9.0) * 0.45 + warmer_ton(t, 0.088, 1760.0, 7.5) * 0.55
    out[:, 0] += 0.22 * gl
    out[int(0.005 * ZIEL_RATE):, 1] += 0.22 * gl[: n - int(0.005 * ZIEL_RATE)]
    blende(out, 0.001, 0.10)
    out = normalisiere_lautheit(out, -13.0, 0.86)
    schreibe_wav(ZIEL / "medaille.wav", out)

    # 8. Levelaufstieg-Fanfare: wuchtiger Auftakt + warme 4-Ton-Fanfare (D4 -> F#4 -> A4 -> D5)
    n = int(1.18 * ZIEL_RATE)
    t = np.arange(n) / ZIEL_RATE
    out = np.zeros((n, 2))
    out += druckstoss(n, 98.0, 44.0, 22.0, 7.5, 0.48, 0.0)
    lege_auf(out, tiefpass(lade_s(KENNEY / "impactPunch_heavy_002.ogg"), ZIEL_RATE, 1200.0), 0.0, 0.65)
    lege_auf(out, bandpass(tonhoehe(glocke0, 1.35), ZIEL_RATE, 1100.0, 6800.0), 0.27, 0.42)
    noten = [(0.00, 293.66, 7.0, 0.30), (0.09, 369.99, 7.0, 0.32), (0.18, 440.00, 6.5, 0.36), (0.27, 587.33, 3.0, 0.48), (0.27, 880.00, 3.2, 0.24)]
    mel_l = np.zeros(n)
    mel_r = np.zeros(n)
    for st, hz, ab, amp in noten:
        mel_l += amp * warmer_ton(t, st, hz * 0.998, ab)
        mel_r += amp * warmer_ton(t, st + 0.004, hz * 1.002, ab)
    mel = tiefpass(np.stack([mel_l, mel_r], axis=1), ZIEL_RATE, 3600.0)
    out += 0.42 * mel
    blende(out, 0.002, 0.28)
    out = normalisiere_lautheit(out, -12.0, 0.88)
    schreibe_wav(ZIEL / "level_aufstieg.wav", out)

    # 9. Herzschlag: organischer, dumpfer Doppel-Brustschlag ("lub-dub")
    n = int(0.52 * ZIEL_RATE)
    t = np.arange(n) / ZIEL_RATE
    out = np.zeros((n, 1))
    dumpf = tiefpass(lade_m(KENNEY / "impactSoft_heavy_001.ogg"), ZIEL_RATE, 170.0)
    lege_auf(out, dumpf, 0.0, 0.95)
    lege_auf(out, tonhoehe(dumpf, 0.88), 0.195, 0.72)
    s1 = druckstoss(n, 62.0, 36.0, 25.0, 19.0, 0.65, 0.0)[:, :1]
    s2 = druckstoss(n, 52.0, 33.0, 25.0, 21.0, 0.48, 0.195)[:, :1]
    out += s1 + s2
    out = bandpass(out, ZIEL_RATE, 24.0, 220.0)
    blende(out, 0.004, 0.08)
    out = normalisiere_lautheit(out, -11.0, 0.90)
    schreibe_wav(ZIEL / "herzschlag.wav", out)


def bereite_neue_weltklaenge(ffmpeg):
    """M5c, Schritt 12: Hülsen, Einschläge je Material, Querschläger, Kugel-Zischen, Körper/Waffen-Fall, Stoff, Rutschen, UI."""
    print("Neue Welt- & Kampf-Klänge (M5c):")
    rng = np.random.default_rng(20261123)

    def lade_m(pfad):
        return trimme_start(lies_audio(pfad, ffmpeg, mono=True))

    def lade_s(pfad):
        return trimme_start(lies_audio(pfad, ffmpeg, mono=False))

    # 1. Hülsen: Messing (3 Varianten) und Schrot (2 Varianten)
    for i in range(3):
        n = int(0.20 * ZIEL_RATE)
        out = np.zeros((n, 1))
        cl = bandpass(tonhoehe(lade_m(METALL / f"clink{i + 1}.wav"), 1.95 + 0.12 * i), ZIEL_RATE, 2400.0, 12000.0)
        mn = bandpass(tonhoehe(lade_m(KENNEY_RPG / ("handleCoins.ogg" if i % 2 == 0 else "handleCoins2.ogg")), 1.85), ZIEL_RATE, 2600.0, 11000.0)
        lege_auf(out, cl, 0.0, 0.95)
        lege_auf(out, mn[: int(0.06 * ZIEL_RATE)], 0.004, 0.45)
        out *= np.exp(-np.arange(n) / ZIEL_RATE * 22.0)[:, None]
        blende(out, 0.0005, 0.04)
        out = normalisiere_lautheit(out, -16.0, 0.82)
        schreibe_wav(ZIEL / f"huelse_messing_{i + 1}.wav", out)

    for i in range(2):
        n = int(0.22 * ZIEL_RATE)
        out = np.zeros((n, 1))
        pl = bandpass(tonhoehe(lade_m(KENNEY / f"impactGeneric_light_00{i}.ogg"), 1.15), ZIEL_RATE, 500.0, 3600.0)
        mt = bandpass(tonhoehe(lade_m(KENNEY / f"impactMetal_light_00{i}.ogg"), 1.25), ZIEL_RATE, 1200.0, 5500.0)
        lege_auf(out, pl, 0.0, 0.95)
        lege_auf(out, mt, 0.003, 0.55)
        out *= np.exp(-np.arange(n) / ZIEL_RATE * 18.0)[:, None]
        blende(out, 0.001, 0.04)
        out = normalisiere_lautheit(out, -16.5, 0.80)
        schreibe_wav(ZIEL / f"huelse_schrot_{i + 1}.wav", out)

    # 2. Einschläge Metall (3) und Holz (3)
    for i in range(3):
        n = int(0.32 * ZIEL_RATE)
        out = np.zeros((n, 1))
        mh = lade_m(KENNEY / f"impactMetal_heavy_00{i}.ogg")
        mm = lade_m(KENNEY / f"impactMetal_medium_00{i}.ogg")
        lege_auf(out, hochpass(mh, ZIEL_RATE, 300.0), 0.0, 0.85)
        lege_auf(out, hochpass(tonhoehe(mm, 1.35), ZIEL_RATE, 900.0), 0.002, 0.70)
        blende(out, 0.0008, 0.07)
        out = normalisiere_lautheit(out, -13.0, 0.88)
        schreibe_wav(ZIEL / f"einschlag_metall_{i + 1}.wav", out)

        n = int(0.28 * ZIEL_RATE)
        out = np.zeros((n, 1))
        wh = lade_m(KENNEY / f"impactWood_medium_00{i}.ogg")
        wp = lade_m(KENNEY / f"impactPlank_medium_00{i}.ogg")
        lege_auf(out, hochpass(wh, ZIEL_RATE, 140.0), 0.0, 0.90)
        lege_auf(out, hochpass(tonhoehe(wp, 1.25), ZIEL_RATE, 500.0), 0.006, 0.65)
        blende(out, 0.0008, 0.06)
        out = normalisiere_lautheit(out, -13.5, 0.88)
        schreibe_wav(ZIEL / f"einschlag_holz_{i + 1}.wav", out)

    # 3. Querschläger (3 Varianten): metallisches Abprall-Zing mit fallendem Frequenz-Sweep
    for i, (f0, f1) in enumerate([(3400.0, 880.0), (2850.0, 720.0), (3900.0, 1050.0)]):
        n = int(0.38 * ZIEL_RATE)
        t = np.arange(n) / ZIEL_RATE
        out = np.zeros((n, 1))
        cl = bandpass(tonhoehe(lade_m(METALL / f"clink{i + 1}.wav"), 1.35), ZIEL_RATE, 1500.0, 8500.0)
        lege_auf(out, cl, 0.0, 0.75)
        k = 7.5 + 1.2 * i
        phase = 2.0 * np.pi * (f1 * t + (f0 - f1) * (1.0 - np.exp(-k * t)) / k)
        wobble = 1.0 + 0.018 * np.sin(2.0 * np.pi * (38.0 + 7.0 * i) * t)
        zing = np.exp(-t * 8.2) * np.minimum(t / 0.004, 1.0) * (np.sin(phase * wobble) + 0.35 * np.sin(2.0 * phase))
        out[:, 0] += 0.55 * zing
        out = hochpass(out, ZIEL_RATE, 450.0)
        blende(out, 0.001, 0.08)
        out = normalisiere_lautheit(out, -13.5, 0.86)
        schreibe_wav(ZIEL / f"querschlaeger_{i + 1}.wav", out)

    # 4. Zischen von Kugeln knapp vorbei (3 Varianten): Überschall-Peitsche + Doppler-Zisch
    for i in range(3):
        n = int(0.17 * ZIEL_RATE)
        t = np.arange(n) / ZIEL_RATE
        out = np.zeros((n, 1))
        rausch = rng.standard_normal((n, 1))
        crack = bandpass(rausch, ZIEL_RATE, 1600.0, 9500.0) * np.exp(-t * 140.0)[:, None]
        zisch_hoch = bandpass(rausch, ZIEL_RATE, 2200.0, 7200.0) * np.where(t >= 0.005, np.exp(-(t - 0.005) * 28.0), 0.0)[:, None]
        zisch_tief = bandpass(rausch, ZIEL_RATE, 450.0, 1900.0) * np.where(t >= 0.012, np.exp(-(t - 0.012) * 18.0), 0.0)[:, None]
        # Doppler-Kern
        f0 = 3600.0 + 350.0 * i
        f1 = 520.0 + 60.0 * i
        phase = 2.0 * np.pi * (f1 * t + (f0 - f1) * (1.0 - np.exp(-26.0 * t)) / 26.0)
        doppler = (0.24 * np.exp(-t * 24.0) * np.sin(phase))[:, None]
        out = 1.65 * crack + 0.72 * zisch_hoch + 0.58 * zisch_tief + doppler
        blende(out, 0.0005, 0.04)
        out = normalisiere_lautheit(out, -11.5, 0.90)
        schreibe_wav(ZIEL / f"kugel_zisch_{i + 1}.wav", out)

    # 5. Fallende Körper (3 Varianten): schwerer, realistischer Aufprall + Ausrüstungs-Dumpf
    for i in range(3):
        n = int(0.46 * ZIEL_RATE)
        out = np.zeros((n, 1))
        soft = tiefpass(lade_m(KENNEY / f"impactSoft_heavy_00{i}.ogg"), ZIEL_RATE, 1400.0)
        leder = tiefpass(lade_m(KENNEY_RPG / "dropLeather.ogg"), ZIEL_RATE, 2200.0)
        stoff = bandpass(lade_m(KENNEY_RPG / f"cloth{(i % 4) + 1}.ogg"), ZIEL_RATE, 300.0, 3500.0)
        lege_auf(out, soft, 0.0, 1.0)
        lege_auf(out, tonhoehe(leder, 0.90 + 0.06 * i), 0.012, 0.65)
        lege_auf(out, stoff, 0.020, 0.45)
        out += druckstoss(n, 78.0, 38.0, 28.0, 18.0, 0.35, 0.0)[:, :1]
        blende(out, 0.002, 0.10)
        out = normalisiere_lautheit(out, -14.0, 0.85)
        schreibe_wav(ZIEL / f"koerper_fall_{i + 1}.wav", out)

    # 6. Fallende Waffen (2 Varianten): metallisches Klappern mit Nachpraller
    for i in range(2):
        n = int(0.42 * ZIEL_RATE)
        out = np.zeros((n, 1))
        m1 = bandpass(tonhoehe(lade_m(KENNEY / f"impactMetal_medium_00{i}.ogg"), 0.95), ZIEL_RATE, 400.0, 6800.0)
        p1 = bandpass(tonhoehe(lade_m(KENNEY_RPG / f"metalPot{i + 1}.ogg"), 1.35), ZIEL_RATE, 900.0, 6200.0)
        b1 = bandpass(lade_m(KENNEY_RPG / "beltHandle2.ogg"), ZIEL_RATE, 500.0, 5000.0)
        lege_auf(out, m1, 0.0, 0.95)
        lege_auf(out, p1[: int(0.11 * ZIEL_RATE)], 0.005, 0.42)
        lege_auf(out, tonhoehe(m1, 1.12), 0.115, 0.48)
        lege_auf(out, b1, 0.125, 0.35)
        blende(out, 0.001, 0.09)
        out = normalisiere_lautheit(out, -15.0, 0.84)
        schreibe_wav(ZIEL / f"waffe_fall_{i + 1}.wav", out)

    # 7. Stoffrascheln beim Sprinten (3 Varianten)
    for i in range(3):
        n = int(0.24 * ZIEL_RATE)
        out = np.zeros((n, 1))
        c1 = bandpass(lade_m(KENNEY_RPG / f"cloth{i + 1}.ogg"), ZIEL_RATE, 450.0, 4600.0)
        cb = bandpass(lade_m(KENNEY_RPG / "clothBelt.ogg"), ZIEL_RATE, 550.0, 4200.0)
        lege_auf(out, c1, 0.0, 0.85)
        lege_auf(out, cb, 0.025, 0.35)
        blende(out, 0.012, 0.07)
        out = normalisiere_lautheit(out, -20.0, 0.60)
        schreibe_wav(ZIEL / f"stoff_sprint_{i + 1}.wav", out)

    # 8. Rutschen (2 Varianten): Knie-Aufprall + Stoff + Schleif-Rauschen über Asphalt/Beton
    for i in range(2):
        n = int(0.62 * ZIEL_RATE)
        t = np.arange(n) / ZIEL_RATE
        out = np.zeros((n, 2))
        knie = tiefpass(lade_s(KENNEY / f"impactSoft_medium_00{i}.ogg"), ZIEL_RATE, 1100.0)
        c1 = bandpass(lade_s(KENNEY_RPG / "clothBelt2.ogg"), ZIEL_RATE, 350.0, 4200.0)
        c2 = bandpass(lade_s(KENNEY_RPG / "cloth4.ogg"), ZIEL_RATE, 450.0, 4800.0)
        lege_auf(out, knie, 0.0, 0.80)
        lege_auf(out, c1, 0.015, 0.70)
        lege_auf(out, c2, 0.14, 0.55)
        grit = rng.standard_normal((n, 2))
        grit_h = bandpass(grit, ZIEL_RATE, 1100.0, 4400.0) * np.exp(-t * 4.5)[:, None]
        grit_t = bandpass(grit, ZIEL_RATE, 280.0, 1200.0) * np.exp(-t * 3.2)[:, None]
        huelle = np.minimum(t / 0.03, 1.0)
        out += huelle[:, None] * (0.40 * grit_h + 0.35 * grit_t)
        blende(out, 0.005, 0.16)
        out = normalisiere_lautheit(out, -14.0, 0.84)
        schreibe_wav(ZIEL / f"rutschen_{i + 1}.wav", out)

    # 9. Menü-Klicks (Klick & Überfahren)
    n = int(0.042 * ZIEL_RATE)
    out = np.zeros((n, 2))
    mc = bandpass(tonhoehe(lade_s(KENNEY_RPG / "metalClick.ogg"), 1.75), ZIEL_RATE, 1200.0, 8000.0)
    lege_auf(out, mc, 0.0, 0.90)
    out *= np.exp(-np.arange(n) / ZIEL_RATE * 110.0)[:, None]
    blende(out, 0.0005, 0.012)
    out = normalisiere_lautheit(out, -17.0, 0.72)
    schreibe_wav(ZIEL / "menue_klick.wav", out)

    n = int(0.024 * ZIEL_RATE)
    out = np.zeros((n, 2))
    hv = bandpass(tonhoehe(lade_s(KENNEY_RPG / "bookFlip1.ogg"), 2.4), ZIEL_RATE, 1800.0, 7500.0)
    lege_auf(out, hv, 0.0, 0.70)
    out *= np.exp(-np.arange(n) / ZIEL_RATE * 180.0)[:, None]
    blende(out, 0.0005, 0.008)
    out = normalisiere_lautheit(out, -23.0, 0.45)
    schreibe_wav(ZIEL / "menue_hover.wav", out)

    # 10. Magazin knapp (2 Varianten): feines metallisches Feder-/Auswurf-Klick beim Schuss
    for i in range(2):
        n = int(0.085 * ZIEL_RATE)
        out = np.zeros((n, 1))
        cl = bandpass(tonhoehe(lade_m(METALL / f"clink{i + 1}.wav"), 2.15), ZIEL_RATE, 2500.0, 11000.0)
        mk = bandpass(tonhoehe(lade_m(KENNEY_RPG / "metalClick.ogg"), 1.85), ZIEL_RATE, 2200.0, 9500.0)
        lege_auf(out, cl, 0.0, 0.90)
        lege_auf(out, mk, 0.006, 0.65)
        out *= np.exp(-np.arange(n) / ZIEL_RATE * 46.0)[:, None]
        blende(out, 0.0005, 0.02)
        out = normalisiere_lautheit(out, -14.0, 0.85)
        schreibe_wav(ZIEL / f"magazin_knapp_{i + 1}.wav", out)

    # 11. Durchladen (Spannhebel/Schlitten zurück & vor)
    n = int(0.16 * ZIEL_RATE)
    out = np.zeros((n, 2))
    dl_zur = bandpass(tonhoehe(lade_s(KENNEY_RPG / "metalLatch.ogg"), 1.15), ZIEL_RATE, 600.0, 7500.0)
    dl_schl = bandpass(tonhoehe(lade_s(KENNEY_RPG / "drawKnife1.ogg"), 1.35), ZIEL_RATE, 1400.0, 8000.0)
    lege_auf(out, dl_zur, 0.0, 0.95)
    lege_auf(out, dl_schl[: int(0.08 * ZIEL_RATE)], 0.008, 0.35)
    blende(out, 0.001, 0.04)
    out = normalisiere_lautheit(out, -13.0, 0.86)
    schreibe_wav(ZIEL / "durchladen_1.wav", out)

    n = int(0.15 * ZIEL_RATE)
    out = np.zeros((n, 2))
    dl_vor = bandpass(tonhoehe(lade_s(KENNEY_RPG / "metalClick.ogg"), 1.05), ZIEL_RATE, 500.0, 8200.0)
    dl_rast = bandpass(tonhoehe(lade_s(KENNEY / "impactMetal_light_000.ogg"), 1.45), ZIEL_RATE, 1200.0, 8500.0)
    lege_auf(out, dl_vor, 0.0, 0.95)
    lege_auf(out, dl_rast, 0.012, 0.60)
    blende(out, 0.001, 0.035)
    out = normalisiere_lautheit(out, -12.5, 0.88)
    schreibe_wav(ZIEL / "durchladen_2.wav", out)

    # 12. Atmen (Sniper Atem anhalten / Ausatmen)
    for name, dauer_s, f_lo, f_hi in [("atem_ein.wav", 0.36, 480.0, 2100.0), ("atem_aus.wav", 0.52, 320.0, 1450.0)]:
        n = int(dauer_s * ZIEL_RATE)
        t = np.arange(n) / ZIEL_RATE
        r = rng.standard_normal((n, 2))
        luft = bandpass(r, ZIEL_RATE, f_lo, f_hi)
        h = np.sin(np.pi * np.clip(t / dauer_s, 0.0, 1.0)) ** 1.6
        out = luft * h[:, None]
        blende(out, 0.02, 0.08)
        out = normalisiere_lautheit(out, -21.0, 0.55)
        schreibe_wav(ZIEL / name, out)


def bereite_mp3(quelle, zielname, ffmpeg, laenge, ausblenden):
    """MP3 -> 16-Bit-WAV: nach `laenge` Sekunden abschneiden, weich ausblenden."""
    daten = lies_ffmpeg(quelle, ffmpeg, kanaele=2, rate=MP3_RATE)
    stueck = daten[: int(laenge * MP3_RATE)].copy()
    aus = min(int(ausblenden * MP3_RATE), len(stueck))
    stueck[len(stueck) - aus :] *= (np.linspace(1.0, 0.0, aus) ** 2)[:, None]
    schreibe_wav(ZIEL / zielname, stueck, MP3_RATE)
    print(f"  {quelle.parent.name}/{quelle.name}: {len(daten) / MP3_RATE:.2f} s -> {zielname}")


def kopiere(quelle, zielname):
    if not quelle.exists():
        raise FileNotFoundError(quelle)
    shutil.copyfile(quelle, ZIEL / zielname)


def main():
    parser = argparse.ArgumentParser(description="Bereitet CC0-Sound-Pakete für Milly auf.")
    parser.add_argument("--roh", type=Path, default=WURZEL / "herunterladen", help="Pfad zum Rohdaten-Ordner")
    parser.add_argument("--nur", type=str, default="", help="Optional: nur bestimmte Gruppen (z. B. deagle,pistole)")
    args = parser.parse_args()
    setze_roh_ordner(args.roh)
    nur = {teil.strip().lower() for teil in args.nur.split(",") if teil.strip()}

    pflicht = (WAFFEN, KENNEY, KENNEY_RPG, KNALL) if nur else (
        WAFFEN, KENNEY, NACHLADEN, EXPLOSION_MECHANISCH, EXPLOSION_DICK, KENNEY_RPG, METALL, HAUSHALT, KNALL
    )
    for ordner in pflicht:
        if not ordner.exists():
            print(f"FEHLER: Rohdaten fehlen: {ordner}")
            return 1
    ffmpeg = shutil.which("ffmpeg")
    if ffmpeg is None:
        print("FEHLER: ffmpeg wird für die M5c-Sound-Aufbereitung benötigt.")
        return 1
    ZIEL.mkdir(parents=True, exist_ok=True)

    mech_klick = trimme_start(lies_audio(KENNEY_RPG / "metalClick.ogg", ffmpeg, mono=False))
    mech_riegel = trimme_start(lies_audio(KENNEY_RPG / "metalLatch.ogg", ffmpeg, mono=False))

    if nur:
        print(f"Gezielte Sound-Aufbereitung ({', '.join(sorted(nur))}):")
        if "pistole" in nur or "glock" in nur:
            bereite_glock_schuesse(mech_klick, "schuss_pistole")
        if "deagle" in nur:
            bereite_deagle_schuesse(ffmpeg, "schuss_deagle")
        return 0

    print("1. Alt-Referenzen für die Klangprobe (Alt vs. Neu):")
    bereite_alt_referenz(WAFFEN / "AR-15" / "D_32P.wav", "alt_schuss.wav", 0.85, False, 0.95)
    bereite_alt_referenz(WAFFEN / "Carl Gustav M45" / "G_31P.wav", "alt_schuss_mp.wav", 0.70, False, 0.90)
    bereite_alt_referenz(WAFFEN / "Model 12" / "K_22P.wav", "alt_schuss_schrot.wav", 1.10, False, 0.95)
    bereite_alt_referenz(WAFFEN / "Walther PPQ" / "X_39P.wav", "alt_schuss_pistole.wav", 0.60, False, 0.90)

    print("2. Geschichtete Schüsse (M5c):")
    # M4A1 (AR-15 nah + mittel + Verschluss + 5.56-Druck)
    bereite_geschichtete_waffe(
        "schuss", WAFFEN / "AR-15" / "D_32P.wav", WAFFEN / "AR-15" / "D_24P.wav",
        [(0, 0), (1, 1), (0, 1), (1, 0)], dauer=0.95, mech=mech_klick,
        f_start=148.0, f_ende=60.0, druck_amp=0.22, druck_abkling=24.0,
        nah_gew=1.00, mit_gew=0.88, mech_gew=0.14, mech_pitch=1.35, stereo_refl=0.14, ziel_rms_db=-10.5,
    )
    # MP5 (Carl Gustav M45 nah + mittel + knackiger Verschluss)
    bereite_geschichtete_waffe(
        "schuss_mp", WAFFEN / "Carl Gustav M45" / "G_31P.wav", WAFFEN / "Carl Gustav M45" / "G_20P.wav",
        [(0, 0), (1, 1), (2, 2)], dauer=0.72, mech=mech_riegel,
        f_start=175.0, f_ende=76.0, druck_amp=0.18, druck_abkling=32.0,
        nah_gew=1.00, mit_gew=0.82, mech_gew=0.16, mech_pitch=1.48, stereo_refl=0.10, ziel_rms_db=-11.2, hp_hz=40.0,
    )
    # Remington 870 (Model 12 nah + mittel + Nova-Körper + schwerer 12-Gauge-Druck)
    bereite_geschichtete_waffe(
        "schuss_schrot", WAFFEN / "Model 12" / "K_22P.wav", WAFFEN / "Model 12" / "K_17P.wav",
        [(0, 0), (1, 1)], dauer=1.25, mech=mech_riegel,
        f_start=124.0, f_ende=46.0, druck_amp=0.35, druck_abkling=16.0,
        nah_gew=1.00, mit_gew=0.92, mech_gew=0.12, mech_pitch=0.95,
        extra_pfad=WAFFEN / "Nova" / "O_21P.wav", extra_gew=0.38, extra_pitch=0.92,
        stereo_refl=0.20, ziel_rms_db=-9.5, hp_hz=32.0,
    )
    # Unterlauf-Schrotflinte (Nova nah + mittel)
    bereite_geschichtete_waffe(
        "schrot", WAFFEN / "Nova" / "O_21P.wav", WAFFEN / "Nova" / "O_17P.wav",
        [(0, 0), (1, 1)], dauer=1.10, mech=mech_riegel,
        f_start=132.0, f_ende=52.0, druck_amp=0.28, druck_abkling=18.0,
        nah_gew=1.00, mit_gew=0.85, mech_gew=0.12, mech_pitch=1.05, stereo_refl=0.16, ziel_rms_db=-10.0, hp_hz=34.0,
    )
    # Glock 17 (Walther PPQ nah + mittel + 1911-Tiefmitten-Körper + Schlitten-Snap)
    bereite_glock_schuesse(mech_klick, "schuss_pistole")
    # Desert Eagle (.50 AE Handkanone: 1911 + 1917 + Arisaka + Model 12 + schwerer Stahl-Schlitten + Donner-Tail)
    bereite_deagle_schuesse(ffmpeg, "schuss_deagle")
    # Gegner (AK-47 nah + mittel, Mono für 3D-Raum & Hall)
    bereite_geschichtete_waffe(
        "gegner_schuss", WAFFEN / "AK-47" / "C_28P.wav", WAFFEN / "AK-47" / "C_31P.wav",
        [(0, 0), (1, 1), (2, 0)], dauer=1.05, mech=None,
        f_start=135.0, f_ende=58.0, druck_amp=0.14, druck_abkling=24.0,
        nah_gew=0.58, mit_gew=0.95, mech_gew=0.0, stereo_refl=0.0, mono=True, ziel_rms_db=-10.8, hp_hz=42.0,
    )
    # L115A3 (bestätigter Großkaliber-Schuss)
    bereite_sniper_schuesse("schuss_sniper", dauer=1.8, lautheit=0.96, erwartet=2)

    print("3. Dopamin-Töne & neue Welt-Klänge (M5c):")
    bereite_dopamin_toene(ffmpeg)
    bereite_neue_weltklaenge(ffmpeg)

    print("4. Übrige Sounds kopieren:")
    kopiere(NACHLADEN / "assaultriflereload1_0.wav", "nachladen.wav")
    for i in range(5):
        kopiere(KENNEY / f"footstep_concrete_{i:03d}.ogg", f"schritt_{i + 1}.ogg")
        kopiere(KENNEY / f"impactMining_{i:03d}.ogg", f"einschlag_{i + 1}.ogg")
        kopiere(KENNEY / f"impactSoft_medium_{i:03d}.ogg", f"treffer_koerper_{i + 1}.ogg")
    for i in range(3):
        kopiere(KENNEY / f"impactSoft_heavy_{i:03d}.ogg", f"landung_{i + 1}.ogg")
        kopiere(KENNEY / f"impactPunch_heavy_{i:03d}.ogg", f"schaden_{i + 1}.ogg")

    kopiere(EXPLOSION_MECHANISCH / "mechanical_explosion.wav", "explosion_1.wav")
    bereite_mp3(EXPLOSION_DICK / "Chunky Explosion.mp3", "explosion_2.wav", ffmpeg, laenge=3.5, ausblenden=1.0)
    kopiere(KENNEY_RPG / "metalLatch.ogg", "granate_stift.ogg")
    for i in range(3):
        kopiere(METALL / f"clink{i + 1}.wav", f"granate_abprall_{i + 1}.wav")
    kopiere(KNALL / "bang_06.ogg", "blend_knall.ogg")
    kopiere(KENNEY_RPG / "knifeSlice.ogg", "messer_treffer_1.ogg")
    kopiere(KENNEY_RPG / "knifeSlice2.ogg", "messer_treffer_2.ogg")
    kopiere(KENNEY_RPG / "cloth1.ogg", "aufheben.ogg")
    kopiere(KENNEY_RPG / "metalLatch.ogg", "pumpe_zurueck.ogg")
    kopiere(KENNEY_RPG / "metalClick.ogg", "pumpe_vor.ogg")
    kopiere(KENNEY_RPG / "beltHandle1.ogg", "patrone.ogg")
    kopiere(KENNEY_RPG / "handleSmallLeather.ogg", "waffe_ziehen.ogg")
    kopiere(NACHLADEN / "gunreload1.wav", "nachladen_pistole.wav")
    kopiere(METALL / "bing1.wav", "helm_treffer_1.wav")
    kopiere(METALL / "bong1.wav", "helm_treffer_2.wav")
    kopiere(HAUSHALT / "Velcro" / "Velcro_01.wav", "platte_klett.wav")
    for i in range(3):
        kopiere(KENNEY / f"impactMetal_light_{i:03d}.ogg", f"metall_klang_{i + 1}.ogg")
    for i in range(2):
        kopiere(KENNEY / f"impactPlate_heavy_{i:03d}.ogg", f"platte_bruch_{i + 1}.ogg")

    groesse = sum(d.stat().st_size for d in ZIEL.iterdir())
    print(f"Fertig: {len(list(ZIEL.iterdir()))} Dateien, {groesse / 1024:.0f} KB in {ZIEL}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
