"""Bereitet die M5c-Schritt-13-Klänge (Umgebung, Musik-Kandidaten, Akzente, Gegner-Funk & Ausrüstung) auf.

Quelle sind die CC0-Rohdaten in `herunterladen\\m5c_schritt13\\` sowie `herunterladen\\kenney_rpg_audio\\`.
Ergebnis landet in `assets\\sounds\\`. Herkunft und Lizenz jeder Datei stehen in `assets\\LIZENZEN.md`.

Aufruf:  python werkzeuge\\sounds_schritt13.py            (alle Klänge)
         python werkzeuge\\sounds_schritt13.py --nur-musik  (nur die Menü-Musik neu schreiben)
Braucht Python 3, numpy und ffmpeg im Suchpfad.
"""
import shutil
import subprocess
import wave
from pathlib import Path

import numpy as np

WURZEL = Path(__file__).resolve().parent.parent
ROH = WURZEL / "herunterladen" / "m5c_schritt13"
KENNEY_RPG = WURZEL / "herunterladen" / "kenney_rpg_audio" / "inhalt" / "Audio"
ZIEL = WURZEL / "assets" / "sounds"
RATE = 48000


def finde_ffmpeg():
    pfad = shutil.which("ffmpeg")
    if not pfad:
        raise RuntimeError("ffmpeg nicht im Suchpfad gefunden")
    return pfad


def lies_ffmpeg(datei, ffmpeg, kanaele=2):
    cmd = [
        ffmpeg, "-nostdin", "-v", "error", "-i", str(datei),
        "-f", "s16le", "-ac", str(kanaele), "-ar", str(RATE), "-",
    ]
    roh = subprocess.run(cmd, capture_output=True, check=True).stdout
    daten = np.frombuffer(roh, dtype="<i2").astype(np.float64) / 32768.0
    return daten.reshape(-1, kanaele)


def schreibe_wav(datei, daten):
    if daten.ndim == 1:
        daten = daten[:, None]
    daten = np.clip(daten, -1.0, 1.0)
    ganz = np.round(daten * 32767.0).astype("<i2")
    with wave.open(str(datei), "wb") as w:
        w.setnchannels(daten.shape[1])
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(ganz.tobytes())


def schreibe_ogg(datei, daten, ffmpeg, qualitaet=4):
    if daten.ndim == 1:
        daten = daten[:, None]
    daten = np.clip(daten, -1.0, 1.0)
    ganz = np.round(daten * 32767.0).astype("<i2")
    cmd = [
        ffmpeg, "-nostdin", "-v", "error", "-y",
        "-f", "s16le", "-ac", str(daten.shape[1]), "-ar", str(RATE), "-i", "-",
        "-c:a", "libvorbis", "-q:a", str(qualitaet), str(datei),
    ]
    subprocess.run(cmd, input=ganz.tobytes(), check=True)


def fft_filter(daten, hochpass_hz=0.0, tiefpass_hz=0.0):
    n = daten.shape[0]
    freqs = np.fft.rfftfreq(n, d=1.0 / RATE)
    maske = np.ones_like(freqs)
    if hochpass_hz > 0.0:
        maske *= 1.0 / np.sqrt(1.0 + (hochpass_hz / np.maximum(freqs, 1.0)) ** 4)
    if tiefpass_hz > 0.0:
        maske *= 1.0 / np.sqrt(1.0 + (freqs / tiefpass_hz) ** 4)
    aus = np.zeros_like(daten)
    for k in range(daten.shape[1]):
        spec = np.fft.rfft(daten[:, k]) * maske
        aus[:, k] = np.fft.irfft(spec, n=n)
    return aus


def normiere_rms(daten, ziel_db=-16.0, max_spitze=0.92):
    aktiv = np.abs(daten) > 0.002
    rms = np.sqrt(np.mean(daten[aktiv] ** 2)) if np.any(aktiv) else np.sqrt(np.mean(daten ** 2) + 1e-12)
    if rms < 1e-9:
        return daten
    faktor = (10.0 ** (ziel_db / 20.0)) / rms
    aus = daten * faktor
    spitze = np.max(np.abs(aus))
    if spitze > max_spitze:
        aus *= max_spitze / spitze
    return aus


