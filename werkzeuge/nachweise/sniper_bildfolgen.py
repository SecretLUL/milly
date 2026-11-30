"""Bilder fuer den Sniper-Einschub (L115A3): Werkbank mit verschiedenen Bauten und Bildfolgen aus deiner Sicht
(Repetieren, Nachladen, Chambern aus leer, Waffe ansehen, Zielfernrohr, Atem anhalten).
Jede Folge ist eine kurze Aufnahme mit festen Tasten. Braucht Pillow.
Aufruf: python -I werkzeuge\\nachweise\\sniper_bildfolgen.py <ausgabeordner> [nur: name]"""
import math
import subprocess
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

WURZEL = Path(__file__).resolve().parents[2]
AUS = Path(sys.argv[1]).resolve()
NUR = sys.argv[2] if len(sys.argv) > 2 else ""
PROGRAMM = WURZEL / "build/release/bin/milly.exe"
AUS.mkdir(parents=True, exist_ok=True)

FEUERN, ZIELEN, NACHLADEN, SPRINTEN, DUCKEN = 1 << 7, 1 << 8, 1 << 10, 1 << 6, 1 << 5
ANSEHEN = 1 << 20
SNIPER = "primaer=scharfschuetze"


def schrift(groesse):
    try:
        return ImageFont.truetype("segoeui.ttf", groesse)
    except OSError:
        return ImageFont.load_default()


def aufnahme(datei, szene, bau, takte, tasten, blick="0,0"):
    # Beim Abspielen gilt der Blick aus der Aufnahme (Bogenmaß), nicht --test-blick.
    gier, neigung = (math.radians(float(x)) for x in blick.split(","))
    zeilen = ["MILLY-AUFNAHME 2", f"szene {szene}", "saat 1", "takte_pro_sekunde 60", "werte 0", f"bau {bau}",
              f"takte {takte}", "# tasten gier neigung"]
    for t in range(takte):
        zeilen.append(f"{tasten(t)} {gier:.6f} {neigung:.6f}")
    datei.write_text("\n".join(zeilen) + "\n", encoding="utf-8")


def bild(name, auf, takt, extra, ort="0,0,4", blick="0,0", anzeige=False):
    ordner = AUS / "roh" / f"{name}_{takt}"
    args = [str(PROGRAMM), "--abspielen", str(auf), "--versteckt", "--schnell", "--stumm", "--aufloesung", "1280x720",
            "--test-ort", ort, "--test-blick", blick, "--screenshot-takt", str(takt), "--ende-takt", str(takt),
            "--ausgabe", str(ordner)] + extra
    if not anzeige:
        args.append("--test-ohne-anzeige")
    subprocess.run(args, cwd=WURZEL, capture_output=True, text=True, encoding="utf-8", errors="replace")
    return ordner / "screenshot.png"


def werkbank(name, bau):
    ordner = AUS / "roh" / f"werkbank_{name}"
    args = [str(PROGRAMM), "--szene", "schiessstand", "--test-werkbank", "--test-werkbank-waffe", "scharfschuetze",
            "--bau", bau, "--versteckt", "--stumm", "--aufloesung", "1600x900", "--ausgabe", str(ordner)]
    subprocess.run(args, cwd=WURZEL, capture_output=True, text=True, encoding="utf-8", errors="replace")
    return ordner / "werkbank_waffe.png"


