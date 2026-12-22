#!/usr/bin/env python3
"""Milly weapon inspection bench (weapon build pipeline).

A single invocation generates for any Milly weapon (regular or special):
  - 6 calibrated studio views (Left, Right, Top, Bottom, Front, 3/4 Angle)
  - 1 calibrated studio hands view (3/4 elevated angle with pose.hands = true)
  - 1 cm coordinate grid (exact C++ weapon coordinates z/y in cm) on the left view
  - In-game first-person hand pose & ADS sight picture (regular weapons on the range)
  - Reference gate: overlay + colored contour diff + IoU against a side image or a multi-view set
  - Machine-readable report.json (verdict, dimension deviations, mismatch regions in cm)
  - Automated 3D geometry & skin check (floating islands, Z-fights, attachments, poses)
  - A consolidated contact sheet (pruefblatt_<weapon_id>.png)

Also supports Step (a) of the 4-step workflow:
  python tools/weapon_check.py --grid-template path/to/side_profile.png --length-cm 82 [--ref-mirror]
  -> places a true 90-degree side-profile reference onto a labeled 1 cm grid for measuring coordinates.

Examples:
  python tools/weapon_check.py assault_rifle
  python tools/weapon_check.py minigun
  python tools/weapon_check.py assault_rifle --build "optic=holo,cosmetic=camo_streak_energy"
  python tools/weapon_check.py crossbow --reference refs/crossbow_side.png
  python tools/weapon_check.py kar98k --reference refs/weapons/kar98k
  python tools/weapon_check.py --grid-template refs/new_weapon_side.png --length-cm 78

Reference gate:
  --reference takes one side-profile image (side IoU only) or a reference-set directory with
  reference.json + side.png / front.png / top.png (side, front, top IoU and overall dimensions).
  Without --reference, refs/weapons/<weapon_id>/ is used when it has a reference.json.
  Exit codes: 0 = pass, 1 = geometry failure (takes precedence), 2 = reference gate failure.

Note: All automated milly runs strictly pass --hidden --mute --sandbox.
"""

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

TOOLS_DIR = os.path.dirname(os.path.abspath(__file__))
if TOOLS_DIR not in sys.path:
    sys.path.insert(0, TOOLS_DIR)

from weapon_table import load_table  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_OUT = os.path.join(ROOT, "output", "weapon_check")

SECONDARY_WEAPONS = {w.id for w in load_table() if w.group in ("pistols", "special_weapons")}
# Special / killstreak weapons (standalone 3D models without workbench loadout slots, e.g. Juggernaut Minigun).
# Studio views (including the calibrated 3/4 Studio Hands view) run for all weapons; range in-game shots are skipped.
SPECIAL_WEAPONS = {"minigun"}

REF_SETS_ROOT = os.path.join(ROOT, "refs", "weapons")

# Reference gate defaults (the IoU values can be overridden on the command line).
MIN_IOU = {"side": 0.85, "front": 0.70, "top": 0.75}
DIM_TOLERANCE_PCT = {"length": 3.0, "height": 8.0, "width": 12.0}
MAX_DEVIATIONS = 8

# Index of each named dimension in bench_meta groesse_cm / aabb (W = x, H = y, L = z).
DIM_INDEX = {"width": 0, "height": 1, "length": 2}
AXIS_INDEX = {"x": 0, "y": 1, "z": 2}
# Per view: (weapon axis along image columns, its sign to the right, weapon axis along rows, its sign upwards).
# Muzzle (+z) is image right in view_left and view_top, +y is up in view_left and view_front.
# view_top: rotationX(+90 deg) * rotationY(90 deg) turns +x (weapon right side) to image UP.
# view_front: buildWeaponCheckFrame (client/scene_frame_workbench.cpp, case 5) applies no rotation and the camera
# looks from +z with yaw = PI, so world +x (the same axis that carries the muzzle in view_left) is image RIGHT.
VIEW_AXES = {
    "side": ("z", 1, "y", 1),
    "top": ("z", 1, "x", 1),
    "front": ("x", 1, "y", 1),
}
VIEW_FILES = {"side": "view_left.png", "front": "view_front.png", "top": "view_top.png"}

BTN_AIM = 1 << 8        # 256
BTN_WEAPON_2 = 1 << 18  # 262144


def find_milly_binary(explicit_path=""):
    """Locate the Milly client executable across Windows and Linux build layouts."""
    candidates = []
    if explicit_path:
        candidates.append(explicit_path)
    env_bin = os.environ.get("MILLY_BIN", "").strip()
    if env_bin:
        candidates.append(env_bin)

    win_candidates = [
        os.path.join(ROOT, "build", "release", "bin", "milly.exe"),
        os.path.join(ROOT, "Milly.exe"),
        os.path.join(ROOT, "build", "debug", "bin", "milly.exe"),
    ]
    linux_candidates = [
        os.path.join(ROOT, "Milly"),
        os.path.join(ROOT, "build", "linux-release", "bin", "milly"),
        os.path.join(ROOT, "build", "release", "bin", "milly"),
        os.path.join(ROOT, "build", "linux-debug", "bin", "milly"),
        os.path.join(ROOT, "build", "linux-asan", "bin", "milly"),
    ]
    if sys.platform == "win32":
        candidates.extend(win_candidates + linux_candidates)
    else:
        candidates.extend(linux_candidates + win_candidates)

    for path in candidates:
        if path and os.path.isfile(path):
            return os.path.abspath(path)

    hint = (
        "tools\\build.bat release --no-linux --no-nas"
        if sys.platform == "win32"
        else "./tools/build_linux.sh release"
    )
    raise SystemExit(
        f"ERROR: Milly executable not found. Build first ({hint}) or pass --milly PATH."
    )


def load_font(size, bold=False):
    candidates = []
    if bold:
        candidates += [
            os.path.join(ROOT, "assets", "fonts", "BarlowSemiCondensed-SemiBold.ttf"),
            os.path.join(ROOT, "assets", "fonts", "Rajdhani-Bold.ttf"),
            os.path.join(ROOT, "assets", "fonts", "ChakraPetch-SemiBold.ttf"),
            "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
            "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
            r"C:\Windows\Fonts\segoeuib.ttf",
            r"C:\Windows\Fonts\arialbd.ttf",
            r"C:\Windows\Fonts\consolab.ttf",
        ]
    candidates += [
        os.path.join(ROOT, "assets", "fonts", "BarlowSemiCondensed-Medium.ttf"),
        os.path.join(ROOT, "assets", "fonts", "Rajdhani-Medium.ttf"),
        os.path.join(ROOT, "assets", "fonts", "ChakraPetch-Medium.ttf"),
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        r"C:\Windows\Fonts\segoeui.ttf",
        r"C:\Windows\Fonts\arial.ttf",
        r"C:\Windows\Fonts\consola.ttf",
    ]
    for path in candidates:
        if os.path.exists(path):
            try:
                return ImageFont.truetype(path, size)
            except OSError:
                pass
    return ImageFont.load_default()


def normalize_build(weapon_id, build_text):
    """Build a valid --build loadout string for the requested weapon and optional attachments/skins."""
    if weapon_id in SPECIAL_WEAPONS:
        # Special weapons have no loadout build; --test-workbench-weapon selects them directly.
        return "primary=assault_rifle"
    slot = "secondary" if weapon_id in SECONDARY_WEAPONS else "primary"
    if not build_text or build_text.strip() in ("", "-"):
        return f"{slot}={weapon_id}"
    text = build_text.strip()
    # Already a full loadout string?
    if any(prefix in text for prefix in ("primary=", "secondary=", "special=")):
        return text
    # Already prefixed with a weapon ID (e.g. assault_rifle:optic=holo)?
    if ":" in text.split(";")[0]:
        return f"{slot}={weapon_id};{text}"
    # Shorthand (e.g. "optic=holo,cosmetic=camo_gold")
    return f"{slot}={weapon_id};{weapon_id}:{text}"


