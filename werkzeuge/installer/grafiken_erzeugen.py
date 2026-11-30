"""Erzeugt Windows-Icon und Wizard-Grafiken im Milly-Look für Inno Setup."""

from pathlib import Path
from PIL import Image, ImageDraw, ImageEnhance, ImageFont

WURZEL = Path(__file__).resolve().parents[2]
AUSGABE = Path(__file__).resolve().parent
VORSCHAU = WURZEL / "ergebnisse" / "installer_vorschau"

HINTERGRUND = (12, 16, 20)      # #0C1014
FLAECHE = (26, 33, 41)          # #1A2129
LINIE = (57, 67, 79)            # #39434F
AKZENT = (242, 169, 59)         # #F2A93B (Bernstein)
AKZENT_HELL = (255, 210, 122)   # #FFD27A
TEXT = (233, 236, 239)          # #E9ECEF
BLASS = (142, 153, 166)         # #8E99A6


def lade_schrift(name: str, groesse: int) -> ImageFont.FreeTypeFont:
    pfad = WURZEL / "assets" / "schriften" / name
    return ImageFont.truetype(str(pfad), groesse)


def zeichne_icon(groesse: int) -> Image.Image:
    """Erzeugt eine quadratische RGBA-Variante des Milly-Icons."""
    basis = 256
    img = Image.new("RGBA", (basis, basis), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    ecke = 46
    # Dunkler Hintergrund mit abgeschrägter Ecke unten rechts
    d.polygon(
        [(0, 0), (basis, 0), (basis, basis - ecke), (basis - ecke, basis), (0, basis)],
        fill=(*HINTERGRUND, 255),
    )

    # Innerer Rahmen + Schrägkanten-Dreieck in Bernstein
    d.line([(12, 12), (basis - 12, 12), (basis - 12, basis - ecke - 6)], fill=(*FLAECHE, 255), width=8)
    d.line([(12, 12), (12, basis - 12), (basis - ecke - 6, basis - 12)], fill=(*FLAECHE, 255), width=8)
    d.polygon([(basis - 4, basis - ecke - 4), (basis - 4, basis - 4), (basis - ecke - 4, basis - 4)], fill=(*AKZENT, 255))

    # Taktische Ecke oben links in Bernstein
    d.polygon([(12, 12), (58, 12), (58, 24), (24, 24), (24, 58), (12, 58)], fill=(*AKZENT, 255))

    # Scharfes weißes M-Signet
    d.polygon(
        [
            (54, 184),
            (54, 68),
            (84, 68),
            (128, 134),
            (172, 68),
            (202, 68),
            (202, 184),
            (172, 184),
            (172, 114),
            (136, 168),
            (120, 168),
            (84, 114),
            (84, 184),
        ],
        fill=(*TEXT, 255),
    )

    # Bernstein-Akzentstrich unter dem M
    d.rectangle([(98, 198), (158, 212)], fill=(*AKZENT, 255))

    if groesse != basis:
        return img.resize((groesse, groesse), Image.Resampling.LANCZOS)
    return img


def erzeuge_ico() -> None:
    groessen = [256, 128, 64, 48, 32, 24, 16]
    gross = zeichne_icon(256)
    ziel = AUSGABE / "milly.ico"
    gross.save(ziel, format="ICO", sizes=[(g, g) for g in groessen])
    gross.save(VORSCHAU / "icon_256.png", format="PNG")


def erzeuge_seitenbanner(breite: int, hoehe: int, dateiname: str) -> None:
    """Linkes Wizard-Seitenbanner (100 % = 164x314, 200 % = 328x628)."""
    skala = breite / 164.0
    img = Image.new("RGB", (breite, hoehe), HINTERGRUND)

    # Werkbank-Hintergrundbild dezent abdunkeln und mittig zuschneiden
    quelle_bg = WURZEL / "docs" / "bilder" / "hero_hauptmenue.webp"
    if quelle_bg.exists():
        with Image.open(quelle_bg) as bg:
            bg = bg.convert("RGB")
            ziel_verhaeltnis = breite / hoehe
            bg_verhaeltnis = bg.width / bg.height
            if bg_verhaeltnis > ziel_verhaeltnis:
                neue_breite = int(bg.height * ziel_verhaeltnis)
                links = int((bg.width - neue_breite) * 0.56)
                bg = bg.crop((links, 0, links + neue_breite, bg.height))
            else:
                neue_hoehe = int(bg.width / ziel_verhaeltnis)
                oben = int((bg.height - neue_hoehe) * 0.5)
                bg = bg.crop((0, oben, bg.width, oben + neue_hoehe))
            bg = bg.resize((breite, hoehe), Image.Resampling.LANCZOS)
            bg = ImageEnhance.Brightness(bg).enhance(0.28)
            img.paste(bg, (0, 0))

    # Dunkler Verlauf oben/unten + taktisches Gitter als Overlay
    overlay = Image.new("RGBA", (breite, hoehe), (0, 0, 0, 0))
    od = ImageDraw.Draw(overlay)
    for y in range(hoehe):
        t = y / max(1, hoehe - 1)
        alpha = int(175 - 65 * (1.0 - abs(2.0 * t - 1.0)))
        od.line([(0, y), (breite, y)], fill=(*HINTERGRUND, alpha))

    schritt = max(16, round(24 * skala))
    for x in range(0, breite, schritt):
        od.line([(x, 0), (x, hoehe)], fill=(*LINIE, 38), width=1)
    for y in range(0, hoehe, schritt):
        od.line([(0, y), (breite, y)], fill=(*LINIE, 38), width=1)

    img = Image.alpha_composite(img.convert("RGBA"), overlay).convert("RGB")
    d = ImageDraw.Draw(img)

    # Linker Bernstein-Balken + rechter feiner Trennstrich
    balken = max(4, round(5 * skala))
    d.rectangle([(0, 0), (balken, hoehe)], fill=AKZENT)
    d.line([(breite - 1, 0), (breite - 1, hoehe)], fill=LINIE, width=1)

    # Titel-Block oben
    f_titel = lade_schrift("Rajdhani-Bold.ttf", round(31 * skala))
    f_unter = lade_schrift("BarlowSemiCondensed-Medium.ttf", round(11.5 * skala))
    f_tag = lade_schrift("Rajdhani-Bold.ttf", round(10.5 * skala))

    px = round(16 * skala)
    py = round(24 * skala)
    d.text((px, py), "MILLY", font=f_titel, fill=TEXT)
    strich_y = py + round(36 * skala)
    d.rectangle([(px, strich_y), (px + round(44 * skala), strich_y + max(2, round(3 * skala)))], fill=AKZENT)
    d.text((px, strich_y + round(10 * skala)), "WINDOWS INSTALLER", font=f_tag, fill=AKZENT_HELL)

    # Unten: knappe Info-Kachel mit abgeschrägter Ecke
    unten_y = hoehe - round(62 * skala)
    d.line([(px, unten_y), (breite - px, unten_y)], fill=LINIE, width=1)
    d.text((px, unten_y + round(10 * skala)), "LOW-POLY PVE SHOOTER", font=f_tag, fill=TEXT)
    d.text((px, unten_y + round(25 * skala)), "C++20 · GPL-3.0 · AUTO-UPDATE", font=f_unter, fill=BLASS)

    ziel = AUSGABE / dateiname
    img.save(ziel, format="BMP")
    if skala >= 1.9:
        img.save(VORSCHAU / dateiname.replace(".bmp", ".png"), format="PNG")


def erzeuge_kopfbild(breite: int, hoehe: int, dateiname: str) -> None:
    """Kleines Kopfzeilen-Bild rechts oben (100 % = 55x58, 200 % = 110x116)."""
    quad = min(breite, hoehe)
    icon = zeichne_icon(quad)
    leinwand = Image.new("RGB", (breite, hoehe), FLAECHE)
    ox = (breite - quad) // 2
    oy = (hoehe - quad) // 2
    leinwand.paste(icon, (ox, oy), icon)

    ziel = AUSGABE / dateiname
    leinwand.save(ziel, format="BMP")
    if breite >= 100:
        leinwand.save(VORSCHAU / dateiname.replace(".bmp", ".png"), format="PNG")


def main() -> None:
    AUSGABE.mkdir(parents=True, exist_ok=True)
    VORSCHAU.mkdir(parents=True, exist_ok=True)
    erzeuge_ico()
    erzeuge_seitenbanner(164, 314, "wizard_seite.bmp")
    erzeuge_seitenbanner(328, 628, "wizard_seite_200.bmp")
    erzeuge_kopfbild(55, 58, "wizard_kopf.bmp")
    erzeuge_kopfbild(110, 116, "wizard_kopf_200.bmp")
    print("OK: Installer-Grafiken erzeugt in", AUSGABE)


if __name__ == "__main__":
    main()
