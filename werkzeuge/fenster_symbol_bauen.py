# Baut darstellung\milly.ico (das Symbol von Milly.exe im Explorer und in der Taskleiste) aus assets\milly.svg.
#
# Aufruf (nach einer Aenderung an assets\milly.svg, danach neu bauen):
#   python werkzeuge\fenster_symbol_bauen.py
#
# Das Spiel selbst malt die SVG-Datei in sieben Groessen aus (dieselbe Bibliothek wie bei den anderen Symbolen),
# dieses Skript packt die Bilder in eine ICO-Datei. Das Fenster-Symbol im laufenden Spiel kommt direkt aus der
# SVG-Datei und braucht dieses Skript nicht.
import os
import subprocess
import sys

from PIL import Image

WURZEL = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MILLY = os.path.join(WURZEL, "build", "release", "bin", "milly.exe")
ORDNER = os.path.join(WURZEL, "ergebnisse", "symbol")
ZIEL = os.path.join(WURZEL, "darstellung", "milly.ico")
GROESSEN = [16, 24, 32, 48, 64, 128, 256]


def main():
    if not os.path.exists(MILLY):
        print("FEHLER: build\\release\\bin\\milly.exe fehlt. Bitte zuerst bauen.")
        return 2
    lauf = subprocess.run([MILLY, "--symbol-bilder", ORDNER], cwd=WURZEL)
    if lauf.returncode != 0:
        print("FEHLER: Das Spiel konnte die Bilder nicht schreiben.")
        return 1
    bilder = [Image.open(os.path.join(ORDNER, f"milly_{g}.png")).convert("RGBA") for g in GROESSEN]
    for bild, g in zip(bilder, GROESSEN):
        if bild.size != (g, g):
            print(f"FEHLER: milly_{g}.png hat die falsche Groesse {bild.size}.")
            return 1
    # Das groesste Bild zuerst; die uebrigen Groessen kommen aus den eigenen, scharf ausgemalten Bildern.
    bilder[-1].save(ZIEL, format="ICO", sizes=[(g, g) for g in GROESSEN], append_images=bilder[:-1], bitmap_format="bmp")
    print(f"Geschrieben: {ZIEL} ({os.path.getsize(ZIEL)} Bytes, Groessen {GROESSEN})")
    # Ein Blatt zum Ansehen: alle Groessen nebeneinander auf hellem und dunklem Grund.
    blatt = Image.new("RGBA", (sum(GROESSEN) + 12 * (len(GROESSEN) + 1), 2 * 256 + 36), (236, 236, 236, 255))
    dunkel = Image.new("RGBA", (blatt.width, 256 + 18), (32, 36, 42, 255))
    blatt.paste(dunkel, (0, 256 + 18))
    x = 12
    for bild in bilder:
        blatt.alpha_composite(bild, (x, 12 + 256 - bild.height))
        blatt.alpha_composite(bild, (x, 256 + 24 + 256 - bild.height))
        x += bild.width + 12
    blatt.save(os.path.join(ORDNER, "uebersicht.png"))
    print(f"Uebersicht: {os.path.join(ORDNER, 'uebersicht.png')}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
