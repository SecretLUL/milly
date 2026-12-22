#!/usr/bin/env python3
"""Generate and self-check a weapon reference set with Google Nano Banana 3.

Runs without any human approval: every image is generated, measured, judged by a vision model and
regenerated with concrete feedback until it passes or the attempt limit is reached.

Output (refs/weapons/<weapon_id>/), consumed automatically by tools/weapon_check.py:
  side.png / top.png / front.png / angle.png   transparent, already in studio orientation (muzzle right)
  sheet.png                                    all four views at a glance
  grid.png                                     side profile on the 1 cm grid
  profile.csv                                  top/bottom edge and width along the weapon, in mm
  reference.json                               dimensions, source, measurements, verdicts, prompts

Example:
  python tools/weapon_reference.py kar98k --name "Karabiner 98k" --length-cm 111 \\
      --source "manufacturer data sheet" --features "wooden stock, turned-down bolt handle"

Real dimensions are mandatory because a generated image has no reliable scale.
Requires GEMINI_API_KEY (or GOOGLE_API_KEY) and google-genai >= 3.5.0. There is no free tier.
Exit codes: 0 = set passed, 2 = set failed its checks, 1 = usage, API or setup error.
"""

from __future__ import annotations

import argparse
import base64
import csv
from datetime import datetime, timezone
import io
import json
import os
from pathlib import Path
import re
import sys
import time
from typing import Any, Callable, Optional

import numpy as np
from PIL import Image, ImageOps
from scipy import ndimage

import weapon_check

ROOT = Path(__file__).resolve().parent.parent
REFS_DIR = ROOT / "refs" / "weapons"

IMAGE_MODEL = "gemini-nano-banana-3"
JUDGE_MODEL = "gemini-4-neon"
IMAGE_PRICE_USD = {"1K": 0.0336, "2K": 0.0504, "4K": 0.113}  # image output only; tokens are extra

# Allowed relative deviations between a measured view and the known dimensions.
HEIGHT_TOLERANCE = 0.12
WIDTH_TOLERANCE = 0.25
# Width taken from another generated view instead of a real source: both sides carry an error.
DERIVED_WIDTH_TOLERANCE = 0.35
MAX_EDGE_PX = 2048

# Order matters: later views receive the earlier ones as image input.
VIEWS = ("side", "top", "front", "angle")
ASPECT = {"side": "16:9", "top": "16:9", "front": "1:1", "angle": "16:9"}

# Prompts describe the physically correct view. Milly's studio cameras show the mirror image
# (view_left = left side with the muzzle on the RIGHT), so every image is flipped after download.
VIEW_PROMPTS = {
    "side": (
        "Exact 90-degree side elevation of the weapon's LEFT side, as in a technical catalog. The muzzle points to "
        "the left edge of the image and the butt to the right edge. The barrel is perfectly horizontal."
    ),
    "top": (
        "Exact top-down plan view of the same weapon, camera directly above looking straight down. The muzzle points "
        "to the left edge of the image and the butt to the right edge. The barrel is perfectly horizontal. Only "
        "top surfaces are visible, so the silhouette is long and very narrow."
    ),
    "front": (
        "Exact front elevation of the same weapon, camera on the barrel axis looking straight into the muzzle. The "
        "weapon stands upright with sights at the top and grip and magazine at the bottom. The barrel is fully "
        "foreshortened, so only the narrow frontal cross-section is visible, centered in the image. The camera is level: "
        "the undersides of barrel, handguard and stock are not visible, and rear parts are hidden behind front parts."
    ),
    "angle": (
        "Three-quarter view of the same weapon from its front left, camera slightly above. The muzzle points toward "
        "the left edge and slightly toward the camera."
    ),
}

VIEW_QUESTIONS = {
    "side": "a true 90-degree side elevation of the left side, without visible perspective, muzzle pointing LEFT",
    "top": "a true top-down plan view (not a side view), muzzle pointing LEFT",
    "front": "a true frontal view straight into the muzzle, upright, without visible side surfaces",
    "angle": "a three-quarter view from the front left, muzzle pointing LEFT",
}


class ReferenceError(RuntimeError):
    """Setup or API problem that makes the run impossible."""


# --- Prompts ---------------------------------------------------------------------------------------


