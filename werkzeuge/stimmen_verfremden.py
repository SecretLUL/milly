"""Schneidet und verfremdet Ammars Sprachaufnahme (`herunterladen\\eigene_stimmen\\meine_stimmen.wav`)
zu fertigen Taktik-Funkstimmen und Treffer-Lauten in `assets\\sounds\\`.

Erwartete Reihenfolge der 15 Segmente in `meine_stimmen.wav`:
   1–4:  Kontakt  ("Contact!", "Hostile spotted!", "Eyes on target!", "Target ahead!")
   5–7:  Granate  ("Frag out!", "Throwing grenade!", "Grenade out!")
   8–11: Schmerz  ("Ugh!", "Argh!", "Gah!", "Ngh!")
  12–15: Gefecht  ("Reloading!", "Taking fire!", "Move up!", "Man down!")

Aufruf:  python werkzeuge\\stimmen_verfremden.py
"""
import shutil
import subprocess
import wave
from pathlib import Path

import numpy as np

WURZEL = Path(__file__).resolve().parent.parent
QUELLE_1 = WURZEL / "herunterladen" / "eigene_stimmen" / "meine_stimmen.wav"
QUELLE_2 = WURZEL / "herunterladen" / "eigene_stimmen" / "meine_stimmen2.wav"
QUELLE_3 = WURZEL / "herunterladen" / "eigene_stimmen" / "meine_stimmen3.wav"
STATIC_DATEI = WURZEL / "herunterladen" / "m5c_schritt13" / "funk_static.mp3"
ZIEL = WURZEL / "assets" / "sounds"
RATE = 48000


def lies_mono(datei, ffmpeg):
    cmd = [
        ffmpeg, "-nostdin", "-v", "error", "-i", str(datei),
        "-f", "s16le", "-ac", "1", "-ar", str(RATE), "-",
    ]
    roh = subprocess.run(cmd, capture_output=True, check=True).stdout
    return np.frombuffer(roh, dtype="<i2").astype(np.float64) / 32768.0


