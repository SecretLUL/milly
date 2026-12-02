"""Generates the Windows icon and Inno Setup wizard graphics in the Milly dark theme."""

from pathlib import Path
from PIL import Image, ImageDraw, ImageEnhance, ImageFont

ROOT = Path(__file__).resolve().parents[2]
OUTPUT_DIR = Path(__file__).resolve().parent
PREVIEW_DIR = ROOT / "output" / "installer_preview"

BG = (12, 16, 20)             # #0C1014
SURFACE = (26, 33, 41)        # #1A2129
LINE = (57, 67, 79)           # #39434F
AMBER = (242, 169, 59)        # #F2A93B
AMBER_LIGHT = (255, 210, 122) # #FFD27A
AMBER_DARK = (196, 128, 32)   # #C48020
TEXT = (238, 242, 246)        # #EEF2F6
MUTED = (158, 170, 183)       # #9EAAB7


def load_font(name: str, size: int) -> ImageFont.FreeTypeFont:
    path = ROOT / "assets" / "fonts" / name
    return ImageFont.truetype(str(path), size)


def draw_tracked_text(
    draw: ImageDraw.ImageDraw,
    xy: tuple[float, float],
    text: str,
    font: ImageFont.FreeTypeFont,
    fill: tuple[int, ...],
    tracking: float = 0.0,
) -> float:
    x, y = xy
    for i, ch in enumerate(text):
        draw.text((x, y), ch, font=font, fill=fill)
        x += draw.textlength(ch, font=font) + (tracking if i < len(text) - 1 else 0.0)
    return x - xy[0]


def draw_amber_bar(draw: ImageDraw.ImageDraw, bar_w: int, height: int) -> None:
    """Draws the signature left vertical amber stripe with top-to-bottom sheen."""
    for y in range(height):
        t = y / max(1, height - 1)
        if t < 0.25:
            u = t / 0.25
            col = tuple(int(AMBER_LIGHT[i] * (1.0 - u) + AMBER[i] * u) for i in range(3))
        else:
            u = (t - 0.25) / 0.75
            col = tuple(int(AMBER[i] * (1.0 - u) + AMBER_DARK[i] * u) for i in range(3))
        draw.line([(0, y), (bar_w - 1, y)], fill=(*col, 255))
    draw.line([(bar_w, 0), (bar_w, height)], fill=(7, 9, 12, 255), width=1)