def nahtloser_loop(daten, dauer_sek, blende_sek=2.0, start_sek=0.0):
    """Schneidet ein Stück aus `daten` und überblendet Ende -> Anfang für knacksfreien Loop."""
    start = int(start_sek * RATE)
    n = int(dauer_sek * RATE)
    b = int(blende_sek * RATE)
    if start + n + b > daten.shape[0]:
        start = 0
        n = max(daten.shape[0] - b, int(2.0 * RATE))
        b = min(b, daten.shape[0] - n)
    kern = daten[start : start + n].copy()
    rest = daten[start + n : start + n + b]
    if b > 0 and rest.shape[0] == b:
        t = np.linspace(0.0, 0.5 * np.pi, b)[:, None]
        # Gleichleistungs-Überblendung (sin/cos) verhindert Lautstärke-Einbruch an der Naht
        kern[:b] = kern[:b] * np.sin(t) + rest * np.cos(t)
    return kern


def musik_loop(daten, anfang_sek, ende_sek, blende_sek=2.5, suche_sek=0.25):
    """Loop aus einem Musikstück, dessen Ende wie sein Anfang klingt (M5d, 24.11.2026).

    „Pondering the Cosmos“ endet mit demselben ruhigen Teil, mit dem es beginnt: Die Stelle `ende_sek` klingt weiter wie
    die Stelle `anfang_sek`. Der Loop ist das Stück dazwischen. Damit die Naht nicht zu hören ist, wird das Ende erst auf
    den Abtastwert genau so verschoben, dass die Wellenformen übereinander liegen, und dann wird das, was im Original
    hinter dem Ende kommt, über `blende_sek` in den Anfang des Loops überblendet.
    Liefert (loop, bericht).
    """
    a = int(anfang_sek * RATE)
    e0 = int(ende_sek * RATE)
    b = int(blende_sek * RATE)
    mono = daten.mean(axis=1)
    # Feinabgleich: Wo passt die Wellenform hinter dem Ende am besten auf die hinter dem Anfang?
    fenster = min(b, int(3.0 * RATE))
    muster = mono[a : a + fenster]
    bester, beste_k = e0, -2.0
    for versatz in range(-int(suche_sek * RATE), int(suche_sek * RATE) + 1):
        e = e0 + versatz
        if e + fenster > len(mono):
            break
        stueck = mono[e : e + fenster]
        k = float(np.dot(muster, stueck) / (np.linalg.norm(muster) * np.linalg.norm(stueck) + 1.0e-12))
        if k > beste_k:
            bester, beste_k = e, k
    e = bester
    if e + b > daten.shape[0]:
        b = daten.shape[0] - e
    kern = daten[a:e].copy()
    rest = daten[e : e + b]
    t = np.linspace(0.0, 1.0, b)[:, None]
    if beste_k > 0.6:
        # Fast dieselbe Wellenform: gerade Überblendung (die Summe bleibt gleich laut).
        kern[:b] = kern[:b] * t + rest * (1.0 - t)
        art = "gerade"
    else:
        # Ähnliche Musik, aber andere Wellenform: Gleichleistungs-Überblendung (kein Lautstärke-Einbruch).
        kern[:b] = kern[:b] * np.sin(0.5 * np.pi * t) + rest * np.cos(0.5 * np.pi * t)
        art = "gleiche Leistung"
    bericht = (f"Loop {a / RATE:.3f} s bis {e / RATE:.3f} s ({(e - a) / RATE:.3f} s), Wellenform-Übereinstimmung an der Naht "
               f"{beste_k:.3f}, Überblendung {b / RATE:.2f} s ({art})")
    return kern, bericht


