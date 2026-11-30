"""Schneidet und verfremdet Ammars Boss-Sprachaufnahmen aus `herunterladen\\eigene_stimmen\\`
zu charakteristischen Mini-Boss- und VEX-Stimmen in `assets\\sounds\\` sowie Vorschau-WAVs in `ergebnisse\\`.

Aufruf:  python werkzeuge\\boss_stimmen_verfremden.py
"""
import shutil
import subprocess
import wave
from pathlib import Path

import numpy as np
from scipy import signal

WURZEL = Path(__file__).resolve().parent.parent
EIGENE_STIMMEN = WURZEL / "herunterladen" / "eigene_stimmen"
STATIC_DATEI = WURZEL / "herunterladen" / "m5c_schritt13" / "funk_static.mp3"
ZIEL = WURZEL / "assets" / "sounds"
VORSCHAU_ORDNER = WURZEL / "ergebnisse"
RATE = 48000


def lies_mono(datei: Path, ffmpeg: str) -> np.ndarray:
    """Liest eine beliebige Audiodatei via ffmpeg als normalisiertes 48-kHz-Mono-Array."""
    cmd = [
        ffmpeg, "-nostdin", "-v", "error", "-i", str(datei),
        "-f", "s16le", "-ac", "1", "-ar", str(RATE), "-",
    ]
    roh = subprocess.run(cmd, capture_output=True, check=True).stdout
    return np.frombuffer(roh, dtype="<i2").astype(np.float64) / 32768.0