def draw_icon(size: int) -> Image.Image:
    """Creates a square RGBA variant of the Milly M emblem."""
    base = 256
    img = Image.new("RGBA", (base, base), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    chamfer = 46
    # Dark plate with chamfered bottom-right corner
    d.polygon(
        [(0, 0), (base, 0), (base, base - chamfer), (base - chamfer, base), (0, base)],
        fill=(*BG, 255),
    )

    # Inner frame + amber chamfer triangle
    d.line([(12, 12), (base - 12, 12), (base - 12, base - chamfer - 6)], fill=(*SURFACE, 255), width=8)
    d.line([(12, 12), (12, base - 12), (base - chamfer - 6, base - 12)], fill=(*SURFACE, 255), width=8)
    d.polygon([(base - 4, base - chamfer - 4), (base - 4, base - 4), (base - chamfer - 4, base - 4)], fill=(*AMBER, 255))

    # Tactical top-left amber corner bracket
    d.polygon([(12, 12), (58, 12), (58, 24), (24, 24), (24, 58), (12, 58)], fill=(*AMBER, 255))

    # Crisp white M signet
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

    # Amber underline accent beneath the M
    d.rectangle([(98, 198), (158, 212)], fill=(*AMBER, 255))

    if size != base:
        return img.resize((size, size), Image.Resampling.LANCZOS)
    return img


def generate_ico() -> None:
    sizes = [256, 128, 64, 48, 32, 24, 16]
    large = draw_icon(256)
    target = OUTPUT_DIR / "milly.ico"
    large.save(target, format="ICO", sizes=[(s, s) for s in sizes])
    large.save(PREVIEW_DIR / "icon_256.png", format="PNG")


def _fit_cover(img: Image.Image, target_w: int, target_h: int) -> Image.Image:
    target_ar = target_w / target_h
    src_ar = img.width / img.height
    if src_ar > target_ar:
        new_w = int(img.height * target_ar)
        x0 = (img.width - new_w) // 2
        img = img.crop((x0, 0, x0 + new_w, img.height))
    else:
        new_h = int(img.width / target_ar)
        y0 = (img.height - new_h) // 2
        img = img.crop((0, y0, img.width, y0 + new_h))
    return img.resize((target_w, target_h), Image.Resampling.LANCZOS)


def generate_side_banner(width: int, height: int, filename: str) -> None:
    """Left Inno Setup wizard sidebar (100% = 164x314, 200% = 328x628)."""
    scale = width / 164.0
    img = Image.new("RGBA", (width, height), (*BG, 255))

    bar_w = max(4, round(4 * scale))
    pad_l = bar_w + round(14 * scale)
    pad_r = round(14 * scale)
    max_text_w = width - pad_l - pad_r

    # Subtle ambient amber glow behind the middle showcase
    glow = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    cx, cy = int(width * 0.48), int(height * 0.50)
    max_r = int(width * 0.92)
    step_r = max(2, round(4 * scale))
    for r in range(max_r, 0, -step_r):
        frac = 1.0 - (r / max_r)
        alpha = int(32 * (frac ** 2.2))
        if alpha > 0:
            gd.ellipse((cx - r, cy - r, cx + r, cy + r), fill=(*AMBER, alpha))
    img = Image.alpha_composite(img, glow)

    # Subtle tactical grid in the dark backdrop
    grid = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    grd = ImageDraw.Draw(grid)
    grid_step = max(14, round(22 * scale))
    for x in range(bar_w + round(4 * scale), width, grid_step):
        grd.line([(x, 0), (x, height)], fill=(*LINE, 28), width=1)
    for y in range(0, height, grid_step):
        grd.line([(0, y), (width, y)], fill=(*LINE, 28), width=1)
    img = Image.alpha_composite(img, grid)

    # Middle showcase: clean HUD-free crop of the suppressed sniper on the Industrial Site
    band_top = round(100 * scale)
    band_bot = round(232 * scale)
    band_h = band_bot - band_top
    band_w = width - bar_w

    sniper_src = ROOT / "docs" / "images" / "action_sniper.webp"
    fallback_src = ROOT / "docs" / "images" / "hero_main_menu.webp"
    bg_path = sniper_src if sniper_src.exists() else fallback_src
    if bg_path.exists():
        with Image.open(bg_path) as raw:
            scene = raw.convert("RGB")
            if bg_path == sniper_src:
                # Industrial silos, amber container & suppressed sniper rifle (HUD-free zone)
                scene = scene.crop((490, 305, 1280, 900))
            else:
                scene = scene.crop((680, 320, 1140, 620))
            scene = _fit_cover(scene, band_w, band_h)
            scene = ImageEnhance.Contrast(scene).enhance(1.16)
            scene = ImageEnhance.Color(scene).enhance(1.06)
            scene = ImageEnhance.Brightness(scene).enhance(0.80)
            scene = ImageEnhance.Sharpness(scene).enhance(1.15)

        # Smooth ease-in-out vertical vignette so the scene melts seamlessly into BG
        mask = Image.new("L", (band_w, band_h), 0)
        md = ImageDraw.Draw(mask)
        fade_top = int(band_h * 0.30)
        fade_bot = int(band_h * 0.30)
        for y in range(band_h):
            if y < fade_top:
                t = y / max(1, fade_top)
                a = int(238 * (t * t * (3.0 - 2.0 * t)))
            elif y > band_h - fade_bot:
                t = (band_h - y) / max(1, fade_bot)
                a = int(238 * (t * t * (3.0 - 2.0 * t)))
            else:
                a = 238
            md.line([(0, y), (band_w, y)], fill=a)

        band_rgba = scene.convert("RGBA")
        tint = Image.new("RGBA", (band_w, band_h), (*BG, 56))
        band_rgba = Image.alpha_composite(band_rgba, tint)
        band_rgba.putalpha(mask)
        img.alpha_composite(band_rgba, (bar_w, band_top))

    # Tactical L-brackets framing the showcase viewport
    frame_ov = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    fd = ImageDraw.Draw(frame_ov)
    bx0, bx1 = pad_l, width - pad_r
    by0, by1 = band_top + round(12 * scale), band_bot - round(12 * scale)
    bl = round(9 * scale)
    bw = max(1, round(1.25 * scale))
    amber_bracket = (*AMBER, 155)
    slate_bracket = (160, 174, 188, 120)
    fd.line([(bx0, by0 + bl), (bx0, by0), (bx0 + bl, by0)], fill=amber_bracket, width=bw)
    fd.line([(bx1 - bl, by0), (bx1, by0), (bx1, by0 + bl)], fill=slate_bracket, width=bw)
    fd.line([(bx0, by1 - bl), (bx0, by1), (bx0 + bl, by1)], fill=slate_bracket, width=bw)
    fd.line([(bx1 - bl, by1), (bx1, by1), (bx1, by1 - bl)], fill=amber_bracket, width=bw)
    img = Image.alpha_composite(img, frame_ov)

    d = ImageDraw.Draw(img)
    draw_amber_bar(d, bar_w, height)
    # Right separator hairline
    d.line([(width - 1, 0), (width - 1, height)], fill=(38, 47, 57, 255), width=1)

    # Typography
    f_title = load_font("Rajdhani-Bold.ttf", round(33 * scale))
    f_sub = load_font("ChakraPetch-SemiBold.ttf", round(9.5 * scale))
    f_head = load_font("Rajdhani-Bold.ttf", round(10.5 * scale))
    f_meta = load_font("BarlowSemiCondensed-Medium.ttf", round(10.0 * scale))

    # Top brand block
    py = round(21 * scale)
    d.text((pad_l, py), "MILLY", font=f_title, fill=(*TEXT, 255))

    rule_y = py + round(38 * scale)
    rule_h = max(2, round(2.5 * scale))
    d.rectangle([(pad_l, rule_y), (pad_l + round(38 * scale), rule_y + rule_h)], fill=(*AMBER, 255))
    d.rectangle([(pad_l + round(43 * scale), rule_y), (pad_l + round(51 * scale), rule_y + rule_h)], fill=(*LINE, 255))

    sub_y = rule_y + round(10 * scale)
    sub_w = draw_tracked_text(
        d, (pad_l, sub_y), "WINDOWS INSTALLER", f_sub, (*AMBER_LIGHT, 255), tracking=round(0.6 * scale)
    )
    assert sub_w <= max_text_w, f"Subtitle overflows safe area: {sub_w} > {max_text_w}"

    # Bottom info block with guaranteed safe horizontal margins
    div_y = height - round(69 * scale)
    d.line([(pad_l, div_y), (width - pad_r, div_y)], fill=(45, 55, 67, 255), width=max(1, round(1.0 * scale)))
    d.rectangle([(pad_l, div_y), (pad_l + round(22 * scale), div_y + max(1, round(1.5 * scale)))], fill=(*AMBER, 255))

    headline = "LOW-POLY PVE SHOOTER"
    head_y = div_y + round(10 * scale)
    head_bb = f_head.getbbox(headline)
    assert (head_bb[2] - head_bb[0]) <= max_text_w, f"Headline overflows safe area: {head_bb[2] - head_bb[0]} > {max_text_w}"
    d.text((pad_l, head_y), headline, font=f_head, fill=(*TEXT, 255))

    dot_sz = max(2, round(2.5 * scale))
    dot_gap = round(6 * scale)
    meta_rows = [
        (div_y + round(27 * scale), ("Native C++20", "Open Source")),
        (div_y + round(42 * scale), ("GPL-3.0", "Auto-Update")),
    ]
    sep_gap = round(5 * scale)
    sep_sz = max(1, round(1.5 * scale))

    for my, (left_part, right_part) in meta_rows:
        bb_l = f_meta.getbbox(left_part)
        bb_r = f_meta.getbbox(right_part)
        mid_y = my + (bb_l[1] + bb_l[3]) / 2.0
        dy0 = round(mid_y - dot_sz / 2.0)
        d.rectangle([(pad_l, dy0), (pad_l + dot_sz - 1, dy0 + dot_sz - 1)], fill=(*AMBER, 255))

        tx = pad_l + dot_sz + dot_gap
        d.text((tx, my), left_part, font=f_meta, fill=(*MUTED, 255))
        lw = d.textlength(left_part, font=f_meta)

        sx = round(tx + lw + sep_gap)
        sy = round(mid_y - sep_sz / 2.0)
        d.rectangle([(sx, sy), (sx + sep_sz - 1, sy + sep_sz - 1)], fill=(104, 118, 134, 255))

        rx = sx + sep_sz + sep_gap
        d.text((rx, my), right_part, font=f_meta, fill=(*MUTED, 255))
        total_w = (rx + (bb_r[2] - bb_r[0])) - pad_l
        assert total_w <= max_text_w, f"Metadata row overflows safe area: {total_w} > {max_text_w}"

    final_rgb = img.convert("RGB")
    final_rgb.save(OUTPUT_DIR / filename, format="BMP")
    final_rgb.save(PREVIEW_DIR / filename.replace(".bmp", ".png"), format="PNG")


def generate_wide_page_banner(
    width: int,
    height: int,
    filename: str,
    src_relpath: str,
    crop_box: tuple[int, int, int, int],
    eyebrow: str,
    title: str,
    bullets: list[str],
    brightness: float = 0.90,
    save_preview: bool = False,
) -> None:
    """Widescreen showcase card for inner wizard pages (Tasks & Ready pages)."""
    scale = width / 417.0
    img = Image.new("RGBA", (width, height), (*BG, 255))

    bar_w = max(3, round(4 * scale))

    # Subtle ambient amber glow toward the right scene
    glow = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    cx, cy = int(width * 0.62), int(height * 0.50)
    max_r = int(height * 1.15)
    step_r = max(2, round(3 * scale))
    for r in range(max_r, 0, -step_r):
        frac = 1.0 - (r / max_r)
        alpha = int(28 * (frac ** 2.2))
        if alpha > 0:
            gd.ellipse((cx - r, cy - r, cx + r, cy + r), fill=(*AMBER, alpha))
    img = Image.alpha_composite(img, glow)

    # Subtle tactical grid in the dark panel
    grid = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    grd = ImageDraw.Draw(grid)
    grid_step = max(12, round(20 * scale))
    for x in range(bar_w + round(6 * scale), width, grid_step):
        grd.line([(x, 0), (x, height)], fill=(*LINE, 24), width=1)
    for y in range(0, height, grid_step):
        grd.line([(0, y), (width, y)], fill=(*LINE, 24), width=1)
    img = Image.alpha_composite(img, grid)

    # Right showcase artwork fading smoothly into the left dark editorial panel
    scene_x0 = round(width * 0.35)
    scene_w = width - scene_x0
    src_path = ROOT / src_relpath
    if src_path.exists():
        with Image.open(src_path) as raw:
            scene = raw.convert("RGB").crop(crop_box)
            scene = _fit_cover(scene, scene_w, height)
            scene = ImageEnhance.Contrast(scene).enhance(1.15)
            scene = ImageEnhance.Color(scene).enhance(1.08)
            scene = ImageEnhance.Brightness(scene).enhance(brightness)
            scene = ImageEnhance.Sharpness(scene).enhance(1.15)

        mask = Image.new("L", (scene_w, height), 0)
        md = ImageDraw.Draw(mask)
        fade_l = int(scene_w * 0.44)
        fade_r = int(scene_w * 0.06)
        for x in range(scene_w):
            if x < fade_l:
                t = x / max(1, fade_l)
                a = int(242 * (t * t * (3.0 - 2.0 * t)))
            elif x > scene_w - fade_r:
                t = (scene_w - x) / max(1, fade_r)
                a = int(204 + 38 * t)
            else:
                a = 242
            md.line([(x, 0), (x, height)], fill=a)

        sc_rgba = scene.convert("RGBA")
        tint = Image.new("RGBA", (scene_w, height), (*BG, 38))
        sc_rgba = Image.alpha_composite(sc_rgba, tint)
        sc_rgba.putalpha(mask)
        img.alpha_composite(sc_rgba, (scene_x0, 0))

    # Subtle tactical corner brackets on the right edge of the viewport
    ov = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    od = ImageDraw.Draw(ov)
    pad_m = round(9 * scale)
    bl = round(9 * scale)
    bw = max(1, round(1.25 * scale))
    rx1 = width - pad_m
    by0, by1 = pad_m, height - pad_m
    od.line([(rx1 - bl, by0), (rx1, by0), (rx1, by0 + bl)], fill=(*AMBER, 155), width=bw)
    od.line([(rx1 - bl, by1), (rx1, by1), (rx1, by1 - bl)], fill=(160, 174, 188, 125), width=bw)
    img = Image.alpha_composite(img, ov)

    d = ImageDraw.Draw(img)
    # Crisp dark slate outer border
    d.rectangle([(0, 0), (width - 1, height - 1)], outline=(44, 54, 66, 255), width=1)
    draw_amber_bar(d, bar_w, height)

    # Left editorial copy block with strict safe width
    pad_l = bar_w + round(14 * scale)
    max_w = round(width * 0.54) - pad_l

    f_eye = load_font("ChakraPetch-SemiBold.ttf", max(8, round(8.5 * scale)))
    f_title = load_font("Rajdhani-Bold.ttf", max(14, round(18.5 * scale)))
    f_meta = load_font("BarlowSemiCondensed-Medium.ttf", max(9, round(9.8 * scale)))

    ey_y = round(12 * scale)
    w_eye = draw_tracked_text(d, (pad_l, ey_y), eyebrow, f_eye, (*AMBER_LIGHT, 255), tracking=round(0.55 * scale))
    assert w_eye <= max_w, f"{eyebrow} overflows safe width: {w_eye} > {max_w}"

    ti_y = ey_y + round(13 * scale)
    bb_t = f_title.getbbox(title)
    assert (bb_t[2] - bb_t[0]) <= max_w, f"{title} overflows safe width: {bb_t[2] - bb_t[0]} > {max_w}"
    d.text((pad_l, ti_y), title, font=f_title, fill=(*TEXT, 255))

    rule_y = ti_y + round(23 * scale)
    rule_h = max(1, round(2.0 * scale))
    d.rectangle([(pad_l, rule_y), (pad_l + round(32 * scale), rule_y + rule_h)], fill=(*AMBER, 255))
    d.rectangle([(pad_l + round(37 * scale), rule_y), (pad_l + round(45 * scale), rule_y + rule_h)], fill=(*LINE, 255))

    dot_sz = max(2, round(2.5 * scale))
    dot_gap = round(6 * scale)
    b_start = rule_y + round(10 * scale)
    b_step = round(14.5 * scale)
    for idx, txt in enumerate(bullets):
        by = b_start + round(idx * b_step)
        bb = f_meta.getbbox(txt)
        mid_y = by + (bb[1] + bb[3]) / 2.0
        dy0 = round(mid_y - dot_sz / 2.0)
        d.rectangle([(pad_l, dy0), (pad_l + dot_sz - 1, dy0 + dot_sz - 1)], fill=(*AMBER, 255))
        tx = pad_l + dot_sz + dot_gap
        d.text((tx, by), txt, font=f_meta, fill=(*MUTED, 255))
        assert (tx + (bb[2] - bb[0]) - pad_l) <= max_w, f"{txt} overflows safe width"

    final_rgb = img.convert("RGB")
    final_rgb.save(OUTPUT_DIR / filename, format="PNG", optimize=True)
    if save_preview:
        final_rgb.save(PREVIEW_DIR / filename, format="PNG", optimize=True)


def generate_header_image(width: int, height: int, filename: str) -> None:
    """Small top-right Inno Setup header image (100% = 55x58, 200% = 110x116)."""
    quad = min(width, height)
    icon = draw_icon(quad)
    canvas = Image.new("RGB", (width, height), BG)
    ox = (width - quad) // 2
    oy = (height - quad) // 2
    canvas.paste(icon, (ox, oy), icon)

    canvas.save(OUTPUT_DIR / filename, format="BMP")
    canvas.save(PREVIEW_DIR / filename.replace(".bmp", ".png"), format="PNG")


def main() -> None:
    OUTPUT_DIR.mkdir(parents=True, exist_ok=True)
    PREVIEW_DIR.mkdir(parents=True, exist_ok=True)
    generate_ico()
    generate_side_banner(164, 314, "wizard_side.bmp")
    generate_side_banner(328, 628, "wizard_side_200.bmp")
    generate_header_image(55, 58, "wizard_header.bmp")
    generate_header_image(110, 116, "wizard_header_200.bmp")

    # Multi-DPI widescreen banners for Select Additional Tasks & Ready to Install
    # Exact 3.74:1 aspect ratio matching Inno Setup Modern's inner page width (516px at 100% Segoe UI)
    wide_sizes = [
        ("100", 516, 138),
        ("125", 645, 172),
        ("150", 774, 207),
        ("200", 1032, 276),
    ]
    for suffix, w, h in wide_sizes:
        preview = suffix in ("100", "200")
        generate_wide_page_banner(
            w,
            h,
            f"wizard_page_tasks_{suffix}.png",
            "docs/images/hero_main_menu.webp",
            (580, 355, 1140, 620),
            "ARSENAL & WORKBENCH",
            "CUSTOM WEAPON BUILDS",
            ["Modular attachments, skins & charms", "Live shooting range & instant tuning"],
            brightness=0.95,
            save_preview=preview,
        )
        generate_wide_page_banner(
            w,
            h,
            f"wizard_page_ready_{suffix}.png",
            "docs/images/action_vex.webp",
            (390, 240, 1440, 645),
            "READY FOR DEPLOYMENT",
            "SOLO & ONLINE CO-OP",
            ["Wave survival & Boss Commander VEX", "Official server & self-hosting included"],
            brightness=0.88,
            save_preview=preview,
        )

    print("OK: Installer graphics generated in", OUTPUT_DIR)


if __name__ == "__main__":
    main()