def bogen(name, titel, pfade, beschriftungen, ausschnitt, spalten=4, breite=480, hoehe=270):
    zeilen = (len(pfade) + spalten - 1) // spalten
    out = Image.new("RGB", (spalten * breite, zeilen * hoehe + 40), (24, 24, 24))
    d = ImageDraw.Draw(out)
    f = schrift(20)
    d.text((12, 8), titel, fill=(240, 240, 240), font=f)
    for i, (p, text) in enumerate(zip(pfade, beschriftungen)):
        x, y = (i % spalten) * breite, 40 + (i // spalten) * hoehe
        if p.exists():
            b = Image.open(p).convert("RGB")
            w, h = b.size
            l, o, r, u = ausschnitt
            b = b.crop((round(w * l), round(h * o), round(w * r), round(h * u)))
            out.paste(b.resize((breite, hoehe)), (x, y))
        else:
            d.text((x + 10, y + 40), "fehlt", fill=(255, 80, 80), font=f)
        d.rectangle([x + 4, y + 4, x + 8 + 11 * len(text), y + 30], fill=(0, 0, 0))
        d.text((x + 8, y + 5), text, fill=(255, 230, 120), font=f)
    out.save(AUS / f"{name}.png")
    print(name, "fertig")


def folge(name, titel, szene, bau, gesamt, tasten, takte, start, ausschnitt=(0.25, 0.25, 1.0, 1.0), extra=(),
          ort="0,0,4", blick="0,0", anzeige=False, spalten=4):
    if NUR and NUR != name:
        return
    auf = AUS / f"aufnahme_{name}.txt"
    aufnahme(auf, szene, bau, gesamt, tasten, blick)
    pfade = [bild(name, auf, t, list(extra), ort, blick, anzeige) for t in takte]
    beschriftungen = [f"{'+' if t >= start else ''}{round((t - start) * 1000 / 60)} ms" for t in takte]
    bogen(name, titel, pfade, beschriftungen, ausschnitt, spalten)


def main():
    # --- Werkbank: verschiedene Bauten -------------------------------------------------
    if not NUR or NUR == "werkbank":
        bauten = [
            ("nackt", SNIPER, "nackt (8x-Zielfernrohr fest dran)"),
            ("voll", SNIPER + ";scharfschuetze:muendung=schalldaempfer,lauf=lauf_lang,unterlauf=zweibein,"
             "magazin=magazin_erweitert,munition=panzerbrechend,schaft=schaft_schwer,griff=griffband,"
             "seitenschiene=laser,abzug=match_abzug,kosmetik=tarn_sand,anhaenger=anhaenger_marke",
             "voll: Schalldämpfer, langer Lauf, Zweibein, 10er-Magazin ..."),
            ("eingeklappt", SNIPER + ";scharfschuetze:schaft=schaft_ohne,optik=rotpunkt,lauf=lauf_kurz",
             "Schaft eingeklappt, Rotpunkt, kurzer Lauf"),
            ("halbautomatik", SNIPER + ";scharfschuetze:umbau_kit=halbautomatik_umbau,optik=zf_4x,muendung=muendungsbremse",
             "Halbautomatik-Umbau, 4x, Mündungsbremse"),
            ("geradezug", SNIPER + ";scharfschuetze:umbau_kit=geradezug,optik=waermebild,schaft=schaft_leicht,"
             "kosmetik=tarn_gold", "Geradezug, Wärmebild, leichter Schaft, Gold"),
            ("tarn", SNIPER + ";scharfschuetze:kosmetik=tarn_flecken,unterlauf=zweibein,muendung=feuerdaempfer",
             "Flecktarn, Zweibein, Mündungsfeuerdämpfer"),
        ]
        pfade = [werkbank(n, b) for n, b, _ in bauten]
        bogen("werkbank", "L115A3 in der Werkbank", pfade, [t for _, _, t in bauten], (0.22, 0.32, 0.72, 0.62),
              spalten=2, breite=800, hoehe=430)

    # --- Aus deiner Sicht -------------------------------------------------------------
    # Repetieren aus der Hüfte: Schuss bei Takt 60.
    folge("repetieren", "Repetieren aus der Hüfte (Schuss bei 0 ms)", "schiessstand", SNIPER, 140,
          lambda t: FEUERN if t == 60 else 0, [58, 62, 70, 78, 86, 94, 102, 112], 60)
    # Nachladen (ein Schuss, dann R): mit einer Patrone im Lauf.
    folge("nachladen", "Nachladen mit einer Patrone im Lauf (R bei 0 ms)", "schiessstand", SNIPER, 400,
          lambda t: FEUERN if t == 40 else (NACHLADEN if t == 150 else 0), [150, 170, 185, 200, 215, 240, 270, 330], 150)
    # Aus leer: fünf Schüsse, dann lädt die Waffe von selbst nach (mit Chambern am Ende).
    def leer(t):
        return FEUERN if t in (20, 100, 180, 260, 340) else 0
    folge("nachladen_leer", "Nachladen aus leer: am Ende repetieren (Chambern)", "schiessstand", SNIPER, 700,
          leer, [390, 430, 470, 520, 592, 600, 610, 628], 407)
    # Waffe ansehen: rechte Seite mit dem Kammerstängel, dann die linke.
    folge("ansehen", "Waffe ansehen (Taste I)", "schiessstand", SNIPER, 260,
          lambda t: ANSEHEN if t == 30 else 0, [30, 60, 90, 110, 130, 160, 190, 222], 30, ausschnitt=(0.0, 0.0, 1.0, 1.0))
    # Zielfernrohr: auf die 100-m-Scheibe, mit Anzeige (Atem-Balken).
    folge("zielfernrohr", "Durchs 8x-Zielfernrohr: Zielen, Schuss, Repetieren (Bild ruckt leicht)", "schiessstand",
          SNIPER, 220, lambda t: ZIELEN | (FEUERN if t == 100 else 0), [40, 90, 102, 115, 130, 150, 170, 200], 100,
          ausschnitt=(0.0, 0.0, 1.0, 1.0), anzeige=True, ort="6,0,0", blick="178.85,-0.09")
    # Atem anhalten.
    folge("atem", "Atem anhalten im Visier (Umschalt ab 0 ms)", "schiessstand", SNIPER, 520,
          lambda t: ZIELEN | (SPRINTEN if t >= 120 else 0), [100, 125, 200, 290, 310, 360, 420, 500], 120,
          ausschnitt=(0.0, 0.0, 1.0, 1.0), anzeige=True, ort="6,0,0", blick="178.85,-0.09")


if __name__ == "__main__":
    main()