def schreibe_wav(datei, daten):
    daten = np.clip(daten, -1.0, 1.0)
    ganz = np.round(daten * 32767.0).astype("<i2")
    with wave.open(str(datei), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(ganz.tobytes())


def erkenne_segmente(x, pause_sek=0.40):
    win = int(0.02 * RATE)
    rms = np.array([np.sqrt(np.mean(x[i : i + win] ** 2) + 1e-12) for i in range(0, len(x) - win, win)])
    nf_db = 20.0 * np.log10(np.percentile(rms, 15))
    schwelle = max(10.0 ** ((nf_db + 16.0) / 20.0), 0.015)
    aktiv = rms > schwelle
    roh = []
    laeuft = False
    s0 = 0
    for i, a in enumerate(aktiv):
        if a and not laeuft:
            s0 = i
            laeuft = True
        elif not a and laeuft:
            roh.append([s0 * 0.02, i * 0.02])
            laeuft = False
    if laeuft:
        roh.append([s0 * 0.02, len(aktiv) * 0.02])

    # Nahe Silben (< pause_sek Pause) zusammenfassen
    zusammen = []
    for a, b in roh:
        if zusammen and a - zusammen[-1][1] < pause_sek:
            zusammen[-1][1] = b
        else:
            zusammen.append([a, b])
    zusammen = [(a, b) for a, b in zusammen if b - a >= 0.08]
    # Feine Ränder (45 ms davor, 95 ms danach, damit Konsonanten wie F/T/K vollständig bleiben)
    erg = []
    for a, b in zusammen:
        i0 = max(0, int((a - 0.045) * RATE))
        i1 = min(len(x), int((b + 0.095) * RATE))
        erg.append(x[i0:i1].copy())
    return erg


def eq_funk(x, lo_hz=380.0, hi_hz=3400.0, praesenz_db=5.0):
    """Bandpass + Mitten-Präsenz um 1,7 kHz für klaren, verständlichen Taktik-Funk."""
    n = len(x)
    freqs = np.fft.rfftfreq(n, d=1.0 / RATE)
    # 4. Ordnung Hochpass / Tiefpass
    maske = 1.0 / np.sqrt(1.0 + (lo_hz / np.maximum(freqs, 1.0)) ** 6)
    maske *= 1.0 / np.sqrt(1.0 + (freqs / hi_hz) ** 6)
    # Glocken-Anhebung um 1,75 kHz (Sprachverständlichkeit im Gefecht)
    praesenz = 10.0 ** ((praesenz_db / 20.0) * np.exp(-0.5 * ((freqs - 1750.0) / 650.0) ** 2))
    # Leichte Nasen-/Funk-Resonanz bei 950 Hz
    resonanz = 10.0 ** ((2.0 / 20.0) * np.exp(-0.5 * ((freqs - 950.0) / 280.0) ** 2))
    return np.fft.irfft(np.fft.rfft(x) * maske * praesenz * resonanz, n=n)


def eq_natur(x, lo_hz=110.0, hi_hz=6800.0):
    """Saubere, körperhafte Filterung für direkte Schmerz-/Trefferlaute ohne Funk-Piep."""
    n = len(x)
    freqs = np.fft.rfftfreq(n, d=1.0 / RATE)
    maske = 1.0 / np.sqrt(1.0 + (lo_hz / np.maximum(freqs, 1.0)) ** 4)
    maske *= 1.0 / np.sqrt(1.0 + (freqs / hi_hz) ** 4)
    # Leicht vollerer Brustton (220 Hz) + Präsenz (2,2 kHz)
    boost = 10.0 ** ((2.0 / 20.0) * np.exp(-0.5 * ((freqs - 220.0) / 110.0) ** 2))
    boost *= 10.0 ** ((2.5 / 20.0) * np.exp(-0.5 * ((freqs - 2200.0) / 900.0) ** 2))
    return np.fft.irfft(np.fft.rfft(x) * maske * boost, n=n)


def formant_pitch_shift(x, faktor, ffmpeg):
    """Verschiebt Stimmlage UND Formanten (Stimmtrakt-Größe) bei gleichbleibendem Sprechtempo."""
    if abs(faktor - 1.0) < 1e-3:
        return x.copy()
    daten = np.clip(x, -1.0, 1.0)
    ganz = np.round(daten * 32767.0).astype("<i2")
    neue_rate = max(16000, int(round(RATE * faktor)))
    # atempo gleicht das Tempo wieder aus (zulässiger Bereich 0.5..2.0)
    tempo = float(np.clip(1.0 / faktor, 0.55, 1.85))
    filt = f"asetrate={neue_rate},aresample={RATE},atempo={tempo:.4f}"
    cmd = [
        ffmpeg, "-nostdin", "-v", "error",
        "-f", "s16le", "-ac", "1", "-ar", str(RATE), "-i", "-",
        "-af", filt,
        "-f", "s16le", "-ac", "1", "-ar", str(RATE), "-",
    ]
    roh = subprocess.run(cmd, input=ganz.tobytes(), capture_output=True, check=True).stdout
    return np.frombuffer(roh, dtype="<i2").astype(np.float64) / 32768.0


def radio_codec_grit(x, ziel_rate=7800):
    """Simuliert echten digitalen Militär-Funk (schmale Bandbreite + leichte Quantisierung)."""
    schritt = max(1, int(round(RATE / ziel_rate)))
    # Sample-and-Hold-artige Funk-Rasterung, gemischt mit dem Signal für knackige Funk-Körnung
    gerastert = np.repeat(x[::schritt], schritt)[: len(x)]
    if len(gerastert) < len(x):
        gerastert = np.pad(gerastert, (0, len(x) - len(gerastert)))
    # Feine 7-Bit-Quantisierung für authentische Funk-Verfremdung
    stufen = 48.0
    quant = np.round(gerastert * stufen) / stufen
    return 0.58 * x + 0.42 * quant


def helm_kammresonanz(x, staerke=0.28):
    """Kurze metallische/dumpfe Innenraum-Resonanz (Gasmaske / schwerer Helm)."""
    out = x.copy()
    for ms, g in [(3.4, staerke), (7.1, -0.65 * staerke), (11.8, 0.35 * staerke)]:
        d = int(ms * 0.001 * RATE)
        if d < len(out):
            out[d:] += g * x[:-d]
    return out


def komprimiere(x, drive=3.6):
    """Kräftiger Funk-Kompressor mit asymmetrischer Transistor-Sättigung."""
    aktiv = np.abs(x) > 0.008
    rms = np.sqrt(np.mean(x[aktiv] ** 2)) if np.any(aktiv) else np.sqrt(np.mean(x * x) + 1e-12)
    y = x * (0.28 / max(rms, 1e-9))
    y = np.tanh((y + 0.14 * y * y) * drive) / np.tanh(drive)
    return y


def normiere(x, ziel_db=-14.5, max_spitze=0.88):
    aktiv = np.abs(x) > 0.006
    rms = np.sqrt(np.mean(x[aktiv] ** 2)) if np.any(aktiv) else np.sqrt(np.mean(x * x) + 1e-12)
    y = x * ((10.0 ** (ziel_db / 20.0)) / max(rms, 1e-9))
    spitze = np.max(np.abs(y))
    if spitze > max_spitze:
        y *= max_spitze / spitze
    fi = min(int(0.006 * RATE), len(y))
    fo = min(int(0.025 * RATE), len(y))
    y[:fi] *= np.linspace(0.0, 1.0, fi)
    y[-fo:] *= np.linspace(1.0, 0.0, fo)
    return y


def mache_funk_ruf(seg, static_mono, ffmpeg, pitch=0.82, helm=False, seed=42):
    rng = np.random.default_rng(seed)
    x = formant_pitch_shift(seg, pitch, ffmpeg)
    # Enger Militär-Funk-Bandpass (nimmt persönliche Stimm-Wärme & eigene Obertöne raus)
    lo, hi = (380.0, 2250.0) if helm else (500.0, 2750.0)
    x = eq_funk(x, lo_hz=lo, hi_hz=hi, praesenz_db=5.5 if not helm else 4.0)
    if helm:
        x = helm_kammresonanz(x, staerke=0.34)
    else:
        x = helm_kammresonanz(x, staerke=0.14)
    x = komprimiere(x, drive=4.6 if helm else 3.8)
    x = radio_codec_grit(x, ziel_rate=7200 if helm else 8400)

    # Einschalt-Squelch davor, Funkrauschen drunter, knackiges Abschalt-Squelch danach
    vor = int(0.055 * RATE)
    nach = int(0.088 * RATE)
    gesamt = vor + len(x) + nach
    out = np.zeros(gesamt, dtype=np.float64)
    out[vor : vor + len(x)] = x

    if static_mono is not None and len(static_mono) > gesamt + 100:
        off = int(rng.integers(0, len(static_mono) - gesamt))
        rausch = eq_funk(static_mono[off : off + gesamt], lo_hz=680.0, hi_hz=3100.0, praesenz_db=0.0)
        rausch = rausch / max(np.sqrt(np.mean(rausch * rausch) + 1e-12), 1e-6) * 0.16
        out += rausch * 0.34
        out[:vor] += rausch[:vor] * np.linspace(0.15, 1.45, vor)
        out[-nach:] += rausch[-nach:] * np.linspace(1.65, 0.0, nach) ** 1.4
        tk_len = int(0.026 * RATE)
        t = np.arange(tk_len) / RATE
        klick = 0.11 * np.sin(2.0 * np.pi * (1280.0 if not helm else 940.0) * t) * np.sin(np.pi * t / 0.026)
        out[vor + len(x) + int(0.008 * RATE) : vor + len(x) + int(0.008 * RATE) + tk_len] += klick

    out = eq_funk(out, lo_hz=lo, hi_hz=hi, praesenz_db=1.5)
    return normiere(out, ziel_db=-14.0, max_spitze=0.88)


def mache_schmerz_laut(seg, ffmpeg, pitch=0.80, helm=False):
    x = formant_pitch_shift(seg, pitch, ffmpeg)
    x = eq_natur(x, lo_hz=150.0 if not helm else 180.0, hi_hz=4400.0 if not helm else 2600.0)
    if helm:
        x = helm_kammresonanz(x, staerke=0.30)
    x = komprimiere(x, drive=2.6 if helm else 2.2)
    return normiere(x, ziel_db=-15.5, max_spitze=0.85)


def main():
    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg:
        raise RuntimeError("ffmpeg nicht im Suchpfad gefunden")
    if not QUELLE_1.exists():
        raise FileNotFoundError(f"Aufnahme 1 nicht gefunden: {QUELLE_1}")

    segs1 = erkenne_segmente(lies_mono(QUELLE_1, ffmpeg), pause_sek=0.45)
    print(f"Erkannte Segmente in {QUELLE_1.name}: {len(segs1)}")
    if len(segs1) < 15:
        raise RuntimeError(f"Erwartet wurden 15 Segmente in Aufnahme 1, gefunden: {len(segs1)}")

    segs2 = None
    if QUELLE_2.exists():
        segs2 = erkenne_segmente(lies_mono(QUELLE_2, ffmpeg), pause_sek=0.40)
        print(f"Erkannte Segmente in {QUELLE_2.name}: {len(segs2)}")
        if len(segs2) < 15:
            raise RuntimeError(f"Erwartet wurden 15 Segmente in Aufnahme 2, gefunden: {len(segs2)}")

    static_mono = lies_mono(STATIC_DATEI, ffmpeg) if STATIC_DATEI.exists() else None

    # Kontakt (7 Varianten: 3 erwachsene Söldner-Stimmen: Schwer 0.72-0.75, Soldat 0.79-0.83, Stürmer rau 0.87-0.90)
    kontakt_liste = [
        (segs1[0], 0.80, False, "T1: Contact"),
        (segs1[1], 0.74, True,  "T1: Hostile spotted (Helm)"),
        (segs1[2], 0.88, False, "T1: Eyes on target (Stürmer)"),
        (segs1[3], 0.72, True,  "T1: Target ahead (Schwer)"),
    ]
    if segs2:
        kontakt_liste += [
            (segs2[0], 0.83, False, "T2: Contact, contact"),
            (segs2[2], 0.89, False, "T2: Eyes on target, man (Stürmer)"),
            (segs2[3], 0.75, True,  "T2: Target ahead (Helm)"),
        ]
    for nr, (seg, pitch, helm, label) in enumerate(kontakt_liste, 1):
        out = ZIEL / f"gegner_funk_kontakt_{nr}.wav"
        wav = mache_funk_ruf(seg, static_mono, ffmpeg, pitch=pitch, helm=helm, seed=100 + nr * 13)
        schreibe_wav(out, wav)
        print(f"  -> {out.name:28s} ({len(wav)/RATE:.2f}s)  [{label}, formant={pitch:.2f}, helm={helm}]")

    # Granate (5 Varianten)
    granate_liste = [
        (segs1[4], 0.81, False, "T1: Frag out"),
        (segs1[5], 0.75, True,  "T1: Throwing grenade (Helm)"),
        (segs1[6], 0.72, True,  "T1: Grenade out (Schwer)"),
    ]
    if segs2:
        granate_liste += [
            (segs2[4], 0.88, False, "T2: Frag out (Stürmer)"),
            (segs2[6], 0.84, False, "T2: Grenade out"),
        ]
    for nr, (seg, pitch, helm, label) in enumerate(granate_liste, 1):
        out = ZIEL / f"gegner_funk_granate_{nr}.wav"
        wav = mache_funk_ruf(seg, static_mono, ffmpeg, pitch=pitch, helm=helm, seed=200 + nr * 17)
        schreibe_wav(out, wav)
        print(f"  -> {out.name:28s} ({len(wav)/RATE:.2f}s)  [{label}, formant={pitch:.2f}, helm={helm}]")

    # Schmerz / Treffer (8 Varianten: deutlich verstellt, erwachsen & rau, kein Wiedererkennen)
    schmerz_liste = [
        (segs1[7],  0.79, False, "T1: Ugh"),
        (segs1[8],  0.73, True,  "T1: Argh (Helm)"),
        (segs1[9],  0.87, False, "T1: Gah (Stürmer)"),
        (segs1[10], 0.75, True,  "T1: Ngh (Helm)"),
    ]
    if segs2:
        schmerz_liste += [
            (segs2[7],  0.82, False, "T2: Ugh"),
            (segs2[8],  0.72, True,  "T2: Argh (Schwer)"),
            (segs2[9],  0.84, False, "T2: Gah"),
            (segs2[10], 0.88, False, "T2: Mmh (Stürmer)"),
        ]
    for nr, (seg, pitch, helm, label) in enumerate(schmerz_liste, 1):
        out = ZIEL / f"gegner_schmerz_{nr}.wav"
        wav = mache_schmerz_laut(seg, ffmpeg, pitch=pitch, helm=helm)
        schreibe_wav(out, wav)
        print(f"  -> {out.name:28s} ({len(wav)/RATE:.2f}s)  [{label}, formant={pitch:.2f}, helm={helm}]")

    # Gefechts-Rufe (10 Varianten)
    kampf_liste = [
        (segs1[11], 0.80, False, "T1: Reloading"),
        (segs1[12], 0.88, False, "T1: Taking fire (Stürmer)"),
        (segs1[13], 0.73, True,  "T1: Move up (Schwer)"),
        (segs1[14], 0.82, False, "T1: Man down"),
    ]
    if segs2:
        kampf_liste += [
            (segs2[11], 0.76, True,  "T2: Reloading (Helm)"),
            (segs2[12], 0.81, False, "T2: I'm taking fire"),
            (segs2[13], 0.89, False, "T2: Move up (Stürmer)"),
            (segs2[14], 0.72, True,  "T2: Man down (Schwer)"),
        ]
    if QUELLE_3.exists():
        segs3 = erkenne_segmente(lies_mono(QUELLE_3, ffmpeg), pause_sek=0.40)
        print(f"Erkannte Segmente in {QUELLE_3.name}: {len(segs3)}")
        if len(segs3) >= 2:
            kampf_liste += [
                (segs3[0], 0.78, False, "T3: Taking effective fire"),
                (segs3[1], 0.74, True,  "T3: I'm taking effective fire (Helm)"),
            ]
    for nr, (seg, pitch, helm, label) in enumerate(kampf_liste, 1):
        out = ZIEL / f"gegner_funk_kampf_{nr}.wav"
        wav = mache_funk_ruf(seg, static_mono, ffmpeg, pitch=pitch, helm=helm, seed=300 + nr * 23)
        schreibe_wav(out, wav)
        print(f"  -> {out.name:28s} ({len(wav)/RATE:.2f}s)  [{label}, formant={pitch:.2f}, helm={helm}]")

    # Vorschau mit allen verarbeiteten Clips hintereinander
    pause = np.zeros(int(0.42 * RATE), dtype=np.float64)
    teile = []
    for pf in (
        [ZIEL / f"gegner_funk_kontakt_{i}.wav" for i in range(1, len(kontakt_liste) + 1)]
        + [ZIEL / f"gegner_funk_granate_{i}.wav" for i in range(1, len(granate_liste) + 1)]
        + [ZIEL / f"gegner_schmerz_{i}.wav" for i in range(1, len(schmerz_liste) + 1)]
        + [ZIEL / f"gegner_funk_kampf_{i}.wav" for i in range(1, len(kampf_liste) + 1)]
    ):
        teile.append(lies_mono(pf, ffmpeg))
        teile.append(pause)
    probe = WURZEL / "ergebnisse" / "stimmen_funk_vorschau.wav"
    probe.parent.mkdir(parents=True, exist_ok=True)
    schreibe_wav(probe, np.concatenate(teile))
    print(f"Vorschau (alle {len(kontakt_liste)+len(granate_liste)+len(schmerz_liste)+len(kampf_liste)}): {probe}")


if __name__ == "__main__":
    main()
