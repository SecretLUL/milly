# Waffen-Pruefbank (Waffen-Bau-Pipeline, Baustein 2).
#
# Ein einziger Aufruf erzeugt fuer jede Waffe in Milly:
#   - 6 kalibrierte Studio-Ansichten (Links, Rechts, Oben, Unten, Vorne, Schraeg-Nah)
#   - 1-cm-Koordinatenraster (exakte C++-Waffenkoordinaten z/y in cm) auf der linken Seitenansicht
#   - In-Game-Handhaltung (Ego-Perspektive) und ADS-Blick (Kimme/Korn bzw. Optik)
#   - Optional: Referenzbild-Overlay (halbtransparent) + farbiger Kontur-Diff + IoU-Deckung (%)
#   - Automatische Geometrie- & Skin-Pruefung (Inseln, Z-Fighting, Attachments, Haltungen)
#   - Ein uebersichtliches Kontaktblatt (pruefblatt_<kennung>.png)
#
# Ausserdem fuer Schritt (a) des 4-Schritte-Workflows:
#   python werkzeuge\waffe_pruefen.py --raster-vorlage bild.png --laenge-cm 82 [--ref-spiegeln]
#   -> legt ein Referenzbild massstabsgerecht auf ein beschriftetes 1-cm-Raster zum Ablesen der Mass-Tabelle.
#
# Beispiele:
#   python werkzeuge\waffe_pruefen.py sturmgewehr
#   python werkzeuge\waffe_pruefen.py sturmgewehr --bau "optik=holo,kosmetik=tarn_serien_energie"
#   python werkzeuge\waffe_pruefen.py armbrust --referenz referenz\armbrust.png
#   python werkzeuge\waffe_pruefen.py --raster-vorlage referenz\neue_waffe.png --laenge-cm 78
#
# Hinweis: Alle automatischen Aufrufe von milly.exe laufen strikt mit --versteckt --stumm --sandkasten.
# (Ohne Umlaute in den Konsolenmeldungen, damit jede Windows-Konsole sie sauber darstellt.)

import argparse
import json
import math
import os
import shutil
import subprocess
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage

WURZEL = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MILLY = os.path.join(WURZEL, "build", "release", "bin", "milly.exe")
STANDARD_AUS = os.path.join(WURZEL, "ergebnisse", "waffe_pruefen")

SEKUNDAER_WAFFEN = {"pistole", "deagle", "revolver", "granatwerfer", "armbrust", "rpg", "flammenwerfer"}
# Sonderwaffen (Grundgerüst 29.11.2026): eigene Modelle ohne Werkbank-Platz, z. B. die Minigun des Juggernaut-Anzugs.
# Die Studio-Ansichten gehen wie bei jeder Waffe; die In-Game-Handhaltung zeigt das Spiel erst mit dem Anzug
# (Gruppe „juggernaut“), deshalb wird Schritt 2 bei Sonderwaffen übersprungen.
SONDERWAFFEN = {"minigun"}
TASTE_ZIELEN = 1 << 8        # 256
TASTE_WAFFE_2 = 1 << 18      # 262144


def lade_schrift(groesse, fett=False):
    kandidaten = []
    if fett:
        kandidaten += [
            os.path.join(WURZEL, "assets", "schriften", "Inter-Bold.ttf"),
            os.path.join(WURZEL, "assets", "schriften", "Inter-SemiBold.ttf"),
            r"C:\Windows\Fonts\segoeuib.ttf",
            r"C:\Windows\Fonts\arialbd.ttf",
            r"C:\Windows\Fonts\consolab.ttf",
        ]
    kandidaten += [
        os.path.join(WURZEL, "assets", "schriften", "Inter-Regular.ttf"),
        r"C:\Windows\Fonts\segoeui.ttf",
        r"C:\Windows\Fonts\arial.ttf",
        r"C:\Windows\Fonts\consola.ttf",
    ]
    for pfad in kandidaten:
        if os.path.exists(pfad):
            try:
                return ImageFont.truetype(pfad, groesse)
            except OSError:
                pass
    return ImageFont.load_default()


def pruefe_milly_exe():
    if not os.path.exists(MILLY):
        raise SystemExit(
            f"FEHLER: {MILLY} nicht gefunden. Bitte zuerst bauen (z. B. werkzeuge\\bauen.bat release --ohne-linux --ohne-nas)."
        )


def normalisiere_bau(kennung, bau_text):
    """Erzeugt einen gueltigen --bau-String fuer Loadout + gewuenschte Waffe."""
    platz = "sekundaer" if kennung in SEKUNDAER_WAFFEN else "primaer"
    if kennung in SONDERWAFFEN:
        return "primaer=sturmgewehr"  # Sonderwaffen haben keinen Bau; die Prüfbank zeigt sie über --test-werkbank-waffe
    if not bau_text or bau_text.strip() in ("", "-"):
        return f"{platz}={kennung}"
    t = bau_text.strip()
    # Bereits vollstaendiges Loadout?
    if any(p in t for p in ("primaer=", "sekundaer=", "spezial=")):
        return t
    # Schon mit Waffenkennung prefixiert (z. B. sturmgewehr:optik=holo)?
    if ":" in t.split(";")[0]:
        return f"{platz}={kennung};{t}"
    # Kurzform (z. B. "optik=holo,kosmetik=tarn_gold")
    return f"{platz}={kennung};{kennung}:{t}"