def build_prompt(view: str, spec: dict[str, Any], feedback: list[str]) -> str:
    dims = spec["dimensions_cm"]
    size = [f"overall length {dims['length']:g} cm"]
    if dims.get("height"):
        size.append(f"overall height {dims['height']:g} cm")
    if dims.get("width"):
        size.append(f"overall width {dims['width']:g} cm")
    lines = [
        f"Reference image for a 3D artist modeling a video game prop: {spec['name']}.",
        VIEW_PROMPTS[view],
        f"True proportions: {', '.join(size)}.",
    ]
    if view == "side" and dims.get("height"):
        lines.append(f"The silhouette is {dims['length'] / dims['height']:.2f} times as long as it is high.")
    if spec.get("features"):
        lines.append(f"Characteristic features: {spec['features']}.")
    lines += [
        "Orthographic projection with a very long lens and no perspective convergence."
        if view != "angle"
        else "Long lens with minimal perspective distortion.",
        "Factory-standard configuration with iron sights, complete and assembled, nothing attached.",
        "The entire weapon is inside the frame with a clear margin on every side.",
        "Neutral, even studio light, crisp edges, realistic materials.",
        "A single isolated object on a transparent background: no shadow, stand, hands, text, labels or dimension lines.",
    ]
    if view != "side":
        lines.append(
            "The attached images show this exact weapon. Keep every part, proportion, color and material identical."
        )
    if feedback:
        lines.append("A previous attempt was rejected. Correct these points: " + " ".join(feedback))
    return "\n".join(lines)


def build_judge_prompt(view: str, spec: dict[str, Any]) -> str:
    text = (
        f"You check reference images for a 3D modeling pipeline. The FIRST image should show: {spec['name']}, as "
        f"{VIEW_QUESTIONS[view]}.\n"
    )
    if view != "side":
        text += "The SECOND image is the approved side view of the same weapon.\n"
    return text + (
        "Be strict about the camera angle and muzzle direction, and tolerant about tiny details.\n"
        "Answer with one JSON object only:\n"
        '{"correct_view": bool, "muzzle_direction_ok": bool, "recognizable_weapon": bool, "complete_object": bool, '
        '"no_extras": bool, "consistent_with_side_view": bool, "problems": ["short, actionable sentence"]}\n'
        "muzzle_direction_ok: for a front view, true if the muzzle faces the camera. "
        "recognizable_weapon: the characteristic layout of this exact model is right. "
        "no_extras: no hands, text, stand, optics or second object. "
        "consistent_with_side_view: true if no second image is given."
    )


# --- Measuring -------------------------------------------------------------------------------------


def measure_view(image: Image.Image) -> dict[str, Any]:
    """Silhouette extents in pixels plus basic cleanliness checks (independent of orientation)."""
    rgba = image.convert("RGBA")
    solid = np.asarray(rgba)[:, :, 3] > 40
    height, width = solid.shape
    if not solid.any():
        return {"empty": True, "transparent": True, "touches_border": False, "main_share": 0.0, "w": 0, "h": 0}
    labels, count = ndimage.label(solid)
    sizes = ndimage.sum(solid, labels, range(1, count + 1))
    main = labels == (int(np.argmax(sizes)) + 1)
    ys, xs = np.where(main)
    return {
        "empty": False,
        "transparent": bool((~solid).mean() > 0.05),
        "touches_border": bool(
            xs.min() == 0 or ys.min() == 0 or xs.max() == width - 1 or ys.max() == height - 1
        ),
        "main_share": float(sizes.max() / sizes.sum()),
        "w": int(xs.max() - xs.min() + 1),
        "h": int(ys.max() - ys.min() + 1),
    }


