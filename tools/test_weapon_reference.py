#!/usr/bin/env python3
"""Unit tests for tools/weapon_reference.py (no network or API key required)."""

from __future__ import annotations

import json
from pathlib import Path
import sys
import tempfile
import unittest

from PIL import Image, ImageDraw

TOOLS_DIR = Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

import weapon_reference as wr  # noqa: E402

GOOD = json.dumps(
    {
        "correct_view": True,
        "muzzle_direction_ok": True,
        "recognizable_weapon": True,
        "complete_object": True,
        "no_extras": True,
        "consistent_with_side_view": True,
        "problems": [],
    }
)
BAD = GOOD.replace('"correct_view": true', '"correct_view": false')
SPEC = {
    "weapon_id": "test_gun",
    "name": "Test Gun",
    "features": "",
    "dimensions_cm": {"length": 100.0, "height": 20.0, "width": 5.0},
    "dimension_source": "unit test",
}


def box(w: int, h: int) -> Image.Image:
    image = Image.new("RGBA", (1200, 700), (0, 0, 0, 0))
    ImageDraw.Draw(image).rectangle([100, 100, 100 + w - 1, 100 + h - 1], fill=(40, 40, 40, 255))
    return image


class FakeBackend:
    image_model = "fake"
    image_size = "2K"

    def __init__(self, images: list, verdicts: list[str]) -> None:
        self.images, self.verdicts = list(images), list(verdicts)
        self.prompts: list[str] = []
        self.reference_counts: list[int] = []

    def generate(self, prompt, references, aspect):
        self.prompts.append(prompt)
        self.reference_counts.append(len(references))
        item = self.images.pop(0)
        if isinstance(item, Exception):
            raise item
        return item

    def judge(self, prompt, images):
        return self.verdicts.pop(0)


class WeaponReferenceTests(unittest.TestCase):
    def execute(self, backend: FakeBackend, attempts: int = 2):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        out = Path(tmp.name) / "set"
        ok = wr.run(SPEC, backend, out, attempts, Path(tmp.name) / "debug")
        return ok, out, json.loads((out / "reference.json").read_text(encoding="utf-8"))

    def test_complete_set_passes_and_later_views_get_references(self) -> None:
        backend = FakeBackend([box(1000, 200), box(1000, 50), box(100, 400), box(900, 300)], [GOOD] * 4)
        ok, out, data = self.execute(backend)
        self.assertTrue(ok)
        self.assertEqual(data["status"], "ok")
        self.assertEqual(backend.reference_counts, [0, 1, 2, 3])
        for name in ("side.png", "top.png", "front.png", "angle.png", "grid.png", "profile.csv", "sheet.png"):
            self.assertTrue((out / name).exists(), name)

    def test_wrong_proportions_are_retried_with_feedback(self) -> None:
        backend = FakeBackend(
            [box(1000, 300), box(1000, 200), box(1000, 50), box(100, 400), box(900, 300)], [GOOD] * 5
        )
        ok, _, data = self.execute(backend)
        self.assertTrue(ok)
        self.assertEqual(data["views"]["side"]["attempts"], 2)
        self.assertIn("30.0 cm but must be 20.0 cm", backend.prompts[1])

    def test_failed_view_stops_the_run(self) -> None:
        backend = FakeBackend([box(1000, 200)] * 2, [BAD] * 2)
        ok, out, data = self.execute(backend)
        self.assertFalse(ok)
        self.assertEqual(data["status"], "failed")
        self.assertEqual(list(data["views"]), ["side"])
        self.assertFalse((out / "profile.csv").exists())

    def test_rerun_reuses_passed_views_only_for_the_same_spec(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            out, debug = Path(tmp) / "set", Path(tmp) / "debug"
            self.assertFalse(wr.run(SPEC, FakeBackend([box(1000, 200), box(1000, 50)], [GOOD, BAD]), out, 1, debug))
            self.assertEqual(wr.load_passed_views({**SPEC, "name": "Other"}, out), {})
            backend = FakeBackend([box(1000, 50), box(100, 400), box(900, 300)], [GOOD] * 3)
            self.assertTrue(wr.run(SPEC, backend, out, 1, debug))
            self.assertEqual(backend.reference_counts, [1, 2, 3])

    def test_derived_width_is_less_strict_than_a_real_one(self) -> None:
        m = wr.measure_view(box(150, 400))  # 7.5 cm wide at 20 cm height
        real = {"length": 100.0, "height": 20.0, "width": 10.4}
        self.assertTrue(wr.check_measurements("front", m, real, {})[1])
        self.assertFalse(wr.check_measurements("front", m, {**real, "width": None}, {"width": 10.4})[1])
        self.assertTrue(wr.check_measurements("front", m, {**real, "width": None}, {"width": 15.0})[1])

    def test_answer_without_image_uses_an_attempt(self) -> None:
        backend = FakeBackend(
            [RuntimeError("no image"), box(1000, 200), box(1000, 50), box(100, 400), box(900, 300)], [GOOD] * 4
        )
        self.assertTrue(self.execute(backend)[0])

    def test_unreadable_verdict_never_passes(self) -> None:
        self.assertTrue(wr.parse_verdict("looks good"))
        self.assertTrue(wr.parse_verdict("{}"))
        self.assertEqual(wr.parse_verdict(f"```json\n{GOOD}\n```"), [])

    def test_cut_off_and_opaque_images_are_rejected(self) -> None:
        opaque = Image.new("RGBA", (300, 100), (200, 200, 200, 255))
        _, problems = wr.check_measurements("side", wr.measure_view(opaque), SPEC["dimensions_cm"], {})
        self.assertTrue(any("transparent" in p for p in problems))
        self.assertTrue(any("cut off" in p for p in problems))

    def test_images_are_mirrored_into_studio_orientation(self) -> None:
        image = box(1000, 200)
        ImageDraw.Draw(image).rectangle([100, 100, 150, 299], fill=(255, 0, 0, 255))  # muzzle on the left
        result = wr.prepare_image(image)
        right = result.getpixel((int(result.width * 0.94), result.height // 2))
        self.assertGreater(right[0], 200)

    def test_profile_in_millimeters(self) -> None:
        rows = wr.extract_profile(box(1000, 200), box(1000, 50), 100.0)
        self.assertEqual(len(rows), 101)
        self.assertAlmostEqual(rows[50]["y_top_mm"] - rows[50]["y_bottom_mm"], 200.0, delta=1.5)
        self.assertAlmostEqual(rows[50]["width_mm"], 50.0, delta=1.5)
        self.assertAlmostEqual(rows[0]["z_mm"], -420.0, delta=1.5)


if __name__ == "__main__":
    unittest.main()
