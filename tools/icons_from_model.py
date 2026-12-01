# Zeichnet die Waffen-Symbole vom Waffenmodell des Spiels ab (M5d, Ammar 24.11.2026: „so gut es geht 1:1 an die
# Silhouette der Waffe halten“).
#
# Für jede Waffe: Das Spiel zeigt die nackte Waffe genau von der Seite (Lauf nach rechts, fast ohne Perspektive),
# einmal mit und einmal ohne Waffe. Der Unterschied der beiden Bilder ist der Umriss. Er wird nachgezogen, zu
# geraden Strecken vereinfacht und als SVG nach assets\icons\waffe_<kennung>.svg geschrieben (Löcher wie der
# Abzugsbügel bleiben offen). Zur Kontrolle wird das Symbol wieder ausgemalt und mit dem Bild des Modells
# verglichen (Deckung in Prozent), und ein Blatt mit Modell oben und Symbol unten entsteht.
#
#   python tools\icons_from_model.py                 alle Waffen
#   python tools\icons_from_model.py mp pistole      nur diese (Kennungen wie in weapons.toml)
#
# Kommt später eine Waffe dazu: ihre Kennung unten in WAFFEN eintragen und das Skript laufen lassen.
# Achtung: Das Skript überschreibt assets\icons\waffe_<kennung>.svg. Wer ein Symbol von Hand nachgebessert
# hat, lässt es für diese Waffe nicht noch einmal laufen.
# (Ohne Umlaute in den Meldungen, damit jede Konsole sie richtig zeigt.)
import os
import subprocess
import sys

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

WURZEL = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MILLY = os.path.join(WURZEL, "build", "release", "bin", "milly.exe")
AUS = os.path.join(WURZEL, "output", "symbole_aus_modell")
ZIEL = os.path.join(WURZEL, "assets", "icons")


def symbol_datei(kennung):
    """Dateiname zur Symbol-Kennung laut assets/icons/ids.toml (ohne Eintrag: Kennung als Dateiname)."""
    try:
        with open(os.path.join(ZIEL, "ids.toml"), encoding="utf-8") as f:
            for zeile in f:
                teile = zeile.split("=", 1)
                if len(teile) == 2 and teile[0].strip() == kennung:
                    return teile[1].strip().strip('"') + ".svg"
    except OSError:
        pass
    return kennung + ".svg"
WAFFEN = ["sturmgewehr", "mp", "schrotflinte", "pistole", "scharfschuetze", "lmg", "granatwerfer", "dmr", "sturmgewehr_leise",
          "deagle", "revolver", "aa12", "p90", "vector", "armbrust", "rpg", "flammenwerfer"]
FARBE = "#20252c"
HOEHE = 24.0   # Hoehe der Zeichenflaeche in SVG-Einheiten
RAND = 1.0     # freier Rand oben und unten