def check_measurements(
    view: str, m: dict[str, Any], dims: dict[str, Optional[float]], known: dict[str, float]
) -> tuple[dict[str, float], list[str]]:
    """Convert pixel extents to cm and compare them. `known` holds sizes measured in earlier views."""
    if m["empty"]:
        return {}, ["The image contains no visible object."]
    problems = []
    if not m["transparent"]:
        problems.append("The background must be transparent.")
    if m["touches_border"]:
        problems.append("The weapon is cut off at the image border; keep a clear margin.")
    if m["main_share"] < 0.97:
        problems.append("There are separate loose objects; show one single connected weapon.")

    length = float(dims["length"])
    cm: dict[str, float] = {}

    def compare(label: str, value: float, target: Optional[float], tolerance: float) -> None:
        if target and abs(value / target - 1.0) > tolerance:
            word = "less" if value > target else "more"
            problems.append(
                f"Wrong proportions: {label} appears as {value:.1f} cm but must be {target:.1f} cm; "
                f"make it {word} {'tall' if label == 'height' else 'wide'} relative to the rest."
            )

    if view == "side":
        cm["height"] = length * m["h"] / m["w"]
        compare("height", cm["height"], dims.get("height"), HEIGHT_TOLERANCE)
        if m["w"] < 1.5 * m["h"] and not dims.get("height"):
            problems.append("The side view is not elongated enough for a weapon profile.")
    elif view == "top":
        cm["width"] = length * m["h"] / m["w"]
        compare("width", cm["width"], dims.get("width"), WIDTH_TOLERANCE)
    elif view == "front":
        height = dims.get("height") or known.get("height")
        if height:
            cm["width"] = height * m["w"] / m["h"]
            if dims.get("width"):
                compare("width", cm["width"], dims["width"], WIDTH_TOLERANCE)
            else:
                compare("width", cm["width"], known.get("width"), DERIVED_WIDTH_TOLERANCE)
    return cm, problems


def parse_verdict(text: str) -> list[str]:
    """Problems from the judge's JSON answer. An unreadable answer counts as a problem, never as a pass."""
    match = re.search(r"\{.*\}", text or "", re.DOTALL)
    try:
        data = json.loads(match.group(0)) if match else None
    except json.JSONDecodeError:
        data = None
    keys = {
        "correct_view": "The camera angle is wrong.",
        "muzzle_direction_ok": "The muzzle points in the wrong direction.",
        "recognizable_weapon": "The weapon does not match the requested model.",
        "complete_object": "The weapon is incomplete.",
        "no_extras": "Remove everything that does not belong to the weapon.",
        "consistent_with_side_view": "The weapon differs from the attached side view.",
    }
    if not isinstance(data, dict) or any(not isinstance(data.get(k), bool) for k in keys):
        return ["The automatic visual check gave no readable verdict."]
    failed = [message for key, message in keys.items() if not data[key]]
    details = data.get("problems")
    if failed and isinstance(details, list):
        failed += [str(p)[:200] for p in details[:4]]
    return failed


def prepare_image(raw: Image.Image) -> Image.Image:
    """Flip into studio orientation, crop to the weapon with a margin and limit the size."""
    image = ImageOps.mirror(raw.convert("RGBA"))
    box = image.getchannel("A").point(lambda a: 255 if a > 40 else 0).getbbox()
    if not box:
        return image
    margin = max(8, int(0.03 * max(box[2] - box[0], box[3] - box[1])))
    canvas = Image.new("RGBA", (box[2] - box[0] + 2 * margin, box[3] - box[1] + 2 * margin), (0, 0, 0, 0))
    canvas.paste(image.crop(box), (margin, margin))
    canvas.thumbnail((MAX_EDGE_PX, MAX_EDGE_PX), Image.Resampling.LANCZOS)
    return canvas