def stinger_schneiden(daten, max_sek, fade_out_sek=0.85, ziel_db=-15.5):
    # Führende Stille knapp abschneiden
    energie = np.max(np.abs(daten), axis=1)
    idx = np.where(energie > 0.015)[0]
    anfang = max(0, int(idx[0]) - int(0.015 * RATE)) if len(idx) else 0
    ende = min(daten.shape[0], anfang + int(max_sek * RATE))
    aus = daten[anfang:ende].copy()
    fo = min(int(fade_out_sek * RATE), aus.shape[0] // 2)
    if fo > 0:
        aus[-fo:] *= np.linspace(1.0, 0.0, fo)[:, None] ** 1.6
    fi = min(int(0.008 * RATE), aus.shape[0])
    if fi > 0:
        aus[:fi] *= np.linspace(0.0, 1.0, fi)[:, None]
    return normiere_rms(aus, ziel_db=ziel_db, max_spitze=0.90)


def funk_squelch(static_mono, seed, doppel_piep=False):
    rng = np.random.default_rng(seed)
    dauer = 0.42 if doppel_piep else 0.30
    n = int(dauer * RATE)
    # Kurzer Ausschnitt aus dem CC0-Radio-Static
    off = int(rng.integers(0, max(1, len(static_mono) - n)))
    rauschen = static_mono[off : off + n].copy()
    rauschen = fft_filter(rauschen[:, None], hochpass_hz=520.0, tiefpass_hz=2900.0)[:, 0]
    t = np.arange(n) / RATE

    # Hüllkurve: kurzes Einschalt-Knacken -> kurzes Rauschen -> Abschalt-Squelch
    huell = np.exp(-t * (6.5 if not doppel_piep else 4.8))
    huell *= np.minimum(1.0, t / 0.006)
    huell *= np.minimum(1.0, (dauer - t) / 0.025)
    sig = rauschen * huell * 1.15

    # Dezenter Taktik-Funk-Quittungston (kurzer gefilterter Piep, kein schriller Piepton)
    if doppel_piep:
        for t0, f0 in [(0.015, 1480.0), (0.115, 1760.0)]:
            dt = t - t0
            m = (dt >= 0.0) & (dt < 0.055)
            env = np.sin(np.pi * dt[m] / 0.055)
            sig[m] += 0.24 * np.sin(2.0 * np.pi * f0 * dt[m]) * env
    else:
        f0 = float(rng.uniform(1180.0, 1360.0))
        dt = t - 0.012
        m = (dt >= 0.0) & (dt < 0.042)
        env = np.sin(np.pi * dt[m] / 0.042)
        sig[m] += 0.16 * np.sin(2.0 * np.pi * f0 * dt[m]) * env

    # Leichte Funk-Sättigung
    sig = np.tanh(sig * 2.2)
    sig = fft_filter(sig[:, None], hochpass_hz=420.0, tiefpass_hz=3100.0)[:, 0]
    return normiere_rms(sig[:, None], ziel_db=-16.0, max_spitze=0.86)


def baue_menue_musik(ffmpeg):
    """Menü- & Werkbank-Musik (Ammars Wahl: „Pondering the Cosmos“ von Ruskerdax, CC0).

    Bis zum 24.11.2026 war das ein 78-s-Ausschnitt vom Anfang. Der sprang am Ende mitten aus dem lauten Hauptteil zurück
    ins leise Intro (Ammar: „hört sich der Loop nicht richtig clean an“). Jetzt läuft fast das ganze Stück, und geloopt
    wird dort, wo es selbst wieder beim ruhigen Anfang ankommt (Stelle 285,2 s klingt weiter wie Stelle 2,1 s).
    """
    roh_m = lies_ffmpeg(ROH / "musik_b_pondering.mp3", ffmpeg, 2)
    roh_m = fft_filter(roh_m, hochpass_hz=28.0)
    # Lautstärke wie bisher: derselbe Verstärkungsfaktor, den der alte 78-s-Ausschnitt bekam (auf -17 dBFS normiert).
    alt = nahtloser_loop(roh_m, 78.0, blende_sek=3.0, start_sek=0.0)
    faktor = 10.0 ** (-17.0 / 20.0) / max(float(np.sqrt(np.mean(alt**2))), 1.0e-9)
    loop, bericht = musik_loop(roh_m, 2.1, 285.2, blende_sek=2.5)
    loop = loop * faktor
    # Der laute Schlussteil des Stücks hat etwas höhere Spitzen als der alte Ausschnitt: bis 0,97 bleibt alles unverändert
    # (so ist der Hauptteil genau so laut wie bisher), erst darüber wird leiser gedreht.
    spitze = float(np.max(np.abs(loop)))
    if spitze > 0.97:
        loop *= 0.97 / spitze
    schreibe_ogg(ZIEL / "musik_menue.ogg", loop, ffmpeg, qualitaet=3)
    print(f"musik_menue.ogg: {bericht}, Verstärkung {20.0 * np.log10(faktor):+.2f} dB, Spitze {min(spitze, 0.97):.2f}")


def main():
    ffmpeg = finde_ffmpeg()
    ZIEL.mkdir(parents=True, exist_ok=True)
    erzeugt = []
    # Nur die Menü-Musik neu schreiben (die anderen Klänge bleiben unangetastet): --nur-musik
    import sys

    if "--nur-musik" in sys.argv:
        baue_menue_musik(ffmpeg)
        return

    # 1. Umgebungs-Loops (3 nahtlose Stereo-OGG-Loops, nie Stille)
    # Reiner, trockener Außen-Wind (kein Musik-Pad, keine Melodie – sanfte gefilterte Luftströmung + leichte Böen)
    rng_w = np.random.default_rng(20261123)
    n_wind = int(16.5 * RATE)
    # Rosa/Braunes Rauschen (Stereo leicht dekorelliert für weiten Außenraum)
    weiss = rng_w.standard_normal((n_wind, 2))
    freqs = np.fft.rfftfreq(n_wind, d=1.0 / RATE)
    # 1/f^0.85 Spektrum + sanfter Luft-Bandpass (55 Hz bis 1250 Hz, keine schrillen Zischlaute, kein Sub-Wummern)
    form = (1.0 / np.maximum(freqs, 25.0) ** 0.85)
    form *= 1.0 / np.sqrt(1.0 + (55.0 / np.maximum(freqs, 1.0)) ** 4)
    form *= 1.0 / np.sqrt(1.0 + (freqs / 1150.0) ** 4)
    # Feine breite Luft-Welle um 240 Hz (klingt nach offenem Industriegelände)
    form *= 1.0 + 0.55 * np.exp(-0.5 * ((freqs - 240.0) / 140.0) ** 2)
    wind = np.zeros_like(weiss)
    for k in range(2):
        # 35 % gemeinsame Mitte + 65 % leichte Stereo-Breite
        roh_k = 0.35 * weiss[:, 0] + 0.65 * weiss[:, k]
        wind[:, k] = np.fft.irfft(np.fft.rfft(roh_k) * form, n=n_wind)
    # Langsame, unauffällige Wind-Böen (periodisch auf 14 s für nahtlosen Loop)
    t_w = np.arange(n_wind) / RATE
    boee_l = 0.78 + 0.16 * np.sin(2.0 * np.pi * t_w / 14.0) + 0.08 * np.sin(2.0 * np.pi * 2.0 * t_w / 14.0 + 1.1)
    boee_r = 0.78 + 0.16 * np.sin(2.0 * np.pi * t_w / 14.0 + 0.45) + 0.08 * np.sin(2.0 * np.pi * 2.0 * t_w / 14.0 + 1.9)
    wind[:, 0] *= boee_l
    wind[:, 1] *= boee_r
    wind_loop = normiere_rms(nahtloser_loop(wind, 14.0, blende_sek=2.5, start_sek=0.0), ziel_db=-24.0, max_spitze=0.55)
    schreibe_ogg(ZIEL / "umgebung_wind.ogg", wind_loop, ffmpeg, qualitaet=4)
    erzeugt.append("umgebung_wind.ogg")

    fabrik = lies_ffmpeg(ROH / "umgebung_fabrik.ogg", ffmpeg, 2)
    fabrik = fft_filter(fabrik, hochpass_hz=32.0, tiefpass_hz=1750.0)
    fabrik_loop = normiere_rms(nahtloser_loop(fabrik, 14.0, blende_sek=2.5, start_sek=10.0), ziel_db=-24.0, max_spitze=0.65)
    schreibe_ogg(ZIEL / "umgebung_industrie.ogg", fabrik_loop, ffmpeg, qualitaet=4)
    erzeugt.append("umgebung_industrie.ogg")

    amb1 = lies_ffmpeg(ROH / "sfx_loops" / "ambient_01.ogg", ffmpeg, 2)
    amb3 = lies_ffmpeg(ROH / "sfx_loops" / "ambient_03.ogg", ffmpeg, 2)
    # Beide kacheln auf 14 s und weich mischen -> ruhiger, hohler Hallen-Grundton
    n_h = int(14.5 * RATE)
    a1 = np.tile(amb1, (int(np.ceil(n_h / len(amb1))) + 1, 1))[:n_h]
    a3 = np.tile(amb3, (int(np.ceil(n_h / len(amb3))) + 1, 1))[:n_h]
    halle = fft_filter(0.62 * a1 + 0.38 * a3, hochpass_hz=30.0, tiefpass_hz=1100.0)
    halle_loop = normiere_rms(nahtloser_loop(halle, 12.0, blende_sek=2.2, start_sek=0.2), ziel_db=-24.0, max_spitze=0.65)
    schreibe_ogg(ZIEL / "umgebung_halle.ogg", halle_loop, ffmpeg, qualitaet=4)
    erzeugt.append("umgebung_halle.ogg")

    # 2. Menü- & Werkbank-Musik (Ammars Wahl: „Pondering the Cosmos“ von Ruskerdax, CC0)
    baue_menue_musik(ffmpeg)
    erzeugt.append("musik_menue.ogg")

    # 3. Musikalische Akzente (im Stil von „Pondering the Cosmos“ im Code erzeugt)
    def stereo_hall(x, decays=((0.031, 0.32), (0.047, -0.26), (0.073, 0.22), (0.111, 0.16), (0.163, -0.11))):
        out = x.copy()
        for ch in range(2):
            for dt, g in decays:
                d = int((dt + (0.004 if ch == 1 else 0.0)) * RATE)
                if d < len(out):
                    out[d:, ch] += g * x[:-d, ch]
        return out

    def analog_pad(freqs, dur, attack=0.18, release=1.4, detune=0.0035, bright_hz=1800.0):
        n = int(dur * RATE)
        t = np.arange(n) / RATE
        sig = np.zeros((n, 2), dtype=np.float64)
        for idx, f in enumerate(freqs):
            for side, df in [(0, -detune), (1, +detune)]:
                f1 = f * (1.0 + df * (1.0 + 0.3 * (idx % 2)))
                f2 = f * (1.0 - 0.5 * df)
                v = (1.00 * np.sin(2.0 * np.pi * f1 * t)
                     + 0.42 * np.sin(2.0 * np.pi * 2.0 * f1 * t + 0.4)
                     + 0.18 * np.sin(2.0 * np.pi * 3.0 * f2 * t + 1.1)
                     + 0.07 * np.sin(2.0 * np.pi * 5.0 * f1 * t + 2.0))
                sig[:, side] += v / len(freqs)
        env = np.minimum(1.0, t / max(attack, 0.005)) ** 1.3
        rel_start = max(0.0, dur - release)
        m = t > rel_start
        env[m] *= np.clip(1.0 - (t[m] - rel_start) / max(release, 0.01), 0.0, 1.0) ** 2.1
        sig *= env[:, None]
        return stereo_hall(fft_filter(sig, hochpass_hz=35.0, tiefpass_hz=bright_hz))

    # Welle geschafft A: kühler, moderner Taktik-Synth-Resolve passend zu Kandidat B
    n_w = int(2.9 * RATE)
    t_w = np.arange(n_w) / RATE
    welle = np.zeros((n_w, 2), dtype=np.float64)
    imp_f = 46.0 + 68.0 * np.exp(-t_w * 14.0)
    imp = np.sin(2.0 * np.pi * np.cumsum(imp_f) / RATE) * np.exp(-t_w * 3.8) * np.minimum(1.0, t_w / 0.008)
    welle += 0.55 * imp[:, None]
    p1 = analog_pad([146.83, 220.00, 293.66], 1.1, attack=0.04, release=0.75, bright_hz=1500.0)
    p2 = analog_pad([146.83, 220.00, 329.63, 440.00], 2.35, attack=0.14, release=1.55, bright_hz=2300.0)
    welle[: len(p1)] += 0.42 * p1
    off2 = int(0.42 * RATE)
    welle[off2 : off2 + len(p2)] += 0.65 * p2[: n_w - off2]
    t_g = np.maximum(0.0, t_w - 0.44)
    m_g = t_w >= 0.44
    glanz = np.zeros(n_w)
    glanz[m_g] = (0.65 * np.sin(2.0 * np.pi * 880.0 * t_g[m_g]) + 0.35 * np.sin(2.0 * np.pi * 1174.66 * t_g[m_g])) * np.exp(-t_g[m_g] * 4.2) * np.minimum(1.0, t_g[m_g] / 0.015)
    welle[:, 0] += 0.10 * glanz
    welle[:, 1] += 0.09 * np.roll(glanz, int(0.012 * RATE))
    schreibe_ogg(ZIEL / "akzent_welle.ogg", normiere_rms(stereo_hall(welle), ziel_db=-16.0, max_spitze=0.88), ffmpeg, qualitaet=4)
    erzeugt.append("akzent_welle.ogg")

    # Runde vorbei: dunkler Sub-Drop + tiefer, atmosphärischer Analog-Pad-Ausklang
    n_e = int(3.6 * RATE)
    t_e = np.arange(n_e) / RATE
    ende = np.zeros((n_e, 2), dtype=np.float64)
    drop_f = 34.0 + 52.0 * np.exp(-t_e * 2.4)
    drop = np.tanh(1.5 * np.sin(2.0 * np.pi * np.cumsum(drop_f) / RATE)) * np.exp(-t_e * 1.35) * np.minimum(1.0, t_e / 0.025)
    ende += 0.62 * drop[:, None]
    e1 = analog_pad([73.42, 110.00, 174.61, 220.00], 1.5, attack=0.06, release=1.0, detune=0.005, bright_hz=1100.0)
    e2 = analog_pad([65.41, 98.00, 146.83, 164.81], 2.9, attack=0.25, release=2.1, detune=0.006, bright_hz=820.0)
    ende[: len(e1)] += 0.45 * e1
    off_e = int(0.60 * RATE)
    ende[off_e : off_e + len(e2)] += 0.62 * e2[: n_e - off_e]
    ende = fft_filter(stereo_hall(ende), hochpass_hz=28.0, tiefpass_hz=1900.0)
    schreibe_ogg(ZIEL / "akzent_ende.ogg", normiere_rms(ende, ziel_db=-16.5, max_spitze=0.86), ffmpeg, qualitaet=4)
    erzeugt.append("akzent_ende.ogg")

    # 4. Gegner-Funk (Kontakt & Granate) aus CC0-Radio-Static
    static_mono = lies_ffmpeg(ROH / "funk_static.mp3", ffmpeg, 1)[:, 0]
    for i in range(1, 4):
        fn = f"gegner_funk_kontakt_{i}.wav"
        schreibe_wav(ZIEL / fn, funk_squelch(static_mono, 100 + i * 17, doppel_piep=False))
        erzeugt.append(fn)
    for i in range(1, 3):
        fn = f"gegner_funk_granate_{i}.wav"
        schreibe_wav(ZIEL / fn, funk_squelch(static_mono, 200 + i * 29, doppel_piep=True))
        erzeugt.append(fn)

    # 5. Gegner-Ausrüstungsklappern (aus Kenney RPG Audio CC0)
    klapper_paare = [
        ("clothBelt.ogg", "metalClick.ogg", 0.35),
        ("clothBelt2.ogg", "handleSmallLeather.ogg", 0.50),
        ("cloth2.ogg", "metalLatch.ogg", 0.25),
    ]
    for idx, (a_name, b_name, b_mix) in enumerate(klapper_paare, 1):
        sa = lies_ffmpeg(KENNEY_RPG / a_name, ffmpeg, 1)[:, 0]
        sb = lies_ffmpeg(KENNEY_RPG / b_name, ffmpeg, 1)[:, 0]
        n = min(max(len(sa), len(sb)), int(0.32 * RATE))
        mix = np.zeros(n, dtype=np.float64)
        mix[: min(n, len(sa))] += sa[: min(n, len(sa))]
        off = min(int(0.025 * RATE), max(0, n - len(sb)))
        k_len = min(len(sb), n - off)
        mix[off : off + k_len] += b_mix * sb[:k_len]
        mix = fft_filter(mix[:, None], hochpass_hz=260.0, tiefpass_hz=5500.0)
        fo = min(int(0.04 * RATE), n)
        mix[-fo:] *= np.linspace(1.0, 0.0, fo)[:, None]
        fn = f"gegner_ausruestung_{idx}.wav"
        schreibe_wav(ZIEL / fn, normiere_rms(mix, ziel_db=-20.0, max_spitze=0.75))
        erzeugt.append(fn)

    # 6. Vorläufige Gegner-Schmerzlaute (CC0 HaelDB, leicht Funk-/Helm-gefiltert;
    #    jederzeit ersetzbar durch Ammars eigene englische Aufnahmen via `werkzeuge\stimmen_verfremden.py`)
    grunt_ordner = ROH / "grunts" / "yelling sounds"
    for idx, gname in enumerate(["3grunt3.wav", "3grunt4.wav", "3grunt5.wav"], 1):
        g = lies_ffmpeg(grunt_ordner / gname, ffmpeg, 1)[:, 0]
        energie = np.abs(g)
        hits = np.where(energie > 0.02)[0]
        a = max(0, int(hits[0]) - int(0.01 * RATE)) if len(hits) else 0
        e = min(len(g), int(hits[-1]) + int(0.05 * RATE)) if len(hits) else len(g)
        e = min(e, a + int(0.45 * RATE))
        g = g[a:e].copy()
        # Dezenter taktischer Charakter (kein übertriebener Comic-Schrei)
        g = fft_filter(g[:, None], hochpass_hz=180.0, tiefpass_hz=4200.0)
        fi = min(int(0.008 * RATE), len(g))
        fo = min(int(0.04 * RATE), len(g))
        g[:fi] *= np.linspace(0.0, 1.0, fi)[:, None]
        g[-fo:] *= np.linspace(1.0, 0.0, fo)[:, None]
        fn = f"gegner_schmerz_{idx}.wav"
        schreibe_wav(ZIEL / fn, normiere_rms(g, ziel_db=-16.0, max_spitze=0.85))
        erzeugt.append(fn)

    print(f"Fertig: {len(erzeugt)} Dateien in {ZIEL}")
    for name in erzeugt:
        p = ZIEL / name
        print(f"  {name:30s} {p.stat().st_size / 1024:7.1f} KB")


if __name__ == "__main__":
    main()