def rendere(kennung, nummer):
    """Laesst das Spiel die Vorlage zeichnen: 1 = mit Waffe, 2 = ohne."""
    ordner = os.path.join(AUS, f"{kennung}_{nummer}")
    os.makedirs(ordner, exist_ok=True)
    bild = os.path.join(ordner, "werkbank_waffe.png")
    if os.path.exists(bild):
        os.remove(bild)
    subprocess.run([MILLY, "--szene", "schiessstand", "--test-werkbank", "--test-werkbank-waffe", kennung,
                    "--test-waffenform", str(nummer), "--versteckt", "--stumm", "--fenster", "1920x1080",
                    "--aufloesung", "2560x1440", "--bauten", os.path.join(AUS, "bauten_leer.toml"), "--ausgabe", ordner],
                   cwd=WURZEL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
    if not os.path.exists(bild):
        raise SystemExit(f"FEHLER: kein Bild fuer {kennung} ({bild}). Ist das Spiel gebaut?")
    return np.asarray(Image.open(bild).convert("RGB")).astype(np.int16)


def maske_aus(mit, ohne):
    """Wo sich die beiden Bilder unterscheiden, ist die Waffe."""
    unterschied = np.abs(mit - ohne).sum(axis=2)
    maske = unterschied > 24
    # Haarfeine Spalten zwischen zwei Teilen schliessen, einzelne Bildpunkte entfernen.
    maske = ndimage.binary_closing(maske, structure=np.ones((3, 3), bool), iterations=2)
    marken, anzahl = ndimage.label(maske)
    if anzahl == 0:
        raise SystemExit("FEHLER: Im Bild ist keine Waffe zu sehen.")
    groessen = ndimage.sum(maske, marken, range(1, anzahl + 1))
    gross = groessen.max()
    behalten = np.zeros_like(maske)
    for nr, g in enumerate(groessen, start=1):
        if g >= 0.004 * gross:  # winzige Inseln (z. B. die Zeile "Bildrate") fallen weg
            behalten |= marken == nr
    # Nur Teile, die mit der Waffe zusammenhaengen oder dicht bei ihr liegen: alles weit weg ist kein Teil der Waffe.
    ys, xs = np.where(marken == (int(np.argmax(groessen)) + 1))
    y0, y1, x0, x1 = ys.min(), ys.max(), xs.min(), xs.max()
    rahmen = np.zeros_like(maske)
    rahmen[max(y0 - 60, 0):y1 + 60, max(x0 - 60, 0):x1 + 60] = True
    maske = behalten & rahmen
    # Kleine Loecher (Luecken zwischen zwei Quadern) fuellen; grosse (Abzugsbuegel, Schaft) bleiben offen.
    loecher, anzahl = ndimage.label(~maske)
    groessen = ndimage.sum(~maske, loecher, range(1, anzahl + 1))
    for nr, g in enumerate(groessen, start=1):
        if g < 0.0025 * maske.sum():
            maske |= loecher == nr
    return maske


def umrisse(maske):
    """Zieht die Raender der Maske nach: geschlossene Linienzuege entlang der Bildpunkt-Kanten."""
    m = np.pad(maske, 1)
    kanten = {}

    def merke(von, nach):
        kanten.setdefault(von, []).append(nach)

    ys, xs = np.where(m)
    for y, x in zip(ys.tolist(), xs.tolist()):
        if not m[y - 1, x]:
            merke((x, y), (x + 1, y))
        if not m[y, x + 1]:
            merke((x + 1, y), (x + 1, y + 1))
        if not m[y + 1, x]:
            merke((x + 1, y + 1), (x, y + 1))
        if not m[y, x - 1]:
            merke((x, y + 1), (x, y))
    zuege = []
    while kanten:
        start = next(iter(kanten))
        zug = [start]
        punkt = start
        vorher = None
        while True:
            ziele = kanten[punkt]
            if len(ziele) == 1 or vorher is None:
                nach = ziele.pop(0)
            else:
                # Zwei Bildpunkte beruehren sich nur an der Ecke: rechts abbiegen (dann bleiben es zwei Zuege).
                dx, dy = punkt[0] - vorher[0], punkt[1] - vorher[1]
                rechts = (punkt[0] - dy, punkt[1] + dx)
                nach = rechts if rechts in ziele else ziele[0]
                ziele.remove(nach)
            if not ziele:
                del kanten[punkt]
            vorher, punkt = punkt, nach
            if punkt == start:
                break
            zug.append(punkt)
        zuege.append(np.array(zug, dtype=float) - 1.0)  # der Rand von np.pad wieder ab
    return zuege


def flaeche(zug):
    x, y = zug[:, 0], zug[:, 1]
    return 0.5 * float(np.sum(x * np.roll(y, -1) - np.roll(x, -1) * y))


def vereinfache_offen(punkte, toleranz):
    """Douglas-Peucker fuer einen offenen Linienzug."""
    if len(punkte) < 3:
        return punkte
    a, b = punkte[0], punkte[-1]
    ab = b - a
    laenge = np.hypot(ab[0], ab[1])
    if laenge < 1e-9:
        abstand = np.hypot(punkte[:, 0] - a[0], punkte[:, 1] - a[1])
    else:
        abstand = np.abs(ab[0] * (punkte[:, 1] - a[1]) - ab[1] * (punkte[:, 0] - a[0])) / laenge
    i = int(np.argmax(abstand))
    if abstand[i] <= toleranz:
        return np.array([a, b])
    links = vereinfache_offen(punkte[:i + 1], toleranz)
    rechts = vereinfache_offen(punkte[i:], toleranz)
    return np.vstack([links[:-1], rechts])


def vereinfache(zug, toleranz):
    """Geschlossener Zug: an den zwei am weitesten entfernten Punkten teilen, beide Haelften vereinfachen."""
    i = int(np.argmin(zug[:, 0] + zug[:, 1]))
    j = int(np.argmax(zug[:, 0] + zug[:, 1]))
    if i > j:
        i, j = j, i
    eins = vereinfache_offen(zug[i:j + 1], toleranz)
    zwei = vereinfache_offen(np.vstack([zug[j:], zug[:i + 1]]), toleranz)
    return np.vstack([eins[:-1], zwei[:-1]])


def zeichne(kennung, toleranz=2.0):
    sys.setrecursionlimit(20000)
    mit = rendere(kennung, 1)
    ohne = rendere(kennung, 2)
    maske = maske_aus(mit, ohne)
    ys, xs = np.where(maske)
    x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
    mass = (HOEHE - 2.0 * RAND) / float(y1 - y0)
    breite = (x1 - x0) * mass + 2.0 * RAND

    zuege = []
    for zug in umrisse(maske):
        if abs(flaeche(zug)) < 40.0:
            continue
        einfach = vereinfache(zug, toleranz)
        if len(einfach) >= 3:
            zuege.append(einfach)

    teile = []
    for zug in zuege:
        punkte = [(RAND + (x - x0) * mass, RAND + (y - y0) * mass) for x, y in zug]
        teile.append("M" + " L".join(f"{x:.2f} {y:.2f}" for x, y in punkte) + " Z")
    svg = (f'<?xml version="1.0" encoding="UTF-8"?>\n'
           f'<!-- Milly icon "{os.path.splitext(symbol_datei(f"waffe_{kennung}"))[0]}". Traced from the in-game weapon model '
           f'(tools/icons_from_model.py). Monochrome: the game uses only the shape and tints it dynamically. -->\n'
           f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {breite:.2f} {HOEHE:.0f}" '
           f'width="{breite * 8:.0f}" height="{HOEHE * 8:.0f}">\n'
           f'<path fill="{FARBE}" fill-rule="evenodd" d="{" ".join(teile)}"/>\n</svg>\n')
    with open(os.path.join(ZIEL, symbol_datei(f"waffe_{kennung}")), "w", encoding="utf-8", newline="\n") as f:
        f.write(svg)

    # Kontrolle: das Symbol wieder ausmalen (gerade/ungerade wie im SVG) und mit der Maske vergleichen.
    probe = Image.new("1", (maske.shape[1], maske.shape[0]), 0)
    stift = ImageDraw.Draw(probe)
    for zug in sorted(zuege, key=lambda z: -abs(flaeche(z))):
        innen = flaeche(zug) < 0  # Loecher laufen andersherum
        stift.polygon([(float(x), float(y)) for x, y in zug], fill=0 if innen else 1)
    gemalt = np.asarray(probe).astype(bool)
    deckung = 100.0 * (gemalt & maske).sum() / max((gemalt | maske).sum(), 1)
    ecken = sum(len(z) for z in zuege)
    loecher = sum(1 for z in zuege if flaeche(z) < 0)
    print(f"waffe_{kennung}.svg: {ecken} Ecken, {loecher} Loecher, Seitenverhaeltnis {breite / HOEHE:.2f}, "
          f"Deckung mit dem Modell {deckung:.1f} %")
    ausschnitt = (max(x0 - 30, 0), max(y0 - 30, 0), min(x1 + 30, maske.shape[1]), min(y1 + 30, maske.shape[0]))
    return {"kennung": kennung, "modell": Image.fromarray(mit.astype(np.uint8)).crop(ausschnitt),
            "symbol": Image.fromarray((gemalt * 255).astype(np.uint8)).crop(ausschnitt), "deckung": deckung}


def blatt(output):
    """Ein Bild zur Kontrolle: je Waffe oben das Modell, darunter das Symbol."""
    breite = max(e["modell"].width for e in output) + 40
    hoehe = sum(2 * e["modell"].height + 30 for e in output) + 20
    bild = Image.new("RGB", (breite, hoehe), (20, 24, 29))
    y = 10
    for e in output:
        bild.paste(e["modell"], (20, y))
        y += e["modell"].height + 6
        symbol = Image.new("RGB", e["symbol"].size, (26, 32, 40))
        symbol.paste(Image.new("RGB", e["symbol"].size, (238, 240, 242)), mask=e["symbol"])
        bild.paste(symbol, (20, y))
        y += e["modell"].height + 24
    faktor = min(1.0, 1800.0 / breite)
    bild = bild.resize((int(breite * faktor), int(hoehe * faktor)))
    datei = os.path.join(AUS, "vorlage_und_symbol.png")
    bild.save(datei)
    print("Kontrollblatt:", datei)


if __name__ == "__main__":
    if not os.path.exists(MILLY):
        raise SystemExit(f"FEHLER: {MILLY} fehlt. Bitte zuerst tools\\build.bat laufen lassen.")
    os.makedirs(AUS, exist_ok=True)
    gewaehlt = sys.argv[1:] or WAFFEN
    output = [zeichne(k) for k in gewaehlt]
    blatt(output)
