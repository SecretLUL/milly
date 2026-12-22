#!/usr/bin/env python3
"""Unit tests for the reference gate in tools/weapon_check.py (synthetic images only, no game launch)."""

from __future__ import annotations

import json
import os
from pathlib import Path
import sys
import tempfile
import unittest

import numpy as np
from PIL import Image

TOOLS_DIR = Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

import weapon_check as wc  # noqa: E402

PPC = 5  # pixels per cm in the synthetic studio views
CANVAS = (600, 300)  # (w, h)
# Synthetic weapon: W = 6 cm, H = 20 cm, L = 80 cm.
AABB_MIN = [-3.0, -12.0, -30.0]
AABB_MAX = [3.0, 8.0, 50.0]
SPEC = {"length": 80.0, "height": 20.0, "width": 6.0}
ORIGIN = (100, 100)  # top-left pixel of each view's silhouette


def shape_mask(view):
    """Silhouette of the synthetic weapon at PPC, placed at ORIGIN."""
    w_cm, h_cm = {"side": (80, 20), "top": (80, 6), "front": (6, 20)}[view]
    mask = np.zeros((CANVAS[1], CANVAS[0]), dtype=bool)
    x, y = ORIGIN
    w, h = w_cm * PPC, h_cm * PPC
    mask[y:y + h // 2, x:x + w] = True  # upper body over the full length
    mask[y + h // 2:y + h, x:x + w // 2] = True  # lower rear block
    return mask


def save_studio(mask, path):
    image = np.full(mask.shape + (3,), 40, dtype=np.uint8)
    image[mask] = 180
    Image.fromarray(image, "RGB").save(path)


def save_reference(mask, path):
    """RGBA cutout with a transparent margin."""
    ys, xs = np.where(mask)
    crop = mask[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
    alpha = np.pad(crop, 20).astype(np.uint8) * 255
    image = np.dstack([np.full(alpha.shape, 90, np.uint8)] * 3 + [alpha])
    Image.fromarray(image, "RGBA").save(path)


def make_meta(clean=True, size=(6.0, 20.0, 80.0)):
    return {
        "groesse_cm": list(size),
        "aabb_min_cm": AABB_MIN,
        "aabb_max_cm": AABB_MAX,
        "pixel_pro_cm": PPC,
        "teile_anzahl": 2,
        "geometrie_aktuell": {"sauber": clean},
        "geometrie_komplett": {"sauber": clean},
    }


class GateTestCase(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.out = os.path.join(self._tmp.name, "out")
        self.refs = os.path.join(self._tmp.name, "refs", "gun")
        os.makedirs(self.out)
        os.makedirs(self.refs)
        save_studio(np.zeros((CANVAS[1], CANVAS[0]), bool), os.path.join(self.out, "view_empty.png"))
        for view, name in wc.VIEW_FILES.items():
            save_studio(shape_mask(view), os.path.join(self.out, name))
            save_reference(shape_mask(view), os.path.join(self.refs, f"{view}.png"))
        self.write_json()

    def write_json(self, status="ok", dims=SPEC) -> None:
        data = {"schema": 1, "weapon_id": "gun", "status": status, "dimensions_cm": dims, "dimension_source": "test"}
        with open(os.path.join(self.refs, "reference.json"), "w", encoding="utf-8") as f:
            json.dump(data, f)

    def evaluate(self, meta=None, kind="set", path=None, **kwargs):
        return wc.evaluate_reference(
            kind, path or self.refs, self.out, "gun", meta or make_meta(), dict(wc.MIN_IOU), **kwargs
        )


class ReferenceSetTests(GateTestCase):
    def test_identical_shape_scores_one_and_passes(self) -> None:
        gate = self.evaluate()
        self.assertEqual(gate["failures"], [])
        for view in ("side", "front", "top"):
            self.assertAlmostEqual(gate["views"][view]["iou"], 1.0, places=3)
            self.assertEqual(gate["views"][view]["deviations"], [])
        for name in ("ref_overlay.png", "ref_diff.png", "ref_diff_front.png", "ref_diff_top.png"):
            self.assertTrue(os.path.isfile(os.path.join(self.out, name)), name)

    def test_wrong_model_length_is_detected(self) -> None:
        self.write_json(dims=dict(SPEC, length=100.0))
        gate = self.evaluate()
        self.assertTrue(any(f.startswith("length") for f in gate["failures"]))
        self.assertEqual(gate["dimensions"]["length"]["deviation_pct"], -20.0)
        self.assertFalse(gate["views"]["side"]["passed"])
        self.assertTrue(any(d["type"] == "missing" for d in gate["views"]["side"]["deviations"]))

    def test_null_spec_dimensions_are_skipped(self) -> None:
        report, failures = wc.check_dimensions([99.0, 99.0, 80.0], {"length": 80.0, "height": None, "width": None})
        self.assertEqual(failures, [])
        self.assertIsNone(report["height"]["deviation_pct"])

    def test_failed_reference_status(self) -> None:
        self.write_json(status="failed")
        gate = self.evaluate()
        self.assertIn("status is 'failed'", gate["failures"][0])
        self.assertEqual(gate["views"], {})
        self.assertEqual(wc.decide_exit_code(True, gate["failures"]), 2)

    def test_missing_view_file_fails(self) -> None:
        os.remove(os.path.join(self.refs, "top.png"))
        self.assertTrue(any("lacks the top view" in f for f in self.evaluate()["failures"]))

    def test_auto_detection(self) -> None:
        root = os.path.dirname(self.refs)
        self.assertEqual(wc.resolve_reference("", "gun", sets_root=root), ("set", self.refs))
        self.assertEqual(wc.resolve_reference("", "gun", True, sets_root=root), ("none", ""))
        self.assertEqual(wc.resolve_reference("", "other", sets_root=root), ("none", ""))


class DeviationTests(unittest.TestCase):
    def deviations(self, view, mask, ref):
        return wc.find_deviations(mask, ref, view, PPC, AABB_MIN, AABB_MAX)

    def test_missing_and_overhang_located_in_cm(self) -> None:
        mask = shape_mask("side")
        ref = mask.copy()
        x, y = ORIGIN
        # Missing: z = -30 + 60 .. +70 cm offset below the upper body, y = 8 - 12 .. 8 - 16.
        ref[y + 12 * PPC:y + 16 * PPC, x + 60 * PPC:x + 70 * PPC] = True
        # Overhang: model has material the reference lacks at z = -30..-25, y = 3..8.
        ref[y:y + 5 * PPC, x:x + 5 * PPC] = False
        found = {d["type"]: d for d in self.deviations("side", mask, ref)}
        self.assertEqual(found["missing"]["bbox_cm"], {"z": [30.0, 40.0], "y": [-8.0, -4.0]})
        self.assertEqual(found["missing"]["center_cm"], {"z": 35.0, "y": -6.0})
        self.assertEqual(found["missing"]["area_cm2"], 40.0)
        self.assertIn("lacks material at z=+30.0..+40.0, y=-8.0..-4.0 cm", found["missing"]["hint"])
        self.assertEqual(found["overhang"]["bbox_cm"], {"z": [-30.0, -25.0], "y": [3.0, 8.0]})

    def test_top_and_front_axis_signs(self) -> None:
        for view, axes in (("top", {"z": [-30.0, -28.0], "x": [1.0, 3.0]}), ("front", {"x": [-3.0, -1.0], "y": [6.0, 8.0]})):
            mask = shape_mask(view)
            ref = mask.copy()
            x, y = ORIGIN
            ref[y:y + 2 * PPC, x:x + 2 * PPC] = False  # top-left corner of the silhouette
            self.assertEqual(self.deviations(view, mask, ref)[0]["bbox_cm"], axes, view)

    def test_edge_slivers_are_ignored_and_count_is_capped(self) -> None:
        mask = shape_mask("side")
        self.assertEqual(self.deviations("side", mask, np.roll(mask, 2, axis=1)), [])
        ref = mask.copy()
        for i in range(12):
            ref[20:30, 20 + 20 * i:30 + 20 * i] = True
        self.assertEqual(len(self.deviations("side", mask, ref)), wc.MAX_DEVIATIONS)


class SingleImageTests(GateTestCase):
    def test_single_image_path_only_gates_side_iou(self) -> None:
        ref = os.path.join(self.refs, "side.png")
        gate = self.evaluate(meta=make_meta(size=(20.0, 40.0, 200.0)), kind="image", path=ref)
        self.assertEqual(gate["failures"], [])
        self.assertEqual(list(gate["views"]), ["side"])
        self.assertEqual(gate["dimensions"], {})
        self.assertGreater(gate["views"]["side"]["iou"], 0.97)

    def test_single_image_is_scaled_to_model_length_and_keeps_offset(self) -> None:
        mask = shape_mask("side")
        view = Image.open(os.path.join(self.out, "view_left.png")).convert("RGB")
        big = np.kron(mask, np.ones((2, 2), bool))
        path = os.path.join(self.refs, "big.png")
        save_reference(big, path)
        _, _, iou = wc.build_reference_comparison(view, mask, path, False, (0.0, 0.0), PPC)
        self.assertGreater(iou, 97.0)
        _, _, shifted = wc.build_reference_comparison(view, mask, path, False, (5.0, 0.0), PPC)
        self.assertLess(shifted, 92.0)


class VerdictTests(unittest.TestCase):
    def test_exit_codes(self) -> None:
        self.assertEqual(wc.decide_exit_code(True, []), 0)
        self.assertEqual(wc.decide_exit_code(True, ["x"]), 2)
        self.assertEqual(wc.decide_exit_code(True, ["x"], gate_enabled=False), 0)
        self.assertEqual(wc.decide_exit_code(False, ["x"]), 1)
        self.assertEqual(wc.decide_exit_code(False, [], gate_enabled=False), 1)

    def test_report_verdict(self) -> None:
        gate = {"failures": ["side IoU low"], "views": {}, "dimensions": {}, "info": {"kind": "image"}}
        self.assertFalse(wc.build_report("gun", "primary=gun", make_meta(), gate)["passed"])
        self.assertTrue(wc.build_report("gun", "primary=gun", make_meta(), gate, gate_enabled=False)["passed"])
        report = wc.build_report("gun", "primary=gun", make_meta(clean=False), gate, gate_enabled=False)
        self.assertFalse(report["passed"])
        self.assertEqual(len(report["failures"]), 2)


if __name__ == "__main__":
    unittest.main()