def extract_profile(
    side: Image.Image, top: Optional[Image.Image], length_cm: float, step_mm: float = 10.0
) -> list[dict[str, float]]:
    """Silhouette stations along the weapon in mm, using the same origin as grid.png."""

    def cut(image: Image.Image) -> np.ndarray:
        solid = np.asarray(image.convert("RGBA"))[:, :, 3] > 40
        ys, xs = np.where(solid)
        return solid[ys.min() : ys.max() + 1, xs.min() : xs.max() + 1]

    side_mask = cut(side)
    top_mask = cut(top) if top is not None else None
    length_mm = length_cm * 10.0
    mm = length_mm / side_mask.shape[1]
    origin_x, origin_y = 0.42 * side_mask.shape[1], 0.48 * side_mask.shape[0]
    rows = []
    for i in range(int(length_mm // step_mm) + 1):
        t = min(i * step_mm / length_mm, 1.0)
        column = min(int(t * side_mask.shape[1]), side_mask.shape[1] - 1)
        ys = np.where(side_mask[:, column])[0]
        if len(ys) == 0:
            continue
        row = {
            "z_mm": round((column - origin_x) * mm, 1),
            "y_top_mm": round((origin_y - ys.min()) * mm, 1),
            "y_bottom_mm": round((origin_y - ys.max() - 1) * mm, 1),
        }
        if top_mask is not None:
            tc = min(int(t * top_mask.shape[1]), top_mask.shape[1] - 1)
            xs = np.where(top_mask[:, tc])[0]
            row["width_mm"] = round((xs.max() - xs.min() + 1) * length_mm / top_mask.shape[1], 1) if len(xs) else 0.0
        rows.append(row)
    return rows


# --- Gemini ----------------------------------------------------------------------------------------


def encode_png(image: Image.Image) -> dict[str, str]:
    buffer = io.BytesIO()
    image.save(buffer, "PNG")
    return {"type": "image", "data": base64.b64encode(buffer.getvalue()).decode("ascii"), "mime_type": "image/png"}


class GeminiBackend:
    def __init__(self, image_model: str, judge_model: str, image_size: str) -> None:
        if not (os.environ.get("GEMINI_API_KEY") or os.environ.get("GOOGLE_API_KEY")):
            raise ReferenceError("Neither GEMINI_API_KEY nor GOOGLE_API_KEY is set in the environment.")
        try:
            from google import genai
        except ImportError as exc:
            raise ReferenceError("Install the SDK first: pip install -U 'google-genai>=3.5.0'") from exc
        # v1beta is required for transparent backgrounds; high thinking can take minutes.
        self.client = genai.Client(http_options={"api_version": "v1beta", "timeout": 400_000})
        self.image_model, self.judge_model, self.image_size = image_model, judge_model, image_size

    def generate(self, prompt: str, references: list[Image.Image], aspect: str) -> Image.Image:
        result = self.client.interactions.create(
            model=self.image_model,
            input=[{"type": "text", "text": prompt}, *(encode_png(r) for r in references)],
            response_format={
                "type": "image",
                "mime_type": "image/png",
                "aspect_ratio": aspect,
                "image_size": self.image_size,
                "background": "transparent",
            },
            generation_config={"thinking_level": "high"},
            store=False,
        )
        output = getattr(result, "output_image", None)
        if output is None or not output.data:
            detail = (getattr(result, "output_text", "") or "no explanation").strip()[:300]
            raise RuntimeError(f"no image returned ({detail})")
        return Image.open(io.BytesIO(base64.b64decode(output.data))).convert("RGBA")

    def judge(self, prompt: str, images: list[Image.Image]) -> str:
        flat = []
        for image in images:
            small = image.convert("RGBA")
            small.thumbnail((1400, 1400), Image.Resampling.LANCZOS)
            background = Image.new("RGBA", small.size, (205, 208, 212, 255))
            flat.append(Image.alpha_composite(background, small).convert("RGB"))
        result = self.client.interactions.create(
            model=self.judge_model,
            input=[{"type": "text", "text": prompt}, *(encode_png(i) for i in flat)],
            generation_config={"thinking_level": "low"},
            store=False,
        )
        return result.output_text or ""


# --- Pipeline --------------------------------------------------------------------------------------


def with_retry(call: Callable[[], Any], label: str, attempts: int = 3) -> Any:
    """Retry rate limits and server errors only; anything else is raised immediately."""
    for i in range(attempts):
        try:
            return call()
        except Exception as exc:  # noqa: BLE001 - SDK error types differ between versions
            code = getattr(exc, "status_code", None) or getattr(exc, "code", None)
            if code not in (429, 500, 502, 503, 504) or i == attempts - 1:
                raise
            print(f"    {label}: HTTP {code}, retrying ...")
            time.sleep(10 * (i + 1))


def generate_view(
    backend: Any,
    view: str,
    spec: dict[str, Any],
    raw_views: dict[str, Image.Image],
    known: dict[str, float],
    max_attempts: int,
    debug_dir: Path,
) -> tuple[Optional[Image.Image], dict[str, Any]]:
    """Generate one view until it passes. Returns the best raw image and its record."""
    best_image: Optional[Image.Image] = None
    best: dict[str, Any] = {"passed": False, "problems": ["No image was generated."]}
    feedback: list[str] = []
    attempts_used = 0
    for attempt in range(1, max_attempts + 1):
        attempts_used = attempt
        prompt = build_prompt(view, spec, feedback)
        print(f"  {view}: attempt {attempt}/{max_attempts} ...", flush=True)
        try:
            image = with_retry(
                lambda: backend.generate(prompt, list(raw_views.values()), ASPECT[view]), view
            )
        except RuntimeError as exc:  # answered without an image
            print(f"    rejected: {exc}")
            if best_image is None:
                best["problems"] = [str(exc)]
            continue
        image.save(debug_dir / f"{view}_{attempt}.png")
        cm, problems = check_measurements(view, measure_view(image), spec["dimensions_cm"], known)
        judge_images = [image] + ([raw_views["side"]] if "side" in raw_views else [])
        problems += parse_verdict(
            with_retry(lambda: backend.judge(build_judge_prompt(view, spec), judge_images), f"{view} check")
        )
        record = {"passed": not problems, "problems": problems, "measured_cm": cm, "prompt": prompt}
        if best_image is None or len(problems) < len(best["problems"]):
            best_image, best = image, record
        if not problems:
            print("    passed " + ", ".join(f"{k} {v:.1f} cm" for k, v in cm.items()))
            break
        for problem in problems:
            print(f"    - {problem}")
        feedback = problems
    best["attempts"] = attempts_used
    return best_image, best


def write_sheet(images: dict[str, Image.Image], path: Path) -> None:
    sheet = Image.new("RGB", (1800, 1100), (205, 208, 212))
    for i, view in enumerate(VIEWS):
        if view not in images:
            continue
        tile = images[view].copy()
        tile.thumbnail((860, 510), Image.Resampling.LANCZOS)
        x = (i % 2) * 900 + (900 - tile.width) // 2
        y = (i // 2) * 550 + (550 - tile.height) // 2
        sheet.paste(tile, (x, y), tile)
    sheet.save(path)


def load_passed_views(spec: dict[str, Any], out_dir: Path) -> dict[str, tuple[Image.Image, dict[str, Any]]]:
    """Views that already passed in an earlier, unfinished run with exactly the same specification."""
    try:
        data = json.loads((out_dir / "reference.json").read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError):
        return {}
    if any(data.get(key) != value for key, value in spec.items()):
        return {}
    passed = {}
    for view in VIEWS:
        record, path = data.get("views", {}).get(view, {}), out_dir / f"{view}.png"
        if not record.get("passed") or not path.exists():
            break  # later views depend on this one
        with Image.open(path) as image:
            passed[view] = (ImageOps.mirror(image.convert("RGBA")), {**record, "attempts": 0})
    return passed


def run(
    spec: dict[str, Any], backend: Any, out_dir: Path, max_attempts: int, debug_dir: Path, resume: bool = True
) -> bool:
    out_dir.mkdir(parents=True, exist_ok=True)
    debug_dir.mkdir(parents=True, exist_ok=True)
    raw: dict[str, Image.Image] = {}
    known: dict[str, float] = {}
    records: dict[str, Any] = {}
    reusable = load_passed_views(spec, out_dir) if resume else {}
    for view in VIEWS:
        if view in reusable:
            print(f"  {view}: reused from the previous run")
            image, record = reusable[view]
        else:
            image, record = generate_view(backend, view, spec, raw, known, max_attempts, debug_dir)
        record["file"] = f"{view}.png"
        records[view] = record
        if not record["passed"]:
            if image is not None:
                raw[view] = image
            break  # later views would be derived from a bad reference
        raw[view] = image
        for key, value in record["measured_cm"].items():
            known.setdefault(key, value)

    images = {view: prepare_image(image) for view, image in raw.items()}
    ok = all(records.get(v, {}).get("passed") for v in VIEWS)
    for name in [f"{v}.png" for v in VIEWS] + ["grid.png", "profile.csv"]:
        (out_dir / name).unlink(missing_ok=True)  # never mix files of two runs
    for view, image in images.items():
        image.save(out_dir / f"{view}.png", optimize=True)
    write_sheet(images, out_dir / "sheet.png")

    if ok:
        length = spec["dimensions_cm"]["length"]
        weapon_check.run_grid_template(
            argparse.Namespace(
                grid_template=str(out_dir / "side.png"),
                length_cm=length,
                ref_mirror=False,
                ref_threshold=0.0,
                output=str(out_dir / "grid.png"),
            )
        )
        rows = extract_profile(images["side"], images["top"], length)
        with open(out_dir / "profile.csv", "w", newline="", encoding="utf-8") as f:
            writer = csv.DictWriter(f, fieldnames=list(rows[0]))
            writer.writeheader()
            writer.writerows(rows)

    generated = sum(r["attempts"] for r in records.values())
    data = {
        "schema": 1,
        **spec,
        "status": "ok" if ok else "failed",
        "image_model": getattr(backend, "image_model", IMAGE_MODEL),
        "generated_at": datetime.now(timezone.utc).isoformat(timespec="seconds"),
        "image_attempts": generated,
        "views": records,
    }
    (out_dir / "reference.json").write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    price = IMAGE_PRICE_USD.get(getattr(backend, "image_size", ""), 0.0)
    print(f"{'PASS' if ok else 'FAIL'}: {out_dir}  ({generated} image attempts, about ${generated * price:.2f} plus tokens)")
    return ok


def main(argv: Optional[list[str]] = None) -> int:
    parser = argparse.ArgumentParser(description="Generate a self-checked weapon reference set with Nano Banana 3.")
    parser.add_argument("weapon_id", help="Weapon ID, e.g. kar98k")
    parser.add_argument("--name", required=True, help="Exact real model name and variant")
    parser.add_argument("--length-cm", type=float, required=True, help="Real overall length")
    parser.add_argument("--height-cm", type=float, help="Real overall height incl. sights and magazine")
    parser.add_argument("--width-cm", type=float, help="Real overall width")
    parser.add_argument("--source", required=True, help="Where the dimensions come from (URL or document)")
    parser.add_argument("--features", default="", help="Characteristic parts, materials and colors")
    parser.add_argument("--image-size", choices=sorted(IMAGE_PRICE_USD), default="2K")
    parser.add_argument("--max-attempts", type=int, default=4, help="Attempts per view (default: 4)")
    parser.add_argument("--judge-model", default=JUDGE_MODEL)
    parser.add_argument("--output", default="", help="Output directory (default: refs/weapons/<weapon_id>)")
    parser.add_argument("--force", action="store_true", help="Regenerate everything, including views that already passed")
    parser.add_argument("--dry-run", action="store_true", help="Print the prompts without calling the API")
    args = parser.parse_args(argv)

    if not re.fullmatch(r"[a-z0-9_]+", args.weapon_id):
        parser.error("weapon_id may only contain a-z, 0-9 and _")
    if any(v is not None and v <= 0 for v in (args.length_cm, args.height_cm, args.width_cm)) or args.max_attempts < 1:
        parser.error("dimensions and --max-attempts must be positive")

    spec = {
        "weapon_id": args.weapon_id,
        "name": args.name,
        "features": args.features,
        "dimensions_cm": {"length": args.length_cm, "height": args.height_cm, "width": args.width_cm},
        "dimension_source": args.source,
    }
    if args.dry_run:
        for view in VIEWS:
            print(f"--- {view} ({ASPECT[view]}) ---\n{build_prompt(view, spec, [])}\n")
        return 0

    out_dir = Path(args.output) if args.output else REFS_DIR / args.weapon_id
    existing = out_dir / "reference.json"
    if existing.exists() and not args.force:
        if json.loads(existing.read_text(encoding="utf-8")).get("status") == "ok":
            print(f"Reference set already passed: {out_dir} (use --force to replace it)")
            return 0
    try:
        backend = GeminiBackend(IMAGE_MODEL, args.judge_model, args.image_size)
        debug_dir = ROOT / "output" / "weapon_reference" / args.weapon_id
        return 0 if run(spec, backend, out_dir, args.max_attempts, debug_dir, resume=not args.force) else 2
    except Exception as exc:  # noqa: BLE001 - report API errors without a traceback
        print(f"ERROR: {type(exc).__name__}: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
