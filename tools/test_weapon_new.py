#!/usr/bin/env python3
"""Unit tests for tools/weapon_table.py and tools/weapon_new.py (work on the real repo files, write only to a temp copy)."""

from __future__ import annotations

from pathlib import Path
import shutil
import sys
import tempfile
import tomllib
import unittest

TOOLS_DIR = Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

import weapon_new as wn  # noqa: E402
import weapon_table as wt  # noqa: E402


class WeaponTableTest(unittest.TestCase):
    def test_rows_round_trip_and_are_unique(self):
        weapons = wt.load_table()
        self.assertEqual(wt.parse_table("\n".join(w.row() for w in weapons)), weapons)
        self.assertEqual(len({w.id for w in weapons}), len(weapons))
        self.assertTrue({w.acts_like for w in weapons} <= {w.enum for w in weapons})

    def test_every_weapon_has_its_model_file(self):
        for w in wt.load_table():
            self.assertTrue((wt.ROOT / wn.MODEL_DIR / f"{w.id}.cpp").exists(), w.id)

    def test_selectors(self):
        weapons = wt.load_table()
        everything = [w.id for w in weapons]
        self.assertEqual(wt.expand_selectors(["@all"], weapons), everything)
        lmgs = [w.id for w in weapons if w.group == "lmgs" and w.id != "lmg"]
        self.assertEqual(wt.expand_selectors(["mg4", "@lmgs", "!lmg"], weapons), lmgs)
        self.assertEqual(wt.expand_selectors(["@all", "!@all", "rpg"], weapons), ["rpg"])
        for bad in ("@nothing", "nothing", "!nothing", ""):
            with self.assertRaises(ValueError):
                wt.expand_selectors([bad], weapons)

    def test_broken_row_is_an_error(self):
        with self.assertRaises(ValueError):
            wt.parse_table('MILLY_WEAPON(Foo, "foo")')


class NewWeaponTest(unittest.TestCase):
    def plan(self, like, root=wt.ROOT, weapon_id="test_gun"):
        return wn.plan(root, weapon_id, 'Test "Gun"', like, 91.0, 27)

    def test_every_weapon_can_be_the_starting_point(self):
        before = wt.load_table()
        old_parts = tomllib.loads(wn.read(wt.ROOT, wn.ATTACHMENTS_TOML))
        for like in before:
            with self.subTest(like=like.id):
                files = self.plan(like.id)
                after = wt.parse_table(files[wn.TABLE])
                self.assertEqual(after[:-1], before)
                self.assertEqual((after[-1].category, after[-1].acts_like), (like.category, like.acts_like))

                tuning = tomllib.loads(files[wn.WEAPONS_TOML])
                self.assertEqual(tuning["test_gun"], {**tuning[like.id], "name": 'Test "Gun"'})

                parts = tomllib.loads(files[wn.ATTACHMENTS_TOML])
                fits = set()
                for part, old in old_parts.items():
                    was = wt.expand_selectors(old["weapons"], before)
                    now = wt.expand_selectors(parts[part]["weapons"], after)
                    self.assertEqual([w for w in now if w != "test_gun"], was, part)  # nobody else changes
                    self.assertEqual("test_gun" in now, like.id in was and was != [like.id], part)
                    if "test_gun" in now:
                        fits.add(part)
                        self.assertEqual(parts[part].get("test_gun"), old.get(like.id), part)

                progress = tomllib.loads(files[wn.PROGRESS_TOML])
                self.assertEqual(progress["player_level"]["test_gun"], 27)
                unlocked = [p for level in progress["unlocks"]["test_gun"].values() for p in level]
                self.assertTrue(set(unlocked) <= fits)
                self.assertEqual(len(unlocked), len(set(unlocked)))
                self.assertEqual(list(progress["unlocks"]["test_gun"]), list(progress["unlocks"][like.id]))
                self.assertTrue(all(1 <= len(p) <= 3 for p in progress["unlocks"]["test_gun"].values()))

    def test_rejects_bad_input(self):
        for weapon_id in ("Mg5", "5mg", "a-b", "mg4", "scarh", "emp_grenade", "common", "../x"):
            with self.subTest(weapon_id=weapon_id), self.assertRaises(wn.NewWeaponError):
                self.plan("mg4", weapon_id=weapon_id)
        with self.assertRaises(wn.NewWeaponError):
            self.plan("no_such_weapon")

    def test_writing_twice_adds_two_weapons_and_keeps_line_endings(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for path in ("core/values.h", "client/weapons/mg4.cpp", wn.TABLE, wn.WEAPONS_TOML, wn.ATTACHMENTS_TOML, wn.PROGRESS_TOML):
                (root / path).parent.mkdir(parents=True, exist_ok=True)
                shutil.copy(wt.ROOT / path, root / path)
            table = root / wn.TABLE
            table.write_bytes(table.read_bytes().replace(b"\r\n", b"\n").replace(b"\n", b"\r\n"))
            for weapon_id, like in (("gun_a", "mg4"), ("gun_b", "gun_a")):
                for path, text in self.plan(like, root, weapon_id).items():
                    wn.write(root, path, text)
            self.assertEqual([w.id for w in wt.load_table(root)][-2:], ["gun_a", "gun_b"])
            self.assertEqual(wt.load_table(root)[-1].acts_like, "Mg4")
            for path in (table, root / "client/weapons/gun_b.cpp"):
                self.assertNotIn(b"\n", path.read_bytes().replace(b"\r\n", b""))
            with self.assertRaises(wn.NewWeaponError):
                self.plan("mg4", root, "gun_a")


if __name__ == "__main__":
    unittest.main()
