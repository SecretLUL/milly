#!/usr/bin/env python3
"""Read access to the central weapon table (core/weapons.def) for all Python tools."""

from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parent.parent
TABLE = Path("core/weapons.def")
# WeaponCategory enum name -> group id, same as categoryId() in core/values_catalog.cpp
CATEGORY_IDS = {
    "AssaultRifles": "assault_rifles",
    "Smgs": "smgs",
    "Shotguns": "shotguns",
    "Dmr": "dmrs",
    "SniperRifles": "sniper_rifles",
    "Lmgs": "lmgs",
    "Pistols": "pistols",
    "SpecialWeapons": "special_weapons",
}
ROW = re.compile(r'^MILLY_WEAPON\((\w+), "(\w+)", (\w+), (\w+), (-?\d+), (\w+), ([\d.]+)f, (true|false), (true|false)\)$')


@dataclass(frozen=True)
class Weapon:
    enum: str
    id: str
    category: str  # enum name, e.g. "Lmgs"
    member: str
    unlock_level: int
    acts_like: str  # enum name
    figure_length: float
    loot: bool
    mirror: bool

    @property
    def group(self) -> str:
        return CATEGORY_IDS[self.category]

    def row(self) -> str:
        flags = ", ".join("true" if f else "false" for f in (self.loot, self.mirror))
        return (f'MILLY_WEAPON({self.enum}, "{self.id}", {self.category}, {self.member}, {self.unlock_level}, '
                f"{self.acts_like}, {self.figure_length:.2f}f, {flags})")


def parse_table(text: str) -> list[Weapon]:
    weapons = []
    for line in text.splitlines():
        if not line.startswith("MILLY_WEAPON("):
            continue
        m = ROW.match(line.rstrip())
        if not m or m[3] not in CATEGORY_IDS:
            raise ValueError(f"{TABLE}: cannot read row: {line}")
        weapons.append(Weapon(m[1], m[2], m[3], m[4], int(m[5]), m[6], float(m[7]), m[8] == "true", m[9] == "true"))
    if not weapons:
        raise ValueError(f"{TABLE}: no weapons found")
    return weapons


def load_table(root: Path = ROOT) -> list[Weapon]:
    return parse_table((root / TABLE).read_text(encoding="utf-8"))


def expand_selectors(entries: list[str], weapons: list[Weapon]) -> list[str]:
    """Same rules as applyWeaponSelector() in core/values.cpp; returns weapon ids in table order."""
    chosen: set[str] = set()
    for entry in entries:
        remove = entry.startswith("!")
        token = entry[1:] if remove else entry
        if token.startswith("@"):
            match = {w.id for w in weapons if token in ("@all", "@" + w.group)}
        else:
            match = {w.id for w in weapons if w.id == token}
        if not match:
            raise ValueError(f'Unknown entry "{entry}" in a "weapons" list')
        chosen = chosen - match if remove else chosen | match
    return [w.id for w in weapons if w.id in chosen]