def schreibe_wav(datei: Path, daten: np.ndarray) -> None:
    """Speichert ein Mono-Float-Signal als 16-Bit-PCM-WAV (48 kHz)."""
    datei.parent.mkdir(parents=True, exist_ok=True)
    daten = np.clip(daten, -1.0, 1.0)
    ganz = np.round(daten * 32767.0).astype("<i2")
    with wave.open(str(datei), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(ganz.tobytes())


def erkenne_segmente(
    x: np.ndarray,
    pause_sek: float = 0.45,
    rand_vor: float = 0.075,
    rand_nach: float = 0.095,
    schwelle_db: float = 16.0,
) -> list[np.ndarray]:
    """Erkennt Sprach-Segmente anhand der 20-ms-RMS-Hüllkurve über dem Grundrauschen."""
    win = int(0.02 * RATE)
    if len(x) < win:
        return []
    rms = np.array([np.sqrt(np.mean(x[i : i + win] ** 2) + 1e-12) for i in range(0, len(x) - win, win)])
    nf_db = 20.0 * np.log10(np.percentile(rms, 15))
    schwelle = max(10.0 ** ((nf_db + schwelle_db) / 20.0), 0.012)
    aktiv = rms > schwelle

    roh: list[list[float]] = []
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

    zusammen: list[list[float]] = []
    for a, b in roh:
        if zusammen and a - zusammen[-1][1] < pause_sek:
            zusammen[-1][1] = b
        else:
            zusammen.append([a, b])
    zusammen_clean = [(a, b) for a, b in zusammen if b - a >= 0.08]

    erg: list[np.ndarray] = []
    for a, b in zusammen_clean:
        i0 = max(0, int((a - rand_vor) * RATE))
        i1 = min(len(x), int((b + rand_nach) * RATE))
        erg.append(x[i0:i1].copy())
    return erg


def formant_pitch_shift(x: np.ndarray, faktor: float, ffmpeg: str) -> np.ndarray:
    """Verschiebt Stimmlage UND Formanten (Stimmtrakt-Größe) bei gleichbleibendem Sprechtempo."""
    if abs(faktor - 1.0) < 1e-3:
        return x.copy()
    daten = np.clip(x, -1.0, 1.0)
    ganz = np.round(daten * 32767.0).astype("<i2")
    neue_rate = max(12000, int(round(RATE * faktor)))

    # ffmpeg-atempo akzeptiert 0.5..2.0 pro Filterstufe; bei Bedarf kaskadieren
    ziel_tempo = 1.0 / faktor
    tempo_filter: list[str] = []
    while ziel_tempo > 1.85:
        tempo_filter.append("atempo=1.8500")
        ziel_tempo /= 1.85
    while ziel_tempo < 0.55:
        tempo_filter.append("atempo=0.5500")
        ziel_tempo /= 0.55
    tempo_filter.append(f"atempo={float(np.clip(ziel_tempo, 0.5, 2.0)):.4f}")

    filt = f"asetrate={neue_rate},aresample={RATE}," + ",".join(tempo_filter)
    cmd = [
        ffmpeg, "-nostdin", "-v", "error",
        "-f", "s16le", "-ac", "1", "-ar", str(RATE), "-i", "-",
        "-af", filt,
        "-f", "s16le", "-ac", "1", "-ar", str(RATE), "-",
    ]
    roh = subprocess.run(cmd, input=ganz.tobytes(), capture_output=True, check=True).stdout
    return np.frombuffer(roh, dtype="<i2").astype(np.float64) / 32768.0


def eq_bandpass_glocken(
    x: np.ndarray,
    lo_hz: float,
    hi_hz: float,
    glocken: list[tuple[float, float, float]],
    ordnung: int = 6,
) -> np.ndarray:
    """FFT-Bandpass (4./6. Ordnung) kombiniert mit parametrischen Glocken-Bändern (center_hz, breite_hz, gain_db)."""
    n = len(x)
    if n == 0:
        return x.copy()
    freqs = np.fft.rfftfreq(n, d=1.0 / RATE)
    maske = np.ones_like(freqs)
    if lo_hz > 0.0:
        maske /= np.sqrt(1.0 + (lo_hz / np.maximum(freqs, 1.0)) ** ordnung)
    if hi_hz > 0.0:
        maske /= np.sqrt(1.0 + (freqs / hi_hz) ** ordnung)
    for center_hz, breite_hz, gain_db in glocken:
        maske *= 10.0 ** ((gain_db / 20.0) * np.exp(-0.5 * ((freqs - center_hz) / breite_hz) ** 2))
    return np.fft.irfft(np.fft.rfft(x) * maske, n=n)


def kammresonanz(x: np.ndarray, taps: list[tuple[float, float]]) -> np.ndarray:
    """Kurze metallische/dumpfe Innenraum-Resonanz (Vollhelm, Gasmaske, Maske) aus (ms, gain)-Paaren."""
    out = x.copy()
    for ms, g in taps:
        d = int(ms * 0.001 * RATE)
        if 0 < d < len(out):
            out[d:] += g * x[:-d]
    return out


def komprimiere(x: np.ndarray, drive: float = 3.6) -> np.ndarray:
    """Kräftiger Sprach-Kompressor mit asymmetrischer Transistor-Sättigung."""
    aktiv = np.abs(x) > 0.008
    rms = np.sqrt(np.mean(x[aktiv] ** 2)) if np.any(aktiv) else np.sqrt(np.mean(x * x) + 1e-12)
    y = x * (0.28 / max(rms, 1e-9))
    return np.tanh((y + 0.14 * y * y) * drive) / np.tanh(drive)


def radio_codec_grit(x: np.ndarray, ziel_rate: int = 7800, mix: float = 0.42, stufen: float = 48.0) -> np.ndarray:
    """Simuliert digitalen Militär-Funk (schmale Abtast-Rasterung + leichte Quantisierung)."""
    schritt = max(1, int(round(RATE / ziel_rate)))
    gerastert = np.repeat(x[::schritt], schritt)[: len(x)]
    if len(gerastert) < len(x):
        gerastert = np.pad(gerastert, (0, len(x) - len(gerastert)))
    quant = np.round(gerastert * stufen) / stufen
    return (1.0 - mix) * x + mix * quant


def kurzer_hall(
    x: np.ndarray,
    taps_ms_gain: list[tuple[float, float]],
    dumpf_hz: float = 3200.0,
    wet: float = 0.24,
    nachlauf_sek: float = 0.26,
) -> np.ndarray:
    """Erzeugt einen kurzen, gefilterten Raum-/Masken-Hall und hängt eine Ausklingphase an."""
    nachlauf = int(nachlauf_sek * RATE)
    basis = np.pad(x, (0, nachlauf))
    hall = np.zeros_like(basis)
    for ms, gain in taps_ms_gain:
        d = int(ms * 0.001 * RATE)
        if 0 < d < len(hall):
            hall[d:] += gain * basis[:-d]
    sos = signal.butter(2, dumpf_hz / (0.5 * RATE), btype="low", output="sos")
    hall = signal.sosfilt(sos, hall)
    return basis + wet * hall


def normiere(x: np.ndarray, ziel_db: float = -13.5, max_spitze: float = 0.88) -> np.ndarray:
    """Normiert auf Ziel-RMS-Lautheit der aktiven Sprachanteile mit sauberer Spitze und Ein-/Ausblende."""
    aktiv = np.abs(x) > 0.006
    rms = np.sqrt(np.mean(x[aktiv] ** 2)) if np.any(aktiv) else np.sqrt(np.mean(x * x) + 1e-12)
    y = x * ((10.0 ** (ziel_db / 20.0)) / max(rms, 1e-9))
    spitze = np.max(np.abs(y))
    if spitze > max_spitze:
        y *= max_spitze / spitze
    fi = min(int(0.006 * RATE), len(y))
    fo = min(int(0.028 * RATE), len(y))
    if fi > 0:
        y[:fi] *= np.linspace(0.0, 1.0, fi)
    if fo > 0:
        y[-fo:] *= np.linspace(1.0, 0.0, fo)
    return y


def fuege_zusammen(seg_a: np.ndarray, seg_b: np.ndarray, pause_sek: float = 0.28) -> np.ndarray:
    """Verbindet zwei Sprachsegmente sauber mit einer definierten Pause dazwischen."""
    pause = np.zeros(int(pause_sek * RATE), dtype=np.float64)
    return np.concatenate([seg_a, pause, seg_b])


def ziehe_static(static_mono: np.ndarray | None, laenge: int, rng: np.random.Generator, lo_hz: float, hi_hz: float) -> np.ndarray:
    """Schneidet ein gefiltertes Funkrauschen aus static_mono (oder erzeugt Ersatzrauschen)."""
    if static_mono is not None and len(static_mono) > laenge + 100:
        off = int(rng.integers(0, len(static_mono) - laenge))
        rausch = static_mono[off : off + laenge].copy()
    else:
        rausch = rng.normal(0.0, 0.25, size=laenge)
    rausch = eq_bandpass_glocken(rausch, lo_hz=lo_hz, hi_hz=hi_hz, glocken=[])
    rms = np.sqrt(np.mean(rausch * rausch) + 1e-12)
    return rausch / max(rms, 1e-6)


# ---------------------------------------------------------------------------
# Boss-Stimmprofile
# ---------------------------------------------------------------------------

def verfremde_juggernaut(
    seg: np.ndarray,
    static_mono: np.ndarray | None,
    ffmpeg: str,
    seed: int = 101,
    tod: bool = False,
) -> np.ndarray:
    """Juggernaut: extrem tiefe Vollhelm-Stimme mit Rüstungs-Brustfundament und schwerem Funk."""
    rng = np.random.default_rng(seed)
    pitch = 0.66 if tod else 0.68

    haupt = formant_pitch_shift(seg, pitch, ffmpeg)
    sub_layer = formant_pitch_shift(seg, pitch * 0.78, ffmpeg)
    sub_layer = eq_bandpass_glocken(sub_layer, lo_hz=95.0, hi_hz=290.0, glocken=[], ordnung=4)
    if len(sub_layer) < len(haupt):
        sub_layer = np.pad(sub_layer, (0, len(haupt) - len(sub_layer)))
    else:
        sub_layer = sub_layer[: len(haupt)]

    x = haupt + 0.18 * sub_layer
    x = kammresonanz(x, [(2.8, 0.36), (6.2, -0.25), (10.7, 0.16), (15.1, -0.10)])
    x = eq_bandpass_glocken(
        x,
        lo_hz=190.0,
        hi_hz=2350.0,
        glocken=[(280.0, 120.0, 4.0), (820.0, 260.0, 2.5), (1500.0, 520.0, 5.0)],
    )
    x = komprimiere(x, drive=4.6)
    x = radio_codec_grit(x, ziel_rate=7000, mix=0.38, stufen=44.0)

    vor = int(0.065 * RATE)
    nach = int((0.18 if tod else 0.105) * RATE)
    gesamt = vor + len(x) + nach
    out = np.zeros(gesamt, dtype=np.float64)
    out[vor : vor + len(x)] = x

    rausch = ziehe_static(static_mono, gesamt, rng, lo_hz=520.0, hi_hz=2600.0) * 0.16
    out += rausch * 0.36
    out[:vor] += rausch[:vor] * np.linspace(0.20, 1.55, vor)
    if tod:
        # Abfallen der Funk-Verbindung beim Ausschalten
        t_nach = np.arange(nach) / RATE
        out[-nach:] += rausch[-nach:] * np.linspace(1.85, 0.0, nach) ** 1.2
        abfall = 0.09 * np.sin(2.0 * np.pi * (540.0 * np.exp(-t_nach * 11.0)) * t_nach) * np.exp(-t_nach * 9.0)
        out[-nach:] += abfall
    else:
        out[-nach:] += rausch[-nach:] * np.linspace(1.70, 0.0, nach) ** 1.4
        tk_len = int(0.028 * RATE)
        t = np.arange(tk_len) / RATE
        klick = 0.11 * np.sin(2.0 * np.pi * 740.0 * t) * np.sin(np.pi * t / 0.028)
        k_start = vor + len(x) + int(0.008 * RATE)
        out[k_start : k_start + tk_len] += klick

    out = eq_bandpass_glocken(out, lo_hz=185.0, hi_hz=2400.0, glocken=[(1450.0, 480.0, 1.5)])
    return normiere(out, ziel_db=-13.2, max_spitze=0.88)


def verfremde_pyromane(
    seg: np.ndarray,
    ffmpeg: str,
    seed: int = 201,
    tod: bool = False,
) -> np.ndarray:
    """Pyromane: hitzige, leicht körnige Gasmasken-Stimme mit dezentem Atemventil-Zischen."""
    rng = np.random.default_rng(seed)
    pitch = 0.82 if tod else 0.84

    x = formant_pitch_shift(seg, pitch, ffmpeg)
    x = kammresonanz(x, [(2.1, 0.42), (4.9, -0.30), (8.3, 0.18)])
    x = eq_bandpass_glocken(
        x,
        lo_hz=340.0,
        hi_hz=2550.0,
        glocken=[(1050.0, 300.0, 4.8), (2000.0, 550.0, 3.8)],
    )
    x = komprimiere(x, drive=4.8)
    x = radio_codec_grit(x, ziel_rate=8200, mix=0.28, stufen=52.0)

    vor = int(0.065 * RATE)
    nach = int(0.085 * RATE)
    gesamt = vor + len(x) + nach
    out = np.zeros(gesamt, dtype=np.float64)
    out[vor : vor + len(x)] = x

    # Dezentes Gasmasken-Atemventil-Zischen davor und danach
    zisch_vor = ziehe_static(None, vor, rng, lo_hz=1400.0, hi_hz=3600.0) * 0.085
    zisch_vor *= np.sin(np.pi * np.linspace(0.0, 1.0, vor)) ** 0.8
    out[:vor] += zisch_vor

    zisch_nach = ziehe_static(None, nach, rng, lo_hz=1400.0, hi_hz=3600.0) * (0.095 if tod else 0.085)
    zisch_nach *= np.linspace(1.0, 0.0, nach) ** 1.3
    out[-nach:] += zisch_nach

    return normiere(out, ziel_db=-13.5, max_spitze=0.88)


def verfremde_phantom(
    seg: np.ndarray,
    ffmpeg: str,
    tod: bool = False,
) -> np.ndarray:
    """Phantom: eiskalt, nah am Ohr ohne Funkrauschen, mit dunkler Schatten-Dopplung und Masken-Hall."""
    pitch = 0.84 if tod else 0.86

    haupt = formant_pitch_shift(seg, pitch, ffmpeg)
    schatten = formant_pitch_shift(seg, 0.72, ffmpeg)
    schatten = eq_bandpass_glocken(schatten, lo_hz=220.0, hi_hz=3200.0, glocken=[], ordnung=4)

    verzoegerung = int(0.013 * RATE)
    schatten_pad = np.zeros(max(len(haupt), len(schatten) + verzoegerung), dtype=np.float64)
    schatten_pad[verzoegerung : verzoegerung + len(schatten)] = schatten

    ziel_len = len(haupt)
    x = haupt + 0.24 * schatten_pad[:ziel_len]
    x = kammresonanz(x, [(1.7, 0.16), (3.9, -0.10)])
    x = eq_bandpass_glocken(
        x,
        lo_hz=160.0,
        hi_hz=5600.0,
        glocken=[(420.0, 180.0, -3.0), (3000.0, 950.0, 4.5)],
    )
    x = komprimiere(x, drive=2.3)
    x = kurzer_hall(
        x,
        taps_ms_gain=[(22.0, 0.42), (41.0, -0.32), (63.0, 0.26), (88.0, -0.20), (114.0, 0.15), (145.0, -0.11)],
        dumpf_hz=3000.0,
        wet=0.24,
        nachlauf_sek=0.28,
    )
    return normiere(x, ziel_db=-13.8, max_spitze=0.88)


def verfremde_techniker(
    seg: np.ndarray,
    static_mono: np.ndarray | None,
    ffmpeg: str,
    seed: int = 401,
    tod: bool = False,
) -> np.ndarray:
    """Techniker: kühler, sauberer Digital-Headset-Funk mit Daten-Piep und Taktik-Codec."""
    rng = np.random.default_rng(seed)
    pitch = 0.89 if tod else 0.91

    x = formant_pitch_shift(seg, pitch, ffmpeg)
    x = eq_bandpass_glocken(
        x,
        lo_hz=360.0,
        hi_hz=3500.0,
        glocken=[(1100.0, 320.0, 2.0), (2100.0, 750.0, 5.2)],
    )
    x = komprimiere(x, drive=3.4)
    x = radio_codec_grit(x, ziel_rate=9600, mix=0.38, stufen=56.0)

    vor = int(0.085 * RATE)
    nach = int((0.140 if tod else 0.095) * RATE)
    gesamt = vor + len(x) + nach
    out = np.zeros(gesamt, dtype=np.float64)
    out[vor : vor + len(x)] = x

    # Minimaler Digital-Funk-Teppich
    rausch = ziehe_static(static_mono, gesamt, rng, lo_hz=900.0, hi_hz=3400.0) * 0.045
    out += rausch * 0.45

    # Digitaler Doppel-Piep davor (1760 Hz -> 2349 Hz, je 20 ms)
    p_len = int(0.020 * RATE)
    tp = np.arange(p_len) / RATE
    env_p = np.sin(np.pi * tp / 0.020)
    piep1 = 0.09 * np.sin(2.0 * np.pi * 1760.0 * tp) * env_p
    piep2 = 0.09 * np.sin(2.0 * np.pi * 2349.0 * tp) * env_p
    out[int(0.012 * RATE) : int(0.012 * RATE) + p_len] += piep1
    out[int(0.038 * RATE) : int(0.038 * RATE) + p_len] += piep2

    if tod:
        # Abfallender Stör-Chirp (1480 Hz -> 420 Hz)
        c_len = int(0.110 * RATE)
        tc = np.arange(c_len) / RATE
        freq_c = 1480.0 - (1480.0 - 420.0) * (tc / 0.110)
        phase_c = 2.0 * np.pi * np.cumsum(freq_c) / RATE
        chirp = 0.10 * np.sin(phase_c) * np.linspace(1.0, 0.0, c_len)
        c_start = vor + len(x) + int(0.012 * RATE)
        out[c_start : c_start + c_len] += chirp
    else:
        # Sauberer Abschluss-Piep (1975 Hz -> 1480 Hz)
        e1_start = vor + len(x) + int(0.012 * RATE)
        e2_start = vor + len(x) + int(0.038 * RATE)
        out[e1_start : e1_start + p_len] += 0.08 * np.sin(2.0 * np.pi * 1975.0 * tp) * env_p
        out[e2_start : e2_start + p_len] += 0.08 * np.sin(2.0 * np.pi * 1480.0 * tp) * env_p

    out = eq_bandpass_glocken(out, lo_hz=340.0, hi_hz=3600.0, glocken=[])
    return normiere(out, ziel_db=-13.8, max_spitze=0.88)


def verfremde_vex(
    seg: np.ndarray,
    static_mono: np.ndarray | None,
    ffmpeg: str,
    seed: int = 501,
    tod: bool = False,
    overdrive: bool = False,
) -> np.ndarray:
    """Kommandant VEX: massiver 5,5-m-Mech-Außenlautsprecher mit Exo-Roboter-Schicht und Hallen-PA."""
    rng = np.random.default_rng(seed)
    pitch = 0.63 if tod else 0.65

    haupt = formant_pitch_shift(seg, pitch, ffmpeg)
    robot = formant_pitch_shift(seg, pitch * 0.80, ffmpeg)
    robot = kammresonanz(robot, [(4.2, 0.45), (8.9, -0.32), (14.4, 0.22)])
    t_rob = np.arange(len(robot)) / RATE
    robot *= 0.88 + 0.12 * np.sin(2.0 * np.pi * 68.0 * t_rob)
    robot = eq_bandpass_glocken(robot, lo_hz=140.0, hi_hz=2200.0, glocken=[], ordnung=4)
    if len(robot) < len(haupt):
        robot = np.pad(robot, (0, len(haupt) - len(robot)))
    else:
        robot = robot[: len(haupt)]

    x = haupt + 0.26 * robot
    x = eq_bandpass_glocken(
        x,
        lo_hz=115.0,
        hi_hz=3600.0,
        glocken=[(210.0, 110.0, 4.2), (1450.0, 520.0, 4.2), (2650.0, 700.0, 2.0)],
    )
    x = komprimiere(x, drive=4.6 if overdrive else 4.0)
    x = radio_codec_grit(x, ziel_rate=8800, mix=0.22, stufen=54.0)
    x = kurzer_hall(
        x,
        taps_ms_gain=[(32.0, 0.36), (64.0, -0.28), (102.0, 0.22), (142.0, -0.17), (186.0, 0.13), (230.0, -0.09)],
        dumpf_hz=2800.0,
        wet=0.24,
        nachlauf_sek=0.36,
    )

    vor = int(0.085 * RATE)
    nach = int((0.22 if tod else 0.04) * RATE)
    gesamt = vor + len(x) + nach
    out = np.zeros(gesamt, dtype=np.float64)
    out[vor : vor + len(x)] = x

    # Minimaler PA-Teppich + kurzes tiefes Einschalt-Impuls-Brummen (42 ms)
    rausch = ziehe_static(static_mono, gesamt, rng, lo_hz=380.0, hi_hz=2600.0) * 0.030
    out += rausch
    imp_len = int(0.042 * RATE)
    t_imp = np.arange(imp_len) / RATE
    freq_imp = 180.0 + (310.0 - 180.0) * (t_imp / 0.042)
    phase_imp = 2.0 * np.pi * np.cumsum(freq_imp) / RATE
    brumm = 0.08 * np.sin(phase_imp) * np.sin(np.pi * t_imp / 0.042)
    out[int(0.015 * RATE) : int(0.015 * RATE) + imp_len] += brumm

    if tod:
        # Dramatischer Reaktor-/PA-Ausfall-Abfall (360 Hz -> 75 Hz über 0,22 s) + Knistern
        t_tod = np.arange(nach) / RATE
        freq_tod = 360.0 * np.exp(-t_tod * 7.1)
        freq_tod = np.maximum(freq_tod, 75.0)
        phase_tod = 2.0 * np.pi * np.cumsum(freq_tod) / RATE
        ausfall = 0.14 * np.sin(phase_tod) * np.linspace(1.0, 0.0, nach) ** 1.1
        knister = ziehe_static(static_mono, nach, rng, lo_hz=600.0, hi_hz=3200.0) * 0.09 * np.linspace(1.0, 0.0, nach) ** 1.3
        out[-nach:] += ausfall + knister

    return normiere(out, ziel_db=-13.0, max_spitze=0.88)


# ---------------------------------------------------------------------------
# Verarbeitung & Vorschau-Erzeugung
# ---------------------------------------------------------------------------

def baue_vorschau(pfade: list[Path], ziel_wav: Path, ffmpeg: str, pause_sek: float = 0.55) -> None:
    """Fügt eine Liste fertiger WAV-Dateien mit Pausen zu einer Vorschau-WAV zusammen."""
    pause = np.zeros(int(pause_sek * RATE), dtype=np.float64)
    teile: list[np.ndarray] = []
    for pf in pfade:
        teile.append(lies_mono(pf, ffmpeg))
        teile.append(pause)
    if teile:
        schreibe_wav(ziel_wav, np.concatenate(teile))


def main() -> None:
    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg:
        raise RuntimeError("ffmpeg nicht im Suchpfad gefunden")

    static_mono = lies_mono(STATIC_DATEI, ffmpeg) if STATIC_DATEI.exists() else None
    erzeugte_pro_boss: dict[str, list[Path]] = {}

    # 1. Juggernaut (6 Clips)
    jug_src = EIGENE_STIMMEN / "juggernaut.wav"
    if jug_src.exists():
        segs = erkenne_segmente(lies_mono(jug_src, ffmpeg), pause_sek=0.90)
        print(f"Erkannte Segmente in {jug_src.name}: {len(segs)}")
        if len(segs) != 6:
            raise RuntimeError(f"Erwartet wurden 6 Segmente in {jug_src.name}, gefunden: {len(segs)}")
        jug_plan = [
            ("boss_juggernaut_spawn_1.wav", segs[0], False, "Spawn: Juggernaut deployed"),
            ("boss_juggernaut_minigun_1.wav", segs[1], False, "Minigun: Spinning up"),
            ("boss_juggernaut_minigun_2.wav", segs[2], False, "Minigun: Eat lead"),
            ("boss_juggernaut_kampf_1.wav", segs[3], False, "Kampf: Your bullets mean nothing"),
            ("boss_juggernaut_helm_1.wav", segs[4], False, "Helm ab: You'll pay for that"),
            ("boss_juggernaut_tod_1.wav", segs[5], True, "Tod: Systems failing"),
        ]
        erzeugte_pro_boss["juggernaut"] = []
        for idx, (dateiname, seg, tod, label) in enumerate(jug_plan, 1):
            wav = verfremde_juggernaut(seg, static_mono, ffmpeg, seed=100 + idx * 17, tod=tod)
            out = ZIEL / dateiname
            schreibe_wav(out, wav)
            erzeugte_pro_boss["juggernaut"].append(out)
            print(f"  -> {out.name:32s} ({len(wav)/RATE:.2f}s)  [{label}]")

    # 2. Pyromane (7 Rohsegmente -> 6 Clips)
    pyro_src = EIGENE_STIMMEN / "pyromane.wav"
    if pyro_src.exists():
        segs = erkenne_segmente(lies_mono(pyro_src, ffmpeg), pause_sek=0.45)
        print(f"Erkannte Segmente in {pyro_src.name}: {len(segs)}")
        if len(segs) != 7:
            raise RuntimeError(f"Erwartet wurden 7 Segmente in {pyro_src.name}, gefunden: {len(segs)}")
        tank_seg = fuege_zusammen(segs[4], segs[5], pause_sek=0.28)
        pyro_plan = [
            ("boss_pyro_spawn_1.wav", segs[0], False, "Spawn: Time to turn up the heat"),
            ("boss_pyro_flamme_1.wav", segs[1], False, "Flamme: Burn it all"),
            ("boss_pyro_granate_1.wav", segs[2], False, "Granate: Fire in the hole"),
            ("boss_pyro_granate_2.wav", segs[3], False, "Granate: Catch this"),
            ("boss_pyro_tank_1.wav", tank_seg, False, "Tank ab: My tank / sidearm"),
            ("boss_pyro_tod_1.wav", segs[6], True, "Tod: No, not like this"),
        ]
        erzeugte_pro_boss["pyromane"] = []
        for idx, (dateiname, seg, tod, label) in enumerate(pyro_plan, 1):
            wav = verfremde_pyromane(seg, ffmpeg, seed=200 + idx * 19, tod=tod)
            out = ZIEL / dateiname
            schreibe_wav(out, wav)
            erzeugte_pro_boss["pyromane"].append(out)
            print(f"  -> {out.name:32s} ({len(wav)/RATE:.2f}s)  [{label}]")

    # 3. Phantom (6 Clips)
    phan_src = EIGENE_STIMMEN / "phantom.wav"
    if phan_src.exists():
        segs = erkenne_segmente(lies_mono(phan_src, ffmpeg), pause_sek=0.45)
        print(f"Erkannte Segmente in {phan_src.name}: {len(segs)}")
        if len(segs) != 6:
            raise RuntimeError(f"Erwartet wurden 6 Segmente in {phan_src.name}, gefunden: {len(segs)}")
        phan_plan = [
            ("boss_phantom_spawn_1.wav", segs[0], False, "Spawn: You're already dead"),
            ("boss_phantom_teleport_1.wav", segs[1], False, "Teleport: Right behind you"),
            ("boss_phantom_teleport_2.wav", segs[2], False, "Teleport: Too slow"),
            ("boss_phantom_katana_1.wav", segs[3], False, "Katana: Fall"),
            ("boss_phantom_kampf_1.wav", segs[4], False, "Kampf: Try to keep up"),
            ("boss_phantom_tod_1.wav", segs[5], True, "Tod: Impossible"),
        ]
        erzeugte_pro_boss["phantom"] = []
        for dateiname, seg, tod, label in phan_plan:
            wav = verfremde_phantom(seg, ffmpeg, tod=tod)
            out = ZIEL / dateiname
            schreibe_wav(out, wav)
            erzeugte_pro_boss["phantom"].append(out)
            print(f"  -> {out.name:32s} ({len(wav)/RATE:.2f}s)  [{label}]")

    # 4. Techniker (5 Clips)
    tech_src = EIGENE_STIMMEN / "techniker.wav"
    if tech_src.exists():
        segs = erkenne_segmente(lies_mono(tech_src, ffmpeg), pause_sek=0.70)
        print(f"Erkannte Segmente in {tech_src.name}: {len(segs)}")
        if len(segs) != 5:
            raise RuntimeError(f"Erwartet wurden 5 Segmente in {tech_src.name}, gefunden: {len(segs)}")
        tech_plan = [
            ("boss_techniker_spawn_1.wav", segs[0], False, "Spawn: Deploying countermeasures"),
            ("boss_techniker_sentry_1.wav", segs[1], False, "Sentry: Sentry online"),
            ("boss_techniker_emp_1.wav", segs[2], False, "EMP: Killing their optics"),
            ("boss_techniker_drohne_1.wav", segs[3], False, "Drohne: Focus the target"),
            ("boss_techniker_tod_1.wav", segs[4], True, "Tod: Hardware compromised"),
        ]
        erzeugte_pro_boss["techniker"] = []
        for idx, (dateiname, seg, tod, label) in enumerate(tech_plan, 1):
            wav = verfremde_techniker(seg, static_mono, ffmpeg, seed=400 + idx * 23, tod=tod)
            out = ZIEL / dateiname
            schreibe_wav(out, wav)
            erzeugte_pro_boss["techniker"].append(out)
            print(f"  -> {out.name:32s} ({len(wav)/RATE:.2f}s)  [{label}]")

    # 5. Kommandant VEX (11 Rohsegmente -> 10 Clips; Take 2 von "Missiles away!" gewählt)
    vex_src = EIGENE_STIMMEN / "vex.wav"
    if not vex_src.exists():
        print(f"Hinweis: {vex_src.name} noch nicht vorhanden — VEX wird übersprungen.")
    else:
        segs = erkenne_segmente(lies_mono(vex_src, ffmpeg), pause_sek=0.85)
        print(f"Erkannte Segmente in {vex_src.name}: {len(segs)}")
        if len(segs) != 11:
            raise RuntimeError(f"Erwartet wurden 11 Segmente in {vex_src.name}, gefunden: {len(segs)}")
        vex_plan = [
            ("boss_vex_landung_1.wav", segs[0], False, False, "Landung: Commander Vex on the ground"),
            ("boss_vex_laser_1.wav", segs[1], False, False, "Laser/Mörser: Target locked"),
            ("boss_vex_phase2_1.wav", segs[2], False, False, "Phase 2: Purging armor"),
            ("boss_vex_raketen_1.wav", segs[4], False, False, "Raketen: Missiles away (Take 2)"),
            ("boss_vex_schild_1.wav", segs[5], False, False, "Schild: Shields at maximum"),
            ("boss_vex_stromausfall_1.wav", segs[6], False, False, "Blackout: Cutting the power"),
            ("boss_vex_phase3_1.wav", segs[7], False, True, "Phase 3: Overdrive engaged"),
            ("boss_vex_leibwaechter_1.wav", segs[8], False, False, "Leibwächter: Escort unit deploy"),
            ("boss_vex_modul_1.wav", segs[9], False, False, "Modul/Schildbruch: Critical hit"),
            ("boss_vex_tod_1.wav", segs[10], True, False, "Tod: Reactor failing, impossible"),
        ]
        erzeugte_pro_boss["vex"] = []
        for idx, (dateiname, seg, tod, overdrive, label) in enumerate(vex_plan, 1):
            wav = verfremde_vex(seg, static_mono, ffmpeg, seed=500 + idx * 29, tod=tod, overdrive=overdrive)
            out = ZIEL / dateiname
            schreibe_wav(out, wav)
            erzeugte_pro_boss["vex"].append(out)
            print(f"  -> {out.name:32s} ({len(wav)/RATE:.2f}s)  [{label}]")

    # Vorschau-WAVs bauen
    alle_pfade: list[Path] = []
    pause_boss = np.zeros(int(1.0 * RATE), dtype=np.float64)
    pause_clip = np.zeros(int(0.55 * RATE), dtype=np.float64)
    gesamt_teile: list[np.ndarray] = []

    for boss_name, pfade in erzeugte_pro_boss.items():
        einzel = VORSCHAU_ORDNER / f"boss_vorschau_{boss_name}.wav"
        baue_vorschau(pfade, einzel, ffmpeg, pause_sek=0.55)
        print(f"Einzel-Vorschau ({len(pfade)} Clips): {einzel}")
        alle_pfade.extend(pfade)
        for pf in pfade:
            gesamt_teile.append(lies_mono(pf, ffmpeg))
            gesamt_teile.append(pause_clip)
        gesamt_teile.append(pause_boss)

    if gesamt_teile:
        gesamt_wav = VORSCHAU_ORDNER / "boss_stimmen_vorschau.wav"
        schreibe_wav(gesamt_wav, np.concatenate(gesamt_teile))
        print(f"Gesamt-Vorschau ({len(alle_pfade)} Clips): {gesamt_wav}")


if __name__ == "__main__":
    main()