def starte_milly(args):
    befehl = [MILLY] + args
    res = subprocess.run(befehl, cwd=WURZEL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if res.returncode != 0:
        print(res.stdout)
        raise SystemExit(f"FEHLER: milly.exe beendet mit Code {res.returncode}")
    return res.stdout


def berechne_3d_maske(links_pfad, leer_pfad):
    """Exakte Silhouette der 3D-Waffe aus links minus leer."""
    mit = np.asarray(Image.open(links_pfad).convert("RGB"), dtype=np.int16)
    ohne = np.asarray(Image.open(leer_pfad).convert("RGB"), dtype=np.int16)
    diff = np.abs(mit - ohne).sum(axis=2)
    maske = diff > 18
    maske = ndimage.binary_closing(maske, structure=np.ones((3, 3), bool), iterations=1)
    marken, anzahl = ndimage.label(maske)
    if anzahl == 0:
        return maske
    groessen = ndimage.sum(maske, marken, range(1, anzahl + 1))
    max_g = groessen.max()
    sauber = np.zeros_like(maske)
    for nr, g in enumerate(groessen, start=1):
        if g >= 0.002 * max_g:
            sauber |= marken == nr
    return sauber


def segmentiere_referenz(bild_pfad, spiegeln=False, feste_schwelle=0.0):
    """Laedt ein Referenzbild und extrahiert (RGBA-Bild, bool-Maske) der Waffe."""
    im = Image.open(bild_pfad).convert("RGBA")
    if spiegeln:
        im = im.transpose(Image.FLIP_LEFT_RIGHT)
    arr = np.asarray(im)
    alpha = arr[:, :, 3]

    # Fall 1: echtes transparentes PNG
    if alpha.min() < 240 and (alpha < 128).mean() > 0.05:
        maske = alpha > 40
    else:
        # Fall 2: deckender Hintergrund -> Randfarbe bestimmen (Median der 4 Bildraender)
        rgb = arr[:, :, :3].astype(np.float32)
        h, w, _ = rgb.shape
        rand_px = np.concatenate([
            rgb[0, :, :], rgb[h - 1, :, :], rgb[:, 0, :], rgb[:, w - 1, :]
        ], axis=0)
        bg = np.median(rand_px, axis=0)
        abstand = np.linalg.norm(rgb - bg[None, None, :], axis=2)
        if feste_schwelle > 0.0:
            schwelle = float(feste_schwelle)
        else:
            # Dynamische Schwelle: mindestens 22 RGB-Abstand, begrenzt gegen leichtes Rauschen
            rand_abstand = np.linalg.norm(rand_px - bg[None, :], axis=1)
            schwelle = max(22.0, min(95.0, float(np.percentile(rand_abstand, 95)) * 1.45 + 10.0))
        vordergrund = abstand > schwelle
        # Flood-Fill des Hintergrunds vom Rand aus, damit helle Bereiche INNERHALB der Waffe erhalten bleiben
        hintergrund_kandidat = ~vordergrund
        samen = np.zeros_like(hintergrund_kandidat)
        samen[0, :] = hintergrund_kandidat[0, :]
        samen[-1, :] = hintergrund_kandidat[-1, :]
        samen[:, 0] = hintergrund_kandidat[:, 0]
        samen[:, -1] = hintergrund_kandidat[:, -1]
        aussen_bg = ndimage.binary_propagation(samen, mask=hintergrund_kandidat)
        maske = ~aussen_bg

    # Rauschen entfernen und groesste relevante Komponenten behalten
    maske = ndimage.binary_opening(maske, structure=np.ones((3, 3), bool), iterations=1)
    maske = ndimage.binary_closing(maske, structure=np.ones((3, 3), bool), iterations=1)
    marken, anzahl = ndimage.label(maske)
    if anzahl > 0:
        groessen = ndimage.sum(maske, marken, range(1, anzahl + 1))
        max_g = groessen.max()
        sauber = np.zeros_like(maske)
        for nr, g in enumerate(groessen, start=1):
            if g >= 0.008 * max_g:
                sauber |= marken == nr
        maske = sauber

    # RGBA mit bereinigtem Alpha zurueckgeben
    out_arr = arr.copy()
    out_arr[:, :, 3] = np.where(maske, 255, 0).astype(np.uint8)
    return Image.fromarray(out_arr, mode="RGBA"), maske


def zeichne_cm_raster(bild, px_pro_cm, ursprung_x, ursprung_y, aabb_min_cm=None, aabb_max_cm=None, titel_info=None):
    """Zeichnet ein exaktes 1-cm-Koordinatenraster (C++-Waffenraum: z nach rechts, y nach oben)."""
    basis = bild.convert("RGBA")
    w, h = basis.size
    overlay = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    draw = ImageDraw.Draw(overlay)
    font_s = lade_schrift(max(12, int(h * 0.015)), fett=False)
    font_b = lade_schrift(max(14, int(h * 0.018)), fett=True)

    # Grenzen in cm berechnen
    z_min_cm = int(math.floor(-ursprung_x / px_pro_cm))
    z_max_cm = int(math.ceil((w - ursprung_x) / px_pro_cm))
    y_min_cm = int(math.floor((ursprung_y - h) / px_pro_cm))
    y_max_cm = int(math.ceil(ursprung_y / px_pro_cm))

    # 1-cm-Hilfslinien (nur wenn Abstand >= 5 px, sonst 2-cm-Schritt)
    fein_schritt = 1 if px_pro_cm >= 5.0 else 2
    for z in range(z_min_cm, z_max_cm + 1):
        x = int(round(ursprung_x + z * px_pro_cm))
        if x < 0 or x >= w:
            continue
        if z == 0:
            draw.line([(x, 0), (x, h)], fill=(255, 195, 65, 185), width=2)
        elif z % 5 == 0:
            draw.line([(x, 0), (x, h)], fill=(130, 200, 255, 105), width=1)
        elif z % fein_schritt == 0:
            draw.line([(x, 0), (x, h)], fill=(180, 210, 235, 42), width=1)

    for y in range(y_min_cm, y_max_cm + 1):
        py = int(round(ursprung_y - y * px_pro_cm))
        if py < 0 or py >= h:
            continue
        if y == 0:
            draw.line([(0, py), (w, py)], fill=(255, 195, 65, 185), width=2)
        elif y % 5 == 0:
            draw.line([(0, py), (w, py)], fill=(130, 200, 255, 105), width=1)
        elif y % fein_schritt == 0:
            draw.line([(0, py), (w, py)], fill=(180, 210, 235, 42), width=1)

    # 5-cm-Achsenbeschriftung (unten = z in cm, links = y in cm)
    beschriftung_schritt = 5 if px_pro_cm * 5 >= 32 else 10
    for z in range(z_min_cm, z_max_cm + 1):
        if z % beschriftung_schritt != 0:
            continue
        x = int(round(ursprung_x + z * px_pro_cm))
        if 38 <= x <= w - 34:
            farbe = (255, 215, 95, 245) if z == 0 else (200, 225, 248, 220)
            draw.text((x + 3, h - 24), f"{z:+d}" if z != 0 else "z=0", fill=farbe, font=font_s)

    for y in range(y_min_cm, y_max_cm + 1):
        if y % beschriftung_schritt != 0:
            continue
        py = int(round(ursprung_y - y * px_pro_cm))
        if 28 <= py <= h - 32:
            farbe = (255, 215, 95, 245) if y == 0 else (200, 225, 248, 220)
            draw.text((8, py - 15), f"{y:+d}" if y != 0 else "y=0", fill=farbe, font=font_s)

    # AABB-Masspfeile (Gesamtlaenge & Gesamthoehe)
    if aabb_min_cm is not None and aabb_max_cm is not None:
        x0 = ursprung_x + aabb_min_cm[2] * px_pro_cm
        x1 = ursprung_x + aabb_max_cm[2] * px_pro_cm
        y0 = ursprung_y - aabb_max_cm[1] * px_pro_cm
        y1 = ursprung_y - aabb_min_cm[1] * px_pro_cm
        draw.rectangle([x0, y0, x1, y1], outline=(105, 240, 155, 160), width=1)
        laenge_cm = aabb_max_cm[2] - aabb_min_cm[2]
        hoehe_cm = aabb_max_cm[1] - aabb_min_cm[1]
        draw.text((x0 + 4, max(6, y0 - 22)), f"L = {laenge_cm:.1f} cm  |  H = {hoehe_cm:.1f} cm",
                  fill=(130, 250, 175, 240), font=font_b)

    # Massstabsbalken 10 cm oben rechts
    balken_px = int(round(10.0 * px_pro_cm))
    if 30 <= balken_px <= w // 3:
        bx1 = w - 24
        bx0 = bx1 - balken_px
        by = 38
        label = "10 cm (1 Raster = 1 cm)"
        bbox = draw.textbbox((0, 0), label, font=font_s)
        lw = bbox[2] - bbox[0]
        box_x0 = min(bx0, bx1 - lw) - 8
        draw.rectangle([box_x0, by - 26, bx1 + 8, by + 10], fill=(16, 20, 26, 185))
        draw.text((bx1 - lw, by - 23), label, fill=(240, 245, 250, 245), font=font_s)
        draw.line([(bx0, by), (bx1, by)], fill=(245, 248, 252, 245), width=3)
        draw.line([(bx0, by - 5), (bx0, by + 5)], fill=(245, 248, 252, 245), width=2)
        draw.line([(bx1, by - 5), (bx1, by + 5)], fill=(245, 248, 252, 245), width=2)

    if titel_info:
        draw.rectangle([10, 8, 10 + 540, 34], fill=(16, 20, 26, 175))
        draw.text((18, 12), titel_info, fill=(245, 248, 252, 245), font=font_b)

    return Image.alpha_composite(basis, overlay).convert("RGB")


def erzeuge_referenz_vergleich(links_im, maske_3d, ref_pfad, spiegeln, versatz_cm, px_pro_cm, ref_schwelle=0.0):
    """Richtet Referenzbild auf die 3D-Seitenmaske aus, berechnet IoU und erzeugt Overlay + Kontur-Diff."""
    ref_rgba, ref_maske = segmentiere_referenz(ref_pfad, spiegeln=spiegeln, feste_schwelle=ref_schwelle)
    ys3, xs3 = np.where(maske_3d)
    ysr, xsr = np.where(ref_maske)
    if len(xs3) == 0 or len(xsr) == 0:
        raise SystemExit("FEHLER: 3D-Maske oder Referenz-Maske ist leer.")

    w3_min, w3_max = int(xs3.min()), int(xs3.max())
    h3_min, h3_max = int(ys3.min()), int(ys3.max())
    wr_min, wr_max = int(xsr.min()), int(xsr.max())
    hr_min, hr_max = int(ysr.min()), int(ysr.max())

    # Referenz eng zuschneiden und proportional auf die 3D-Waffenlaenge (Breite im Seitenbild) skalieren
    ref_crop = ref_rgba.crop((wr_min, hr_min, wr_max + 1, hr_max + 1))
    ref_m_crop = ref_maske[hr_min:hr_max + 1, wr_min:wr_max + 1]
    ziel_w = max(8, w3_max - w3_min + 1)
    skala = ziel_w / max(1, ref_crop.width)
    ziel_h = max(8, int(round(ref_crop.height * skala)))
    ref_skaliert = ref_crop.resize((ziel_w, ziel_h), Image.Resampling.LANCZOS)
    ref_m_skaliert = np.asarray(
        Image.fromarray((ref_m_crop.astype(np.uint8) * 255)).resize((ziel_w, ziel_h), Image.Resampling.NEAREST)
    ) > 127

    # Vertikale & horizontale Feinausrichtung ueber Schwerpunkt / Best-IoU (+ optionalen Benutzer-Versatz)
    w, h = links_im.size
    cx3 = 0.5 * (w3_min + w3_max)
    cy3 = float(ys3.mean())
    ys_ms, _ = np.where(ref_m_skaliert)
    cyr = float(ys_ms.mean()) if len(ys_ms) > 0 else 0.5 * ziel_h

    basis_x = int(round(cx3 - 0.5 * ziel_w + versatz_cm[0] * px_pro_cm))
    basis_y = int(round(cy3 - cyr - versatz_cm[1] * px_pro_cm))

    def platziere_maske(ox, oy):
        leinwand = np.zeros((h, w), dtype=bool)
        sx0, sy0 = max(0, -ox), max(0, -oy)
        dx0, dy0 = max(0, ox), max(0, oy)
        cw = min(ziel_w - sx0, w - dx0)
        ch = min(ziel_h - sy0, h - dy0)
        if cw > 0 and ch > 0:
            leinwand[dy0:dy0 + ch, dx0:dx0 + cw] = ref_m_skaliert[sy0:sy0 + ch, sx0:sx0 + cw]
        return leinwand

    # Feinsuche +/- 12 px vertikal fuer bestmoegliche Ueberdeckung (falls Benutzer keinen manuellen Versatz gab)
    best_ox, best_oy = basis_x, basis_y
    best_iou = -1.0
    if versatz_cm == (0.0, 0.0):
        suchbereich = range(-18, 19, 3)
        for dy in suchbereich:
            rm = platziere_maske(basis_x, basis_y + dy)
            schnitt = np.logical_and(maske_3d, rm).sum()
            verein = np.logical_or(maske_3d, rm).sum()
            iou = float(schnitt) / float(verein) if verein > 0 else 0.0
            if iou > best_iou:
                best_iou = iou
                best_oy = basis_y + dy
    ref_voll_maske = platziere_maske(best_ox, best_oy)
    schnitt = np.logical_and(maske_3d, ref_voll_maske).sum()
    verein = np.logical_or(maske_3d, ref_voll_maske).sum()
    iou_prozent = (100.0 * float(schnitt) / float(verein)) if verein > 0 else 0.0

    # 1) Halbtransparentes Overlay (Referenzfoto 48 % ueber 3D-Ansicht + gelbe Referenzkontur)
    overlay = links_im.convert("RGBA")
    ref_ebene = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    ref_arr = np.asarray(ref_skaliert).copy()
    ref_arr[:, :, 3] = (ref_arr[:, :, 3].astype(np.float32) * 0.48).astype(np.uint8)
    ref_ebene.paste(Image.fromarray(ref_arr, mode="RGBA"), (best_ox, best_oy))
    overlay = Image.alpha_composite(overlay, ref_ebene)
    # Kontur der Referenz in Cyan einzeichnen
    ref_kante = np.logical_xor(ref_voll_maske, ndimage.binary_erosion(ref_voll_maske, iterations=2))
    ov_arr = np.asarray(overlay).copy()
    ov_arr[ref_kante] = [70, 235, 255, 255]
    overlay_im = Image.fromarray(ov_arr, mode="RGBA").convert("RGB")

    # 2) Farbiger Kontur-Diff: Gruen = Deckung, Rot = 3D zu gross, Blau = Referenz fehlt im 3D-Modell
    diff_arr = (np.asarray(links_im.convert("RGB"), dtype=np.float32) * 0.35).astype(np.uint8)
    beide = np.logical_and(maske_3d, ref_voll_maske)
    nur_3d = np.logical_and(maske_3d, ~ref_voll_maske)
    nur_ref = np.logical_and(~maske_3d, ref_voll_maske)
    diff_arr[beide] = (diff_arr[beide].astype(np.float32) * 0.4 + np.array([50, 210, 105]) * 0.6).astype(np.uint8)
    diff_arr[nur_3d] = [235, 65, 65]
    diff_arr[nur_ref] = [65, 145, 255]
    diff_im = Image.fromarray(diff_arr, mode="RGB")

    # Legende direkt auf dem Diff-Bild
    d = ImageDraw.Draw(diff_im)
    f = lade_schrift(max(13, int(h * 0.017)), fett=True)
    d.rectangle([10, h - 38, 640, h - 8], fill=(16, 20, 26))
    d.text((18, h - 32), f"Deckung IoU: {iou_prozent:.1f}%  |  Gruen: Treffer  |  Rot: 3D-Ueberstand  |  Blau: Ref fehlt",
           fill=(240, 245, 250), font=f)

    return overlay_im, diff_im, iou_prozent


def zuschneiden_und_einpassen(im, ziel_w, ziel_h, hintergrund=(26, 30, 36)):
    """Skaliert bild proportional in (ziel_w, ziel_h) mit Briefkasten-Rand."""
    w, h = im.size
    skala = min(ziel_w / w, ziel_h / h)
    nw = max(1, int(round(w * skala)))
    nh = max(1, int(round(h * skala)))
    skaliert = im.resize((nw, nh), Image.Resampling.LANCZOS)
    kachel = Image.new("RGB", (ziel_w, ziel_h), hintergrund)
    kachel.paste(skaliert, ((ziel_w - nw) // 2, (ziel_h - nh) // 2))
    return kachel


def beschrifte_kachel(im, titel, untertitel=None, rand_farbe=(64, 74, 88)):
    w, h = im.size
    out = im.copy()
    draw = ImageDraw.Draw(out)
    f_t = lade_schrift(18, fett=True)
    f_u = lade_schrift(14, fett=False)
    # Dunkler Kopfbalken
    balken_h = 30
    draw.rectangle([0, 0, w, balken_h], fill=(18, 22, 28))
    draw.text((10, 5), titel, fill=(240, 245, 252), font=f_t)
    if untertitel:
        bbox = draw.textbbox((0, 0), untertitel, font=f_u)
        tw = bbox[2] - bbox[0]
        draw.text((w - tw - 10, 7), untertitel, fill=(165, 190, 215), font=f_u)
    draw.rectangle([0, 0, w - 1, h - 1], outline=rand_farbe, width=2)
    return out


def baue_kontaktblatt(ordner, kennung, meta, kacheln, ref_daten=None):
    """Setzt alle Ansichten zu einem uebersichtlichen 1-Klick-Kontaktblatt zusammen."""
    pad = 14
    kopf_h = 78
    k_w, k_h = 560, 315

    # Reihe 1: Links+Raster gross (2 Kacheln breit) + optional Ref-Overlay & Ref-Diff (oder Rechts)
    if ref_daten is not None:
        spalten = 3
        gesamt_w = pad + spalten * (k_w + pad)
        reihen = [
            [
                ("1. Links + 1-cm-Raster", "C++ (z rechts, y hoch)", kacheln["links_raster"]),
                ("Ref-Overlay", f"IoU {ref_daten['iou']:.1f}%", ref_daten["overlay"]),
                ("Ref-Kontur-Diff", "Gruen=OK / Rot=3D / Blau=Ref", ref_daten["diff"]),
            ],
            [
                ("2. Rechts", "Muendung links", kacheln["rechts"]),
                ("3. Oben", "Draufsicht", kacheln["oben"]),
                ("4. Unten", "Unteransicht", kacheln["unten"]),
            ],
            [
                ("5. Vorne", "Querschnitt / Muendung", kacheln["vorne"]),
                ("6. Schraeg-Nah", "3/4-Perspektive", kacheln["schraeg"]),
                ("7. Hand / ADS", "Ego-Haltung & Kimme/Korn", None),
            ],
        ]
    else:
        spalten = 3
        gesamt_w = pad + spalten * (k_w + pad)
        reihen = [
            [
                ("1. Links + 1-cm-Raster", "C++ (z rechts, y hoch)", kacheln["links_raster"]),
                ("2. Rechts", "Muendung links", kacheln["rechts"]),
                ("6. Schraeg-Nah", "3/4-Perspektive", kacheln["schraeg"]),
            ],
            [
                ("3. Oben", "Draufsicht", kacheln["oben"]),
                ("4. Unten", "Unteransicht", kacheln["unten"]),
                ("5. Vorne", "Querschnitt / Muendung", kacheln["vorne"]),
            ],
        ]
        if "hand" in kacheln or "ads" in kacheln:
            reihen.append([
                ("7. In-Game Handhaltung", "Schiessstand Ego-Sicht", kacheln.get("hand")),
                ("8. In-Game ADS-Blick", "Kimme/Korn bzw. Optik", kacheln.get("ads")),
                ("1b. Links (ohne Raster)", "Reine Studio-Ansicht", kacheln["links"]),
            ])

    # Falls Ref aktiv + In-Game vorhanden: 4. Reihe fuer Hand + ADS + Links pur
    if ref_daten is not None:
        reihen[2][2] = ("1b. Links (ohne Raster)", "Reine Studio-Ansicht", kacheln["links"])
        if "hand" in kacheln or "ads" in kacheln:
            reihen.append([
                ("7. In-Game Handhaltung", "Schiessstand Ego-Sicht", kacheln.get("hand")),
                ("8. In-Game ADS-Blick", "Kimme/Korn bzw. Optik", kacheln.get("ads")),
                None,
            ])

    gesamt_h = kopf_h + pad + len(reihen) * (k_h + pad)
    blatt = Image.new("RGB", (gesamt_w, gesamt_h), (16, 19, 24))
    draw = ImageDraw.Draw(blatt)

    # Kopfzeile mit Kennzahlen & Geometrie-Ampel
    draw.rectangle([0, 0, gesamt_w, kopf_h], fill=(22, 27, 34))
    draw.line([(0, kopf_h - 1), (gesamt_w, kopf_h - 1)], fill=(60, 72, 88), width=2)
    f_gross = lade_schrift(26, fett=True)
    f_info = lade_schrift(16, fett=False)
    f_status = lade_schrift(18, fett=True)

    dim = meta["groesse_cm"]
    geo_akt = meta["geometrie_aktuell"]
    geo_kom = meta["geometrie_komplett"]
    sauber = bool(geo_akt["sauber"]) and bool(geo_kom["sauber"])

    draw.text((pad, 10), f"MILLY WAFFEN-PRUEFBANK  |  {kennung.upper()}", fill=(245, 248, 252), font=f_gross)
    info = (
        f"Masse (B x H x L): {dim[0]:.1f} x {dim[1]:.1f} x {dim[2]:.1f} cm  |  "
        f"Teile: {meta['teile_anzahl']}  |  "
        f"Komplett-Check: {geo_kom['gepruefte_attachments']} Att., {geo_kom['gepruefte_haltungen']} Haltungen, "
        f"{geo_kom['z_fights_kritisch']} krit. Z-Fights"
    )
    if ref_daten is not None:
        info += f"  |  Ref-IoU: {ref_daten['iou']:.1f}%"
    draw.text((pad, 46), info, fill=(178, 196, 216), font=f_info)

    status_text = "GEOMETRIE: SAUBER (0 Inseln, 0 krit. Z-Fights)" if sauber else (
        f"GEOMETRIE: FEHLER (Inseln={geo_akt['inseln']}, AttF={geo_kom['attachment_fehler']}, "
        f"HaltF={geo_kom['haltungs_fehler']}, ZF={geo_kom['z_fights_kritisch']})"
    )
    status_farbe = (60, 210, 120) if sauber else (245, 85, 85)
    bbox = draw.textbbox((0, 0), status_text, font=f_status)
    sw = bbox[2] - bbox[0]
    draw.rectangle([gesamt_w - sw - 32, 14, gesamt_w - pad, 46], fill=(14, 18, 22), outline=status_farbe, width=2)
    draw.text((gesamt_w - sw - 23, 19), status_text, fill=status_farbe, font=f_status)

    # Kacheln einzeichnen
    for r_idx, reihe in enumerate(reihen):
        y = kopf_h + pad + r_idx * (k_h + pad)
        for s_idx, eintrag in enumerate(reihe):
            if eintrag is None:
                continue
            titel, unter, bild = eintrag
            if bild is None:
                continue
            x = pad + s_idx * (k_w + pad)
            eingepasst = zuschneiden_und_einpassen(bild, k_w, k_h)
            kachel = beschrifte_kachel(eingepasst, titel, unter)
            blatt.paste(kachel, (x, y))

    ziel_pfad = os.path.join(ordner, f"pruefblatt_{kennung}.png")
    blatt.save(ziel_pfad)
    return ziel_pfad


def fuehre_raster_vorlage_aus(args):
    """Schritt (a): Referenzbild massstabsgerecht auf ein beschriftetes 1-cm-Koordinatenraster legen."""
    if not os.path.exists(args.raster_vorlage):
        raise SystemExit(f"FEHLER: Referenzbild nicht gefunden: {args.raster_vorlage}")

    laenge_cm = args.laenge_cm if args.laenge_cm and args.laenge_cm > 0 else 75.0
    ref_rgba, maske = segmentiere_referenz(args.raster_vorlage, spiegeln=args.ref_spiegeln, feste_schwelle=args.ref_schwelle)
    ys, xs = np.where(maske)
    if len(xs) == 0:
        raise SystemExit("FEHLER: Konnte keine Waffen-Silhouette im Referenzbild erkennen.")

    x0, x1 = int(xs.min()), int(xs.max())
    y0, y1 = int(ys.min()), int(ys.max())
    crop = ref_rgba.crop((x0, y0, x1 + 1, y1 + 1))

    # Leinwand 1920x1080 mit sauberem Rand um die Waffe
    cw, ch = 1920, 1080
    px_pro_cm = min((cw * 0.78) / laenge_cm, (ch * 0.66) / max(1.0, laenge_cm * crop.height / crop.width))
    ziel_w = max(16, int(round(laenge_cm * px_pro_cm)))
    ziel_h = max(16, int(round(ziel_w * crop.height / crop.width)))
    hoehe_cm = ziel_h / px_pro_cm

    skaliert = crop.resize((ziel_w, ziel_h), Image.Resampling.LANCZOS)
    leinwand = Image.new("RGBA", (cw, ch), (28, 33, 40, 255))
    ox = (cw - ziel_w) // 2
    oy = (ch - ziel_h) // 2
    leinwand.paste(skaliert, (ox, oy), skaliert)

    # Ursprung (z=0, y=0) mittig in die Waffe legen (leicht nach hinten/unten nahe Abzug/Gehaeusemitte)
    ursprung_x = ox + 0.42 * ziel_w
    ursprung_y = oy + 0.48 * ziel_h
    aabb_min_cm = (0.0, (ursprung_y - (oy + ziel_h)) / px_pro_cm, (ox - ursprung_x) / px_pro_cm)
    aabb_max_cm = (0.0, (ursprung_y - oy) / px_pro_cm, (ox + ziel_w - ursprung_x) / px_pro_cm)

    titel = f"SCHRITT (a) RASTER-VORLAGE  |  Soll-Laenge: {laenge_cm:.1f} cm  |  Gemessene Hoehe: {hoehe_cm:.1f} cm"
    fertig = zeichne_cm_raster(leinwand, px_pro_cm, ursprung_x, ursprung_y, aabb_min_cm, aabb_max_cm, titel)

    aus_pfad = args.ausgabe if args.ausgabe else os.path.join(STANDARD_AUS, "raster_vorlage.png")
    if os.path.isdir(aus_pfad) or not aus_pfad.lower().endswith(".png"):
        os.makedirs(aus_pfad, exist_ok=True)
        aus_pfad = os.path.join(aus_pfad, "raster_vorlage.png")
    else:
        os.makedirs(os.path.dirname(os.path.abspath(aus_pfad)), exist_ok=True)
    fertig.save(aus_pfad)
    print(f"Raster-Vorlage gespeichert: {aus_pfad}")
    print(f"Masse: Laenge = {laenge_cm:.1f} cm, Hoehe = {hoehe_cm:.1f} cm, Massstab = {px_pro_cm:.2f} px/cm")
    print(f"z-Bereich: {aabb_min_cm[2]:+.1f} .. {aabb_max_cm[2]:+.1f} cm  |  y-Bereich: {aabb_min_cm[1]:+.1f} .. {aabb_max_cm[1]:+.1f} cm")


def main():
    parser = argparse.ArgumentParser(
        description="Milly Waffen-Pruefbank (6 Ansichten + 1-cm-Raster + In-Game Hand/ADS + Referenz-Overlay)."
    )
    parser.add_argument("kennung", nargs="?", help="Waffenkennung aus waffen.toml (z. B. sturmgewehr, pistole, armbrust)")
    parser.add_argument("--bau", default="", help="Optionaler Bau (z. B. 'optik=holo,kosmetik=tarn_gold')")
    parser.add_argument("--referenz", default="", help="Optionales Referenzbild fuer Overlay + Kontur-Diff + IoU")
    parser.add_argument("--ref-spiegeln", action="store_true", help="Referenzbild horizontal spiegeln")
    parser.add_argument("--ref-versatz", default="0,0", help="Manueller Referenz-Versatz in cm (z,y), z. B. '0.5,-0.3'")
    parser.add_argument("--ref-schwelle", type=float, default=0.0, help="Optionale RGB-Abstandsschwelle fuer Referenz-Freistellung (0 = automatisch)")
    parser.add_argument("--groesse", default="1600x900", help="Aufloesung der Studio-Ansichten (Standard: 1600x900)")
    parser.add_argument("--ohne-ingame", action="store_true", help="In-Game Handhaltung & ADS ueberspringen")
    parser.add_argument("--ausgabe", default="", help="Ausgabeordner (oder PNG-Datei bei --raster-vorlage)")
    parser.add_argument("--raster-vorlage", default="", help="Schritt (a): Referenzbild auf 1-cm-Raster legen")
    parser.add_argument("--laenge-cm", type=float, default=75.0, help="Soll-Gesamtlaenge in cm fuer --raster-vorlage")
    args = parser.parse_args()

    if args.raster_vorlage:
        fuehre_raster_vorlage_aus(args)
        return

    if not args.kennung:
        parser.error("Bitte eine Waffenkennung angeben (oder --raster-vorlage DATEI benutzen).")

    pruefe_milly_exe()
    kennung = args.kennung.strip()
    ordner = args.ausgabe if args.ausgabe else os.path.join(STANDARD_AUS, kennung)
    os.makedirs(ordner, exist_ok=True)
    bau_voll = normalisiere_bau(kennung, args.bau)

    # 1) Studio-Pruefbank (alle 7 Ansichten + Metadaten + Geometrie-Check in einem Start)
    print(f"[1/3] Rendere 6 Studio-Ansichten + Leerbild fuer '{kennung}' (Bau: {bau_voll}) ...")
    starte_milly([
        "--versteckt", "--stumm", "--sandkasten",
        "--szene", "schiessstand",
        "--test-werkbank", "--test-werkbank-waffe", kennung,
        "--test-waffe-pruefbank",
        "--bau", bau_voll,
        "--fenster", args.groesse, "--aufloesung", args.groesse,
        "--ausgabe", ordner,
    ])

    meta_pfad = os.path.join(ordner, "pruefbank_meta.json")
    if not os.path.exists(meta_pfad):
        raise SystemExit(f"FEHLER: {meta_pfad} wurde nicht erzeugt.")
    with open(meta_pfad, "r", encoding="utf-8") as f:
        meta = json.load(f)
    if meta.get("kennung") != kennung:
        raise SystemExit(
            f"FEHLER: Angeforderte Waffe '{kennung}' stimmt nicht mit gerenderter Waffe '{meta.get('kennung')}' ueberein."
        )

    # 2) In-Game Handhaltung & ADS-Blick (Schiessstand, versteckt & stumm)
    kacheln = {}
    for schluessel, dateiname in [
        ("links", "ansicht_links.png"),
        ("rechts", "ansicht_rechts.png"),
        ("oben", "ansicht_oben.png"),
        ("unten", "ansicht_unten.png"),
        ("vorne", "ansicht_vorne.png"),
        ("schraeg", "ansicht_schraeg.png"),
    ]:
        pfad = os.path.join(ordner, dateiname)
        if not os.path.exists(pfad):
            raise SystemExit(f"FEHLER: Erwartete Ansicht fehlt: {pfad}")
        kacheln[schluessel] = Image.open(pfad).convert("RGB")

    if kennung in SONDERWAFFEN and not args.ohne_ingame:
        print(f"[2/3] '{kennung}' ist eine Sonderwaffe: In-Game-Handhaltung folgt mit ihrer Killserie (uebersprungen).")
    elif not args.ohne_ingame:
        print(f"[2/3] Rendere In-Game Handhaltung & ADS-Blick fuer '{kennung}' ...")
        ist_sek = kennung in SEKUNDAER_WAFFEN
        takt_hand = 70 if ist_sek else 35
        takt_ads = 85 if ist_sek else 48
        tasten_hand = TASTE_WAFFE_2 if ist_sek else 0
        tasten_ads = (TASTE_WAFFE_2 | TASTE_ZIELEN) if ist_sek else TASTE_ZIELEN

        for name, tasten, takt, ziel_datei in [
            ("hand", tasten_hand, takt_hand, "ansicht_hand.png"),
            ("ads", tasten_ads, takt_ads, "ansicht_ads.png"),
        ]:
            sub = os.path.join(ordner, f"_ingame_{name}")
            os.makedirs(sub, exist_ok=True)
            cmd = [
                "--versteckt", "--stumm", "--schnell", "--sandkasten",
                "--szene", "schiessstand",
                "--test-ohne-anzeige",
                "--bau", bau_voll,
                "--screenshot-takt", str(takt),
                "--ende-takt", str(takt + 1),
                "--fenster", "1600x900", "--aufloesung", "1600x900",
                "--ausgabe", sub,
            ]
            if tasten != 0:
                cmd += ["--test-tasten", str(tasten)]
            starte_milly(cmd)
            quelle = os.path.join(sub, "screenshot.png")
            if not os.path.exists(quelle):
                raise SystemExit(f"FEHLER: In-Game-Screenshot nicht erzeugt: {quelle}")
            ziel = os.path.join(ordner, ziel_datei)
            shutil.copy2(quelle, ziel)
            kacheln[name] = Image.open(ziel).convert("RGB")
            shutil.rmtree(sub, ignore_errors=True)
    else:
        print("[2/3] In-Game Handhaltung & ADS uebersprungen (--ohne-ingame).")

    # 3) 1-cm-Koordinatenraster + optionaler Referenzbild-Vergleich + Kontaktblatt
    print("[3/3] Zeichne 1-cm-Koordinatenraster und baue Kontaktblatt ...")
    links_raster = zeichne_cm_raster(
        kacheln["links"],
        meta["pixel_pro_cm"],
        meta["ursprung_px"][0],
        meta["ursprung_px"][1],
        meta["aabb_min_cm"],
        meta["aabb_max_cm"],
    )
    links_raster.save(os.path.join(ordner, "ansicht_links_raster.png"))
    kacheln["links_raster"] = links_raster

    ref_daten = None
    if args.referenz:
        if not os.path.exists(args.referenz):
            raise SystemExit(f"FEHLER: Referenzbild nicht gefunden: {args.referenz}")
        teile_v = args.ref_versatz.split(",")
        versatz_cm = (float(teile_v[0]), float(teile_v[1])) if len(teile_v) == 2 else (0.0, 0.0)
        maske_3d = berechne_3d_maske(
            os.path.join(ordner, "ansicht_links.png"),
            os.path.join(ordner, "ansicht_leer.png"),
        )
        ov_im, diff_im, iou = erzeuge_referenz_vergleich(
            kacheln["links"], maske_3d, args.referenz, args.ref_spiegeln, versatz_cm, meta["pixel_pro_cm"],
            ref_schwelle=args.ref_schwelle,
        )
        ov_im.save(os.path.join(ordner, "referenz_overlay.png"))
        diff_im.save(os.path.join(ordner, "referenz_diff.png"))
        ref_daten = {"overlay": ov_im, "diff": diff_im, "iou": iou}

    blatt_pfad = baue_kontaktblatt(ordner, kennung, meta, kacheln, ref_daten=ref_daten)

    dim = meta["groesse_cm"]
    geo_akt = meta["geometrie_aktuell"]
    geo_kom = meta["geometrie_komplett"]
    print("")
    print(f"FERTIG: {blatt_pfad}")
    print(f"  Masse (B x H x L): {dim[0]:.1f} x {dim[1]:.1f} x {dim[2]:.1f} cm  |  Teile: {meta['teile_anzahl']}")
    print(f"  Geometrie aktuell: {'SAUBER' if geo_akt['sauber'] else 'FEHLER'} "
          f"(Inseln={geo_akt['inseln']}, krit. Z-Fights={geo_akt['z_fights_kritisch']})")
    print(f"  Geometrie komplett: {'SAUBER' if geo_kom['sauber'] else 'FEHLER'} "
          f"({geo_kom['gepruefte_attachments']} Att., {geo_kom['gepruefte_haltungen']} Haltungen, "
          f"Att-Fehler={geo_kom['attachment_fehler']}, Halt-Fehler={geo_kom['haltungs_fehler']}, "
          f"krit. Z-Fights={geo_kom['z_fights_kritisch']})")
    if ref_daten is not None:
        print(f"  Referenz-Abdeckung (IoU): {ref_daten['iou']:.1f}%")

    if not (geo_akt["sauber"] and geo_kom["sauber"]):
        sys.exit(1)


if __name__ == "__main__":
    main()