def run_milly(milly_bin, cli_args):
    cmd = [milly_bin] + cli_args
    # On headless Linux without DISPLAY, automatically run inside xvfb-run when available.
    if sys.platform != "win32" and not os.environ.get("DISPLAY") and shutil.which("xvfb-run"):
        cmd = ["xvfb-run", "-a", "-s", "-screen 0 1920x1080x24"] + cmd
    res = subprocess.run(cmd, cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if res.returncode != 0:
        print(res.stdout)
        raise SystemExit(f"ERROR: {os.path.basename(milly_bin)} exited with code {res.returncode}")
    return res.stdout


def compute_3d_mask(left_path, empty_path):
    """Exact 3D weapon silhouette from view_left minus view_empty."""
    with_weapon = np.asarray(Image.open(left_path).convert("RGB"), dtype=np.int16)
    without_weapon = np.asarray(Image.open(empty_path).convert("RGB"), dtype=np.int16)
    diff = np.abs(with_weapon - without_weapon).sum(axis=2)
    mask = diff > 18
    mask = ndimage.binary_closing(mask, structure=np.ones((3, 3), bool), iterations=1)
    labels, count = ndimage.label(mask)
    if count == 0:
        return mask
    sizes = ndimage.sum(mask, labels, range(1, count + 1))
    max_size = sizes.max()
    cleaned = np.zeros_like(mask)
    for idx, sz in enumerate(sizes, start=1):
        if sz >= 0.002 * max_size:
            cleaned |= labels == idx
    return cleaned


def segment_reference(image_path, mirror=False, fixed_threshold=0.0):
    """Load a reference image and extract (RGBA cutout, boolean foreground mask)."""
    im = Image.open(image_path).convert("RGBA")
    if mirror:
        im = im.transpose(Image.FLIP_LEFT_RIGHT)
    arr = np.asarray(im)
    alpha = arr[:, :, 3]

    # Case 1: genuine transparent PNG
    if alpha.min() < 240 and (alpha < 128).mean() > 0.05:
        mask = alpha > 40
    else:
        # Case 2: opaque background -> estimate border color via median of all 4 image edges
        rgb = arr[:, :, :3].astype(np.float32)
        h, w, _ = rgb.shape
        border_px = np.concatenate(
            [rgb[0, :, :], rgb[h - 1, :, :], rgb[:, 0, :], rgb[:, w - 1, :]],
            axis=0,
        )
        bg = np.median(border_px, axis=0)
        dist = np.linalg.norm(rgb - bg[None, None, :], axis=2)
        if fixed_threshold > 0.0:
            threshold = float(fixed_threshold)
        else:
            border_dist = np.linalg.norm(border_px - bg[None, :], axis=1)
            threshold = max(22.0, min(95.0, float(np.percentile(border_dist, 95)) * 1.45 + 10.0))
        fg = dist > threshold
        # Flood-fill exterior background from the image edges so bright details inside the weapon stay intact
        bg_candidate = ~fg
        seeds = np.zeros_like(bg_candidate)
        seeds[0, :] = bg_candidate[0, :]
        seeds[-1, :] = bg_candidate[-1, :]
        seeds[:, 0] = bg_candidate[:, 0]
        seeds[:, -1] = bg_candidate[:, -1]
        exterior_bg = ndimage.binary_propagation(seeds, mask=bg_candidate)
        mask = ~exterior_bg

    # Denoise and keep significant connected components
    mask = ndimage.binary_opening(mask, structure=np.ones((3, 3), bool), iterations=1)
    mask = ndimage.binary_closing(mask, structure=np.ones((3, 3), bool), iterations=1)
    labels, count = ndimage.label(mask)
    if count > 0:
        sizes = ndimage.sum(mask, labels, range(1, count + 1))
        max_size = sizes.max()
        cleaned = np.zeros_like(mask)
        for idx, sz in enumerate(sizes, start=1):
            if sz >= 0.008 * max_size:
                cleaned |= labels == idx
        mask = cleaned

    out_arr = arr.copy()
    out_arr[:, :, 3] = np.where(mask, 255, 0).astype(np.uint8)
    return Image.fromarray(out_arr, mode="RGBA"), mask


def draw_cm_grid(image, px_per_cm, origin_x, origin_y, aabb_min_cm=None, aabb_max_cm=None, title_info=None):
    """Draw a calibrated 1 cm coordinate grid (C++ weapon space: +z right, +y up)."""
    base = image.convert("RGBA")
    w, h = base.size
    overlay = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    draw = ImageDraw.Draw(overlay)
    font_s = load_font(max(12, int(h * 0.016)), bold=False)
    font_b = load_font(max(14, int(h * 0.020)), bold=True)

    z_min_cm = int(math.floor(-origin_x / px_per_cm))
    z_max_cm = int(math.ceil((w - origin_x) / px_per_cm))
    y_min_cm = int(math.floor((origin_y - h) / px_per_cm))
    y_max_cm = int(math.ceil(origin_y / px_per_cm))

    # 1 cm minor grid lines (switch to 2 cm if spacing < 5 px)
    fine_step = 1 if px_per_cm >= 5.0 else 2
    for z in range(z_min_cm, z_max_cm + 1):
        x = int(round(origin_x + z * px_per_cm))
        if x < 0 or x >= w:
            continue
        if z == 0:
            draw.line([(x, 0), (x, h)], fill=(255, 195, 65, 185), width=2)
        elif z % 5 == 0:
            draw.line([(x, 0), (x, h)], fill=(130, 200, 255, 105), width=1)
        elif z % fine_step == 0:
            draw.line([(x, 0), (x, h)], fill=(180, 210, 235, 42), width=1)

    for y in range(y_min_cm, y_max_cm + 1):
        py = int(round(origin_y - y * px_per_cm))
        if py < 0 or py >= h:
            continue
        if y == 0:
            draw.line([(0, py), (w, py)], fill=(255, 195, 65, 185), width=2)
        elif y % 5 == 0:
            draw.line([(0, py), (w, py)], fill=(130, 200, 255, 105), width=1)
        elif y % fine_step == 0:
            draw.line([(0, py), (w, py)], fill=(180, 210, 235, 42), width=1)

    # 5 cm axis labels (bottom = z in cm, left = y in cm)
    label_step = 5 if px_per_cm * 5 >= 32 else 10
    for z in range(z_min_cm, z_max_cm + 1):
        if z % label_step != 0:
            continue
        x = int(round(origin_x + z * px_per_cm))
        if 38 <= x <= w - 34:
            color = (255, 215, 95, 245) if z == 0 else (200, 225, 248, 220)
            draw.text((x + 3, h - 24), f"{z:+d}" if z != 0 else "z=0", fill=color, font=font_s)

    for y in range(y_min_cm, y_max_cm + 1):
        if y % label_step != 0:
            continue
        py = int(round(origin_y - y * px_per_cm))
        if 28 <= py <= h - 32:
            color = (255, 215, 95, 245) if y == 0 else (200, 225, 248, 220)
            draw.text((8, py - 15), f"{y:+d}" if y != 0 else "y=0", fill=color, font=font_s)

    # AABB outline & length/height callout
    if aabb_min_cm is not None and aabb_max_cm is not None:
        x0 = origin_x + aabb_min_cm[2] * px_per_cm
        x1 = origin_x + aabb_max_cm[2] * px_per_cm
        y0 = origin_y - aabb_max_cm[1] * px_per_cm
        y1 = origin_y - aabb_min_cm[1] * px_per_cm
        draw.rectangle([x0, y0, x1, y1], outline=(105, 240, 155, 160), width=1)
        length_cm = aabb_max_cm[2] - aabb_min_cm[2]
        height_cm = aabb_max_cm[1] - aabb_min_cm[1]
        draw.text(
            (x0 + 4, max(6, y0 - 24)),
            f"L = {length_cm:.1f} cm  |  H = {height_cm:.1f} cm",
            fill=(130, 250, 175, 240),
            font=font_b,
        )

    # 10 cm scale bar top right
    bar_px = int(round(10.0 * px_per_cm))
    if 30 <= bar_px <= w // 3:
        bx1 = w - 24
        bx0 = bx1 - bar_px
        by = 40
        label = "10 cm (1 grid = 1 cm)"
        bbox = draw.textbbox((0, 0), label, font=font_s)
        lw = bbox[2] - bbox[0]
        box_x0 = min(bx0, bx1 - lw) - 8
        draw.rectangle([box_x0, by - 26, bx1 + 8, by + 10], fill=(16, 20, 26, 185))
        draw.text((bx1 - lw, by - 23), label, fill=(240, 245, 250, 245), font=font_s)
        draw.line([(bx0, by), (bx1, by)], fill=(245, 248, 252, 245), width=3)
        draw.line([(bx0, by - 5), (bx0, by + 5)], fill=(245, 248, 252, 245), width=2)
        draw.line([(bx1, by - 5), (bx1, by + 5)], fill=(245, 248, 252, 245), width=2)

    if title_info:
        bbox = draw.textbbox((0, 0), title_info, font=font_b)
        tw = bbox[2] - bbox[0]
        draw.rectangle([10, 8, max(540, tw + 32), 38], fill=(16, 20, 26, 185))
        draw.text((18, 12), title_info, fill=(245, 248, 252, 245), font=font_b)

    return Image.alpha_composite(base, overlay).convert("RGB")


def crop_reference(ref_rgba, ref_mask):
    """Tightly crop a segmented reference to its silhouette."""
    ys, xs = np.where(ref_mask)
    if len(xs) == 0:
        raise SystemExit("ERROR: 3D mask or reference mask is empty.")
    x0, x1, y0, y1 = int(xs.min()), int(xs.max()), int(ys.min()), int(ys.max())
    return ref_rgba.crop((x0, y0, x1 + 1, y1 + 1)), ref_mask[y0:y1 + 1, x0:x1 + 1]


def scale_reference(ref_rgba, ref_mask, target_w, target_h):
    """Resize a cropped reference (image and mask) to the target pixel size."""
    scaled = ref_rgba.resize((target_w, target_h), Image.Resampling.LANCZOS)
    mask = Image.fromarray(ref_mask.astype(np.uint8) * 255).resize((target_w, target_h), Image.Resampling.NEAREST)
    return scaled, np.asarray(mask) > 127


def place_mask(ref_mask, shape, ox, oy):
    """Paste ref_mask at (ox, oy) into an empty canvas of the given (h, w) shape, clipping at the edges."""
    h, w = shape
    th, tw = ref_mask.shape
    canvas = np.zeros((h, w), dtype=bool)
    sx0, sy0 = max(0, -ox), max(0, -oy)
    dx0, dy0 = max(0, ox), max(0, oy)
    cw = min(tw - sx0, w - dx0)
    ch = min(th - sy0, h - dy0)
    if cw > 0 and ch > 0:
        canvas[dy0:dy0 + ch, dx0:dx0 + cw] = ref_mask[sy0:sy0 + ch, sx0:sx0 + cw]
    return canvas


def mask_iou(a, b):
    union = np.logical_or(a, b).sum()
    return float(np.logical_and(a, b).sum()) / float(union) if union > 0 else 0.0


def render_comparison(view_im, mask_3d, ref_scaled, ref_full_mask, ox, oy, iou):
    """Build the overlay and the colored contour diff for an already aligned reference."""
    w, h = view_im.size

    # 1) Semi-transparent overlay (48% reference photo over 3D view + cyan reference contour)
    overlay = view_im.convert("RGBA")
    ref_layer = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    ref_arr = np.asarray(ref_scaled).copy()
    ref_arr[:, :, 3] = (ref_arr[:, :, 3].astype(np.float32) * 0.48).astype(np.uint8)
    ref_layer.paste(Image.fromarray(ref_arr, mode="RGBA"), (ox, oy))
    overlay = Image.alpha_composite(overlay, ref_layer)
    ref_edge = np.logical_xor(ref_full_mask, ndimage.binary_erosion(ref_full_mask, iterations=2))
    ov_arr = np.asarray(overlay).copy()
    ov_arr[ref_edge] = [70, 235, 255, 255]
    overlay_im = Image.fromarray(ov_arr, mode="RGBA").convert("RGB")

    # 2) Colored contour diff: Green = match, Red = 3D protrudes, Blue = reference missing in 3D
    diff_arr = (np.asarray(view_im.convert("RGB"), dtype=np.float32) * 0.35).astype(np.uint8)
    both = np.logical_and(mask_3d, ref_full_mask)
    only_3d = np.logical_and(mask_3d, ~ref_full_mask)
    only_ref = np.logical_and(~mask_3d, ref_full_mask)
    diff_arr[both] = (diff_arr[both].astype(np.float32) * 0.4 + np.array([50, 210, 105]) * 0.6).astype(np.uint8)
    diff_arr[only_3d] = [235, 65, 65]
    diff_arr[only_ref] = [65, 145, 255]
    diff_im = Image.fromarray(diff_arr, mode="RGB")

    d = ImageDraw.Draw(diff_im)
    f = load_font(max(13, int(h * 0.018)), bold=True)
    legend = f"IoU: {100.0 * iou:.1f}%  |  Green: match  |  Red: 3D overhang  |  Blue: missing ref"
    bbox = d.textbbox((0, 0), legend, font=f)
    d.rectangle([10, h - 40, max(620, bbox[2] - bbox[0] + 30), h - 8], fill=(16, 20, 26))
    d.text((18, h - 34), legend, fill=(240, 245, 250), font=f)
    return overlay_im, diff_im


def build_reference_comparison(left_im, mask_3d, ref_path, mirror, offset_cm, px_per_cm, ref_threshold=0.0):
    """Single-image path: align a side profile to the 3D mask (length-matched), return overlay, diff, IoU (%)."""
    return align_side_reference(left_im, mask_3d, ref_path, mirror, offset_cm, px_per_cm, ref_threshold)[:3]


def align_side_reference(left_im, mask_3d, ref_path, mirror, offset_cm, px_per_cm, ref_threshold=0.0):
    """Like build_reference_comparison, but also return the placed reference mask."""
    ref_rgba, ref_mask = segment_reference(ref_path, mirror=mirror, fixed_threshold=ref_threshold)
    ys3, xs3 = np.where(mask_3d)
    if len(xs3) == 0:
        raise SystemExit("ERROR: 3D mask or reference mask is empty.")
    ref_crop, ref_m_crop = crop_reference(ref_rgba, ref_mask)

    # Scale proportionally to the 3D weapon length (side-view width)
    w3_min, w3_max = int(xs3.min()), int(xs3.max())
    target_w = max(8, w3_max - w3_min + 1)
    target_h = max(8, int(round(ref_crop.height * (target_w / max(1, ref_crop.width)))))
    ref_scaled, ref_m_scaled = scale_reference(ref_crop, ref_m_crop, target_w, target_h)

    cx3 = 0.5 * (w3_min + w3_max)
    cy3 = float(ys3.mean())
    ys_ms, _ = np.where(ref_m_scaled)
    cyr = float(ys_ms.mean()) if len(ys_ms) > 0 else 0.5 * target_h

    base_x = int(round(cx3 - 0.5 * target_w + offset_cm[0] * px_per_cm))
    base_y = int(round(cy3 - cyr - offset_cm[1] * px_per_cm))

    # Vertical fine search (+/- 18 px) for optimal IoU when no manual offset is specified
    best_ox, best_oy = base_x, base_y
    best_iou = -1.0
    if offset_cm == (0.0, 0.0):
        for dy in range(-18, 19, 3):
            iou = mask_iou(mask_3d, place_mask(ref_m_scaled, mask_3d.shape, base_x, base_y + dy))
            if iou > best_iou:
                best_iou = iou
                best_oy = base_y + dy

    ref_full_mask = place_mask(ref_m_scaled, mask_3d.shape, best_ox, best_oy)
    iou = mask_iou(mask_3d, ref_full_mask)
    overlay_im, diff_im = render_comparison(left_im, mask_3d, ref_scaled, ref_full_mask, best_ox, best_oy, iou)
    return overlay_im, diff_im, 100.0 * iou, ref_full_mask


def mask_bbox(mask):
    """Inclusive-exclusive pixel bounding box (x0, y0, x1, y1) of a non-empty mask."""
    ys, xs = np.where(mask)
    if len(xs) == 0:
        raise SystemExit("ERROR: 3D mask or reference mask is empty.")
    return int(xs.min()), int(ys.min()), int(xs.max()) + 1, int(ys.max()) + 1


def view_px_per_cm(mask_3d, view, aabb_min_cm, aabb_max_cm):
    """Pixel scale of one studio view, from the 3D silhouette bbox and the model's bounding box."""
    u_axis, _, v_axis, _ = VIEW_AXES[view]
    x0, y0, x1, y1 = mask_bbox(mask_3d)
    size_u = aabb_max_cm[AXIS_INDEX[u_axis]] - aabb_min_cm[AXIS_INDEX[u_axis]]
    size_v = aabb_max_cm[AXIS_INDEX[v_axis]] - aabb_min_cm[AXIS_INDEX[v_axis]]
    return ((x1 - x0) + (y1 - y0)) / max(1e-6, size_u + size_v)


def best_translation(mask_3d, ref_mask, coarse=6, slack=48):
    """Find the (ox, oy) position of ref_mask on mask_3d with the best IoU (coarse grid, then 1 px).

    The reference may extend beyond the canvas: its full pixel count always enters the union.
    """
    h, w = mask_3d.shape
    th, tw = ref_mask.shape
    x0, y0, x1, y1 = mask_bbox(mask_3d)
    total = int(mask_3d.sum()) + int(ref_mask.sum())

    def score(ox, oy):
        dx0, dy0 = max(0, ox), max(0, oy)
        dx1, dy1 = min(w, ox + tw), min(h, oy + th)
        if dx1 <= dx0 or dy1 <= dy0:
            return 0.0
        inter = np.count_nonzero(mask_3d[dy0:dy1, dx0:dx1] & ref_mask[dy0 - oy:dy1 - oy, dx0 - ox:dx1 - ox])
        return inter / max(1, total - inter)

    cx = int(round(0.5 * (x0 + x1) - 0.5 * tw))
    cy = int(round(0.5 * (y0 + y1) - 0.5 * th))
    rx = abs((x1 - x0) - tw) // 2 + slack
    ry = abs((y1 - y0) - th) // 2 + slack
    best = (score(cx, cy), cx, cy)
    for oy in range(cy - ry, cy + ry + 1, coarse):
        for ox in range(cx - rx, cx + rx + 1, coarse):
            value = score(ox, oy)
            if value > best[0]:
                best = (value, ox, oy)
    _, bx, by = best
    for oy in range(by - coarse, by + coarse + 1):
        for ox in range(bx - coarse, bx + coarse + 1):
            value = score(ox, oy)
            if value > best[0]:
                best = (value, ox, oy)
    return best[1], best[2]


def find_deviations(mask_3d, ref_full_mask, view, px_per_cm, aabb_min_cm, aabb_max_cm, limit=MAX_DEVIATIONS):
    """Largest connected mismatch regions of one view, located in Milly weapon coordinates (cm)."""
    u_axis, u_sign, v_axis, v_sign = VIEW_AXES[view]
    x0, y0, _, _ = mask_bbox(mask_3d)
    u_edge = (aabb_min_cm if u_sign > 0 else aabb_max_cm)[AXIS_INDEX[u_axis]]
    v_edge = (aabb_max_cm if v_sign > 0 else aabb_min_cm)[AXIS_INDEX[v_axis]]

    def to_u(px):
        return u_edge + u_sign * (px - x0) / px_per_cm

    def to_v(py):
        return v_edge - v_sign * (py - y0) / px_per_cm

    def span(a, b):
        return [round(float(min(a, b)), 1), round(float(max(a, b)), 1)]

    found = []
    for kind, region in (("overhang", mask_3d & ~ref_full_mask), ("missing", ref_full_mask & ~mask_3d)):
        # A 3x3 opening drops the 1-2 px slivers along the contour.
        region = ndimage.binary_opening(region, structure=np.ones((3, 3), bool))
        labels, _ = ndimage.label(region, structure=np.ones((3, 3), bool))
        for index, (rows, cols) in enumerate(ndimage.find_objects(labels), start=1):
            ys, xs = np.nonzero(labels[rows, cols] == index)
            u_range = span(to_u(cols.start), to_u(cols.stop))
            v_range = span(to_v(rows.start), to_v(rows.stop))
            where = (
                f"{u_axis}={u_range[0]:+.1f}..{u_range[1]:+.1f}, {v_axis}={v_range[0]:+.1f}..{v_range[1]:+.1f} cm"
            )
            verb = "has excess material" if kind == "overhang" else "lacks material"
            found.append(
                {
                    "type": kind,
                    "area_cm2": round(len(xs) / (px_per_cm * px_per_cm), 2),
                    "center_cm": {
                        u_axis: round(float(to_u(cols.start + xs.mean() + 0.5)), 1),
                        v_axis: round(float(to_v(rows.start + ys.mean() + 0.5)), 1),
                    },
                    "bbox_cm": {u_axis: u_range, v_axis: v_range},
                    "hint": f"3D model {verb} at {where}",
                }
            )
    found.sort(key=lambda d: d["area_cm2"], reverse=True)
    return found[:limit]


def compare_set_view(view_im, mask_3d, ref_path, view, dimensions_cm, aabb_min_cm, aabb_max_cm):
    """Compare one view of a reference set: absolute-scale the reference, align it, measure IoU and deviations."""
    ref_rgba, ref_mask = segment_reference(ref_path)
    ref_crop, ref_m_crop = crop_reference(ref_rgba, ref_mask)
    px_per_cm = view_px_per_cm(mask_3d, view, aabb_min_cm, aabb_max_cm)
    if view == "front":
        # Height-matched: spec height if known, else the 3D silhouette height.
        _, y0, _, y1 = mask_bbox(mask_3d)
        height_cm = dimensions_cm.get("height")
        target_h = max(8, int(round(height_cm * px_per_cm))) if height_cm else y1 - y0
        target_w = max(8, int(round(ref_crop.width * target_h / ref_crop.height)))
    else:
        # Absolute spec length, so a wrong model length shows up as mismatch.
        target_w = max(8, int(round(dimensions_cm["length"] * px_per_cm)))
        target_h = max(8, int(round(ref_crop.height * target_w / ref_crop.width)))
    ref_scaled, ref_m_scaled = scale_reference(ref_crop, ref_m_crop, target_w, target_h)
    ox, oy = best_translation(mask_3d, ref_m_scaled)

    # Grow the canvas when the reference reaches past the studio frame, so nothing is silently clipped.
    h, w = mask_3d.shape
    pad = max(0, -ox, -oy, ox + target_w - w, oy + target_h - h)
    if pad:
        padded = Image.new("RGB", (w + 2 * pad, h + 2 * pad), view_im.convert("RGB").getpixel((0, 0)))
        padded.paste(view_im.convert("RGB"), (pad, pad))
        view_im, mask_3d = padded, np.pad(mask_3d, pad)
        ox, oy = ox + pad, oy + pad

    ref_full_mask = place_mask(ref_m_scaled, mask_3d.shape, ox, oy)
    iou = mask_iou(mask_3d, ref_full_mask)
    overlay_im, diff_im = render_comparison(view_im, mask_3d, ref_scaled, ref_full_mask, ox, oy, iou)
    return {
        "overlay": overlay_im,
        "diff": diff_im,
        "iou": iou,
        "deviations": find_deviations(mask_3d, ref_full_mask, view, px_per_cm, aabb_min_cm, aabb_max_cm),
    }


def resolve_reference(reference, weapon_id, no_reference=False, sets_root=None):
    """Return (kind, path) with kind "none", "image" or "set"."""
    if reference:
        if os.path.isdir(reference):
            return "set", reference
        if not os.path.exists(reference):
            raise SystemExit(f"ERROR: Reference image not found: {reference}")
        return "image", reference
    if not no_reference:
        candidate = os.path.join(sets_root or REF_SETS_ROOT, weapon_id)
        if os.path.isfile(os.path.join(candidate, "reference.json")):
            return "set", candidate
    return "none", ""


def load_reference_set(set_dir, weapon_id):
    """Read reference.json; return (data, list of problems that make the set unusable)."""
    path = os.path.join(set_dir, "reference.json")
    try:
        with open(path, "r", encoding="utf-8") as f:
            data = json.load(f)
    except (OSError, ValueError) as error:
        return {}, [f"reference set unreadable: {path} ({error})"]
    if data.get("status") != "ok":
        return data, [f"reference set status is '{data.get('status')}', not 'ok': rebuild the set in {set_dir}"]
    problems = []
    if data.get("weapon_id") not in (None, weapon_id):
        problems.append(f"reference set belongs to '{data.get('weapon_id')}', not '{weapon_id}'")
    length = (data.get("dimensions_cm") or {}).get("length")
    if not isinstance(length, (int, float)) or length <= 0:
        problems.append("reference set has no positive dimensions_cm.length")
    return data, problems


def check_dimensions(size_cm, spec_cm):
    """Compare overall model dimensions (groesse_cm) with the spec; return (report, failures)."""
    report, failures = {}, []
    for name, tolerance in DIM_TOLERANCE_PCT.items():
        model = float(size_cm[DIM_INDEX[name]])
        spec = spec_cm.get(name)
        deviation = 100.0 * (model - spec) / spec if spec else None
        report[name] = {
            "model_cm": round(model, 2),
            "spec_cm": spec,
            "deviation_pct": None if deviation is None else round(deviation, 2),
            "tolerance_pct": tolerance,
        }
        if deviation is not None and abs(deviation) > tolerance:
            failures.append(
                f"{name} {model:.1f} cm deviates {deviation:+.1f}% from spec {spec:.1f} cm "
                f"(tolerance {tolerance:.0f}%)"
            )
    return report, failures


def evaluate_reference(kind, path, out_dir, weapon_id, meta, min_iou, ref_mirror=False, ref_offset_cm=(0.0, 0.0),
                       ref_threshold=0.0):
    """Run the reference gate on the rendered studio views in out_dir and save the overlay / diff images."""
    result = {
        "failures": [],
        "views": {},
        "images": {},
        "dimensions": {},
        "info": {"kind": kind, "path": os.path.abspath(path) if path else None},
    }
    if kind == "none":
        return result
    failures = result["failures"]

    def view_inputs(view):
        view_path = os.path.join(out_dir, VIEW_FILES[view])
        mask = compute_3d_mask(view_path, os.path.join(out_dir, "view_empty.png"))
        return Image.open(view_path).convert("RGB"), mask

    def record(view, overlay, diff, iou, deviations):
        threshold = min_iou[view]
        passed = iou >= threshold
        result["views"][view] = {
            "iou": round(iou, 4),
            "threshold": threshold,
            "passed": passed,
            "deviations": deviations,
        }
        result["images"][view] = {"overlay": overlay, "diff": diff, "iou": 100.0 * iou}
        if not passed:
            failures.append(f"{view} IoU {iou:.3f} below {threshold:.2f}")
        if view == "side":
            overlay.save(os.path.join(out_dir, "ref_overlay.png"))
            diff.save(os.path.join(out_dir, "ref_diff.png"))
        else:
            diff.save(os.path.join(out_dir, f"ref_diff_{view}.png"))

    aabb_min, aabb_max = meta.get("aabb_min_cm"), meta.get("aabb_max_cm")
    if kind == "image":
        left_im, mask_3d = view_inputs("side")
        overlay, diff, iou_pct, ref_full = align_side_reference(
            left_im, mask_3d, path, ref_mirror, ref_offset_cm, meta["pixel_pro_cm"], ref_threshold
        )
        px_per_cm = view_px_per_cm(mask_3d, "side", aabb_min, aabb_max)
        deviations = find_deviations(mask_3d, ref_full, "side", px_per_cm, aabb_min, aabb_max)
        record("side", overlay, diff, iou_pct / 100.0, deviations)
        return result

    data, problems = load_reference_set(path, weapon_id)
    result["info"].update(
        {key: data.get(key) for key in ("status", "dimensions_cm", "dimension_source")}
    )
    if problems:
        failures.extend(problems)
        return result
    spec = data["dimensions_cm"]
    result["dimensions"], dimension_failures = check_dimensions(meta["groesse_cm"], spec)
    failures.extend(dimension_failures)
    for view in ("side", "front", "top"):
        name = ((data.get("views") or {}).get(view) or {}).get("file") or f"{view}.png"
        ref_path = os.path.join(path, name)
        if not os.path.isfile(ref_path):
            failures.append(f"reference set lacks the {view} view: {ref_path}")
            continue
        view_im, mask_3d = view_inputs(view)
        try:
            compared = compare_set_view(view_im, mask_3d, ref_path, view, spec, aabb_min, aabb_max)
        except (SystemExit, OSError) as error:
            failures.append(f"{view} comparison failed: {error}")
            continue
        record(view, compared["overlay"], compared["diff"], compared["iou"], compared["deviations"])
    return result


def geometry_is_clean(meta):
    return bool(meta["geometrie_aktuell"]["sauber"]) and bool(meta["geometrie_komplett"]["sauber"])


def decide_exit_code(geometry_clean, gate_failures, gate_enabled=True):
    """0 = pass, 1 = geometry failure (takes precedence), 2 = reference gate failure."""
    if not geometry_clean:
        return 1
    return 2 if gate_enabled and gate_failures else 0


def build_report(weapon_id, build, meta, gate, gate_enabled=True):
    clean = geometry_is_clean(meta)
    failures = [] if clean else ["geometry check failed (see geometry summary)"]
    failures += gate["failures"]
    return {
        "weapon_id": weapon_id,
        "build": build,
        "passed": decide_exit_code(clean, gate["failures"], gate_enabled) == 0,
        "gate_enabled": gate_enabled,
        "failures": failures,
        "geometry": {
            "clean": clean,
            "parts": meta.get("teile_anzahl"),
            "current": meta["geometrie_aktuell"],
            "full": meta["geometrie_komplett"],
        },
        "dimensions": gate["dimensions"],
        "reference": gate["info"],
        "views": gate["views"],
    }


def write_report(out_dir, report):
    path = os.path.join(out_dir, "report.json")
    with open(path, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)
        f.write("\n")
    return path


def print_gate_summary(report):
    if report["reference"]["kind"] == "none":
        print("  Reference gate: no reference")
        return
    failed = any(not v["passed"] for v in report["views"].values())
    failed = failed or any(f != "geometry check failed (see geometry summary)" for f in report["failures"])
    note = "" if report["gate_enabled"] else " (reported only, --no-gate)"
    print(f"  Reference gate: {'FAIL' if failed else 'PASS'}{note}")
    for view, entry in report["views"].items():
        print(f"    {view:<5} IoU {entry['iou']:.3f} / {entry['threshold']:.2f}  {'ok' if entry['passed'] else 'FAIL'}")
    for failure in report["failures"]:
        print(f"    - {failure}")
    for view, entry in report["views"].items():
        if not entry["passed"]:
            for dev in entry["deviations"][:3]:
                print(f"    {view}: {dev['type']} {dev['area_cm2']:.1f} cm2: {dev['hint']}")


def fit_tile(im, target_w, target_h, bg=(26, 30, 36)):
    """Scale image proportionally into (target_w, target_h) with letterboxing."""
    w, h = im.size
    scale = min(target_w / w, target_h / h)
    nw = max(1, int(round(w * scale)))
    nh = max(1, int(round(h * scale)))
    resized = im.resize((nw, nh), Image.Resampling.LANCZOS)
    tile = Image.new("RGB", (target_w, target_h), bg)
    tile.paste(resized, ((target_w - nw) // 2, (target_h - nh) // 2))
    return tile


def label_tile(im, title, subtitle=None, border_color=(64, 74, 88)):
    w, h = im.size
    out = im.copy()
    draw = ImageDraw.Draw(out)
    f_t = load_font(18, bold=True)
    f_u = load_font(14, bold=False)
    bar_h = 30
    draw.rectangle([0, 0, w, bar_h], fill=(18, 22, 28))
    draw.text((10, 5), title, fill=(240, 245, 252), font=f_t)
    if subtitle:
        bbox = draw.textbbox((0, 0), subtitle, font=f_u)
        tw = bbox[2] - bbox[0]
        draw.text((w - tw - 10, 7), subtitle, fill=(165, 190, 215), font=f_u)
    draw.rectangle([0, 0, w - 1, h - 1], outline=border_color, width=2)
    return out


def build_contact_sheet(out_dir, weapon_id, meta, tiles, ref_data=None):
    """Assemble all inspection views into a single contact sheet (pruefblatt_<weapon_id>.png)."""
    pad = 14
    header_h = 78
    k_w, k_h = 560, 315
    cols = 3
    total_w = pad + cols * (k_w + pad)

    studio_hands_tile = (
        ("7. Studio Hands (3/4)", "pose.hands = true", tiles["studio_hands"])
        if "studio_hands" in tiles
        else ("1b. Left (Clean Studio)", "No grid overlay", tiles["left"])
    )
    has_ingame = ("hand" in tiles) or ("ads" in tiles)

    ref_data = ref_data or {}
    side = ref_data.get("side")
    extra_diffs = [
        (f"Ref Diff {view.title()}", f"IoU {ref_data[view]['iou']:.1f}%", ref_data[view]["diff"])
        for view in ("front", "top")
        if view in ref_data
    ]

    if side is not None:
        rows = [
            [
                ("1. Left + 1 cm Grid", "C++ (+z right, +y up)", tiles["left_grid"]),
                ("Ref Overlay", f"IoU {side['iou']:.1f}%", side["overlay"]),
                ("Ref Contour Diff", "Green=OK / Red=3D / Blue=Ref", side["diff"]),
            ],
            [
                ("2. Right", "Muzzle left", tiles["right"]),
                ("3. Top", "Top-down width & alignment", tiles["top"]),
                ("4. Bottom", "Underside view", tiles["bottom"]),
            ],
            [
                ("5. Front", "Cross-section / muzzle", tiles["front"]),
                ("6. 3/4 Angle", "Perspective check", tiles["angle"]),
                studio_hands_tile,
            ],
        ]
        if has_ingame:
            rows.append(
                [
                    ("8. In-Game Hand Pose", "Range first-person", tiles.get("hand")),
                    ("9. In-Game ADS Sight", "Iron sights / optic", tiles.get("ads")),
                    ("1b. Left (Clean Studio)", "No grid overlay", tiles["left"]),
                ]
            )
    else:
        rows = [
            [
                ("1. Left + 1 cm Grid", "C++ (+z right, +y up)", tiles["left_grid"]),
                ("2. Right", "Muzzle left", tiles["right"]),
                ("6. 3/4 Angle", "Perspective check", tiles["angle"]),
            ],
            [
                ("3. Top", "Top-down width & alignment", tiles["top"]),
                ("4. Bottom", "Underside view", tiles["bottom"]),
                ("5. Front", "Cross-section / muzzle", tiles["front"]),
            ],
        ]
        if has_ingame:
            rows.append(
                [
                    studio_hands_tile,
                    ("8. In-Game Hand Pose", "Range first-person", tiles.get("hand")),
                    ("9. In-Game ADS Sight", "Iron sights / optic", tiles.get("ads")),
                ]
            )
        elif "studio_hands" in tiles:
            rows.append(
                [
                    studio_hands_tile,
                    ("1b. Left (Clean Studio)", "No grid overlay", tiles["left"]),
                    None,
                ]
            )

    if extra_diffs:
        rows.insert(1 if side is not None else 0, extra_diffs + [None] * (cols - len(extra_diffs)))

    total_h = header_h + pad + len(rows) * (k_h + pad)
    sheet = Image.new("RGB", (total_w, total_h), (16, 19, 24))
    draw = ImageDraw.Draw(sheet)

    # Header bar with metrics & geometry status badge
    draw.rectangle([0, 0, total_w, header_h], fill=(22, 27, 34))
    draw.line([(0, header_h - 1), (total_w, header_h - 1)], fill=(60, 72, 88), width=2)
    f_title = load_font(26, bold=True)
    f_info = load_font(16, bold=False)
    f_status = load_font(18, bold=True)

    dim = meta["groesse_cm"]
    geo_cur = meta["geometrie_aktuell"]
    geo_full = meta["geometrie_komplett"]
    clean = bool(geo_cur["sauber"]) and bool(geo_full["sauber"])

    draw.text((pad, 10), f"MILLY WEAPON CHECK BENCH  |  {weapon_id.upper()}", fill=(245, 248, 252), font=f_title)
    info = (
        f"Dims (W x H x L): {dim[0]:.1f} x {dim[1]:.1f} x {dim[2]:.1f} cm  |  "
        f"Parts: {meta['teile_anzahl']}  |  "
        f"Full check: {geo_full['gepruefte_attachments']} att., {geo_full['gepruefte_haltungen']} poses, "
        f"{geo_full['z_fights_kritisch']} crit. Z-fights"
    )
    if list(ref_data) == ["side"]:
        info += f"  |  Ref IoU: {side['iou']:.1f}%"
    elif ref_data:
        info += "  |  Ref IoU: " + ", ".join(f"{view} {entry['iou']:.1f}%" for view, entry in ref_data.items())
    draw.text((pad, 46), info, fill=(178, 196, 216), font=f_info)

    status_text = (
        "GEOMETRY: CLEAN (0 islands, 0 crit. Z-fights)"
        if clean
        else (
            f"GEOMETRY: ERRORS (Islands={geo_cur['inseln']}, AttErr={geo_full['attachment_fehler']}, "
            f"PoseErr={geo_full['haltungs_fehler']}, ZF={geo_full['z_fights_kritisch']})"
        )
    )
    status_color = (60, 210, 120) if clean else (245, 85, 85)
    bbox = draw.textbbox((0, 0), status_text, font=f_status)
    sw = bbox[2] - bbox[0]
    draw.rectangle([total_w - sw - 32, 14, total_w - pad, 46], fill=(14, 18, 22), outline=status_color, width=2)
    draw.text((total_w - sw - 23, 19), status_text, fill=status_color, font=f_status)

    for r_idx, row in enumerate(rows):
        y = header_h + pad + r_idx * (k_h + pad)
        for c_idx, entry in enumerate(row):
            if entry is None:
                continue
            title, subtitle, img = entry
            if img is None:
                continue
            x = pad + c_idx * (k_w + pad)
            fitted = fit_tile(img, k_w, k_h)
            tile = label_tile(fitted, title, subtitle)
            sheet.paste(tile, (x, y))

    out_path = os.path.join(out_dir, f"pruefblatt_{weapon_id}.png")
    sheet.save(out_path)
    return out_path


def run_grid_template(args):
    """Step (a): place a true 90-degree side-profile reference image onto a labeled 1 cm grid."""
    if not os.path.exists(args.grid_template):
        raise SystemExit(f"ERROR: Reference image not found: {args.grid_template}")

    length_cm = args.length_cm if args.length_cm and args.length_cm > 0 else 75.0
    ref_rgba, mask = segment_reference(
        args.grid_template,
        mirror=args.ref_mirror,
        fixed_threshold=args.ref_threshold,
    )
    ys, xs = np.where(mask)
    if len(xs) == 0:
        raise SystemExit("ERROR: Could not detect a weapon silhouette in the reference image.")

    x0, x1 = int(xs.min()), int(xs.max())
    y0, y1 = int(ys.min()), int(ys.max())
    crop = ref_rgba.crop((x0, y0, x1 + 1, y1 + 1))

    # 1920x1080 canvas with comfortable margin around the weapon
    cw, ch = 1920, 1080
    px_per_cm = min((cw * 0.78) / length_cm, (ch * 0.66) / max(1.0, length_cm * crop.height / crop.width))
    target_w = max(16, int(round(length_cm * px_per_cm)))
    target_h = max(16, int(round(target_w * crop.height / crop.width)))
    height_cm = target_h / px_per_cm

    scaled = crop.resize((target_w, target_h), Image.Resampling.LANCZOS)
    canvas = Image.new("RGBA", (cw, ch), (28, 33, 40, 255))
    ox = (cw - target_w) // 2
    oy = (ch - target_h) // 2
    canvas.paste(scaled, (ox, oy), scaled)

    # Place origin (z=0, y=0) near the receiver/trigger center
    origin_x = ox + 0.42 * target_w
    origin_y = oy + 0.48 * target_h
    aabb_min_cm = (0.0, (origin_y - (oy + target_h)) / px_per_cm, (ox - origin_x) / px_per_cm)
    aabb_max_cm = (0.0, (origin_y - oy) / px_per_cm, (ox + target_w - origin_x) / px_per_cm)

    title = f"STEP (a) GRID TEMPLATE (90 deg SIDE PROFILE)  |  Target L: {length_cm:.1f} cm  |  Measured H: {height_cm:.1f} cm"
    result = draw_cm_grid(canvas, px_per_cm, origin_x, origin_y, aabb_min_cm, aabb_max_cm, title)

    out_path = args.output if args.output else os.path.join(DEFAULT_OUT, "grid_template.png")
    if os.path.isdir(out_path) or not out_path.lower().endswith(".png"):
        os.makedirs(out_path, exist_ok=True)
        out_path = os.path.join(out_path, "grid_template.png")
    else:
        os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)

    result.save(out_path)
    print(f"Grid template saved: {out_path}")
    print(f"Dimensions: L = {length_cm:.1f} cm, H = {height_cm:.1f} cm, scale = {px_per_cm:.2f} px/cm")
    print(
        f"z-range: {aabb_min_cm[2]:+.1f} .. {aabb_max_cm[2]:+.1f} cm  |  "
        f"y-range: {aabb_min_cm[1]:+.1f} .. {aabb_max_cm[1]:+.1f} cm"
    )


def main():
    parser = argparse.ArgumentParser(
        description="Milly weapon inspection bench (7 studio views incl. hands + 1 cm grid + in-game hand/ADS + reference overlay)."
    )
    parser.add_argument(
        "weapon_id",
        nargs="?",
        help="Weapon ID from config/weapons.toml or special weapon ID (e.g. assault_rifle, pistol, minigun)",
    )
    parser.add_argument("--build", default="", help="Optional build (e.g. 'optic=holo,cosmetic=camo_streak_energy')")
    parser.add_argument(
        "--reference",
        default="",
        help="Side-profile reference image or reference-set directory (default: refs/weapons/<weapon_id> if present)",
    )
    parser.add_argument("--no-reference", action="store_true", help="Do not pick up refs/weapons/<weapon_id>")
    parser.add_argument("--no-gate", action="store_true", help="Report the reference gate without failing on it")
    for view, default in MIN_IOU.items():
        parser.add_argument(
            f"--min-iou-{view}", type=float, default=default, help=f"Minimum {view} IoU (default: {default:.2f})"
        )
    parser.add_argument(
        "--ref-mirror",
        "--ref-spiegeln",
        dest="ref_mirror",
        action="store_true",
        help="Mirror the reference image horizontally (use if muzzle points left)",
    )
    parser.add_argument(
        "--ref-offset",
        "--ref-versatz",
        dest="ref_offset",
        default="0,0",
        help="Manual reference offset in cm (z,y), e.g. '0.5,-0.3'",
    )
    parser.add_argument(
        "--ref-threshold",
        type=float,
        default=0.0,
        help="Optional RGB background distance threshold for reference segmentation (0 = automatic)",
    )
    parser.add_argument(
        "--size",
        "--groesse",
        dest="size",
        default="1600x900",
        help="Resolution of studio views (default: 1600x900)",
    )
    parser.add_argument(
        "--skip-ingame",
        "--ohne-ingame",
        dest="skip_ingame",
        action="store_true",
        help="Skip in-game range hand pose & ADS screenshots (studio hands view is still rendered)",
    )
    parser.add_argument("--output", default="", help="Output directory (or PNG file path with --grid-template)")
    parser.add_argument(
        "--grid-template",
        default="",
        help="Step (a): place a true 90-degree side-profile reference image onto a calibrated 1 cm grid",
    )
    parser.add_argument(
        "--length-cm",
        type=float,
        default=75.0,
        help="Target overall length in cm for --grid-template (default: 75.0)",
    )
    parser.add_argument(
        "--milly",
        default="",
        help="Optional explicit path to the milly executable (auto-detected across Windows/Linux if omitted)",
    )
    args = parser.parse_args()

    if args.grid_template:
        run_grid_template(args)
        return

    if not args.weapon_id:
        parser.error("Please provide a weapon_id (or use --grid-template IMAGE).")

    milly_bin = find_milly_binary(args.milly)
    weapon_id = args.weapon_id.strip()
    out_dir = args.output if args.output else os.path.join(DEFAULT_OUT, weapon_id)
    os.makedirs(out_dir, exist_ok=True)
    full_build = normalize_build(weapon_id, args.build)
    # Never leave a previous run's verdict or diffs behind.
    for stale in ("report.json", "ref_overlay.png", "ref_diff.png", "ref_diff_front.png", "ref_diff_top.png"):
        if os.path.exists(os.path.join(out_dir, stale)):
            os.remove(os.path.join(out_dir, stale))
    try:
        exit_code = run_check(args, milly_bin, weapon_id, out_dir, full_build)
    except SystemExit as error:
        write_report(
            out_dir,
            {"weapon_id": weapon_id, "build": full_build, "passed": False, "failures": [str(error)]},
        )
        raise
    if exit_code:
        sys.exit(exit_code)


def run_check(args, milly_bin, weapon_id, out_dir, full_build):
    """Render, inspect and gate one weapon; return the process exit code."""
    ref_kind, ref_path = resolve_reference(args.reference, weapon_id, args.no_reference)

    # 1) Studio inspection bench (all 8 calibrated renders + metadata + geometry check in one launch)
    print(f"[1/3] Rendering 7 studio views (incl. hands) + empty mask for '{weapon_id}' (build: {full_build}) ...")
    run_milly(
        milly_bin,
        [
            "--hidden",
            "--mute",
            "--sandbox",
            "--scene",
            "range",
            "--test-workbench",
            "--test-workbench-weapon",
            weapon_id,
            "--test-weapon-bench",
            "--build",
            full_build,
            "--window",
            args.size,
            "--resolution",
            args.size,
            "--output",
            out_dir,
        ],
    )

    meta_path = os.path.join(out_dir, "bench_meta.json")
    if not os.path.exists(meta_path):
        raise SystemExit(f"ERROR: {meta_path} was not generated.")
    with open(meta_path, "r", encoding="utf-8") as f:
        meta = json.load(f)
    if meta.get("kennung") != weapon_id:
        raise SystemExit(
            f"ERROR: Requested weapon '{weapon_id}' does not match rendered weapon '{meta.get('kennung')}'."
        )

    tiles = {}
    for key, filename in [
        ("left", "view_left.png"),
        ("right", "view_right.png"),
        ("top", "view_top.png"),
        ("bottom", "view_bottom.png"),
        ("front", "view_front.png"),
        ("angle", "view_angle.png"),
    ]:
        path = os.path.join(out_dir, filename)
        if not os.path.exists(path):
            raise SystemExit(f"ERROR: Expected studio view missing: {path}")
        tiles[key] = Image.open(path).convert("RGB")

    hands_path = os.path.join(out_dir, "view_hands.png")
    if os.path.exists(hands_path):
        tiles["studio_hands"] = Image.open(hands_path).convert("RGB")
    else:
        print("WARNING: view_hands.png not found (rebuild milly to enable the calibrated studio hands view).")

    # 2) In-game hand pose & ADS sight picture (firing range, hidden & muted)
    if weapon_id in SPECIAL_WEAPONS and not args.skip_ingame:
        print(
            f"[2/3] '{weapon_id}' is a special weapon: range shots skipped "
            f"(inspect view_hands.png on the contact sheet; for live killstreak framing see docs/WEAPON_WORKFLOW.md)."
        )
    elif not args.skip_ingame:
        print(f"[2/3] Rendering in-game hand pose & ADS sight picture for '{weapon_id}' ...")
        is_sec = weapon_id in SECONDARY_WEAPONS
        tick_hand = 70 if is_sec else 35
        tick_ads = 85 if is_sec else 48
        btns_hand = BTN_WEAPON_2 if is_sec else 0
        btns_ads = (BTN_WEAPON_2 | BTN_AIM) if is_sec else BTN_AIM

        for key, buttons, tick, target_name in [
            ("hand", btns_hand, tick_hand, "view_ingame_hand.png"),
            ("ads", btns_ads, tick_ads, "view_ingame_ads.png"),
        ]:
            sub = os.path.join(out_dir, f"_ingame_{key}")
            os.makedirs(sub, exist_ok=True)
            cmd = [
                "--hidden",
                "--mute",
                "--fast",
                "--sandbox",
                "--scene",
                "range",
                "--test-no-hud",
                "--build",
                full_build,
                "--screenshot-tick",
                str(tick),
                "--end-tick",
                str(tick + 1),
                "--window",
                "1600x900",
                "--resolution",
                "1600x900",
                "--output",
                sub,
            ]
            if buttons != 0:
                cmd += ["--test-buttons", str(buttons)]
            run_milly(milly_bin, cmd)
            src = os.path.join(sub, "screenshot.png")
            if not os.path.exists(src):
                raise SystemExit(f"ERROR: In-game screenshot not generated: {src}")
            dst = os.path.join(out_dir, target_name)
            shutil.copy2(src, dst)
            tiles[key] = Image.open(dst).convert("RGB")
            shutil.rmtree(sub, ignore_errors=True)
    else:
        print("[2/3] In-game hand pose & ADS skipped (--skip-ingame).")

    # 3) 1 cm coordinate grid + optional side-profile reference diff + contact sheet
    print("[3/3] Drawing 1 cm coordinate grid and building contact sheet ...")
    origin_px = meta.get("ursprung_px") or meta.get("origin_px")
    left_grid = draw_cm_grid(
        tiles["left"],
        meta["pixel_pro_cm"],
        origin_px[0],
        origin_px[1],
        meta["aabb_min_cm"],
        meta["aabb_max_cm"],
    )
    left_grid.save(os.path.join(out_dir, "view_left_grid.png"))
    tiles["left_grid"] = left_grid

    offset_parts = args.ref_offset.split(",")
    offset_cm = (float(offset_parts[0]), float(offset_parts[1])) if len(offset_parts) == 2 else (0.0, 0.0)
    gate = evaluate_reference(
        ref_kind,
        ref_path,
        out_dir,
        weapon_id,
        meta,
        {view: getattr(args, f"min_iou_{view}") for view in MIN_IOU},
        ref_mirror=args.ref_mirror,
        ref_offset_cm=offset_cm,
        ref_threshold=args.ref_threshold,
    )
    sheet_path = build_contact_sheet(out_dir, weapon_id, meta, tiles, ref_data=gate["images"])
    report = build_report(weapon_id, full_build, meta, gate, gate_enabled=not args.no_gate)
    report_path = write_report(out_dir, report)

    dim = meta["groesse_cm"]
    geo_cur = meta["geometrie_aktuell"]
    geo_full = meta["geometrie_komplett"]
    print("")
    print(f"DONE: {sheet_path}")
    print(f"  Dimensions (W x H x L): {dim[0]:.1f} x {dim[1]:.1f} x {dim[2]:.1f} cm  |  Parts: {meta['teile_anzahl']}")
    print(
        f"  Geometry (current): {'CLEAN' if geo_cur['sauber'] else 'ERROR'} "
        f"(islands={geo_cur['inseln']}, crit. Z-fights={geo_cur['z_fights_kritisch']})"
    )
    print(
        f"  Geometry (full):    {'CLEAN' if geo_full['sauber'] else 'ERROR'} "
        f"({geo_full['gepruefte_attachments']} att., {geo_full['gepruefte_haltungen']} poses, "
        f"att_err={geo_full['attachment_fehler']}, pose_err={geo_full['haltungs_fehler']}, "
        f"crit. Z-fights={geo_full['z_fights_kritisch']})"
    )
    if "side" in gate["images"]:
        print(f"  Reference IoU: {gate['images']['side']['iou']:.1f}%")
    print_gate_summary(report)
    print(f"  Report: {report_path}")
    print(f"RESULT: {'PASS' if report['passed'] else 'FAIL'}")

    return decide_exit_code(geometry_is_clean(meta), gate["failures"], not args.no_gate)


if __name__ == "__main__":
    main()
