#!/usr/bin/env python3
"""Register a new weapon everywhere, starting as a working copy of an existing one.

  python tools/weapon_new.py m249 --name "M249" --like mg4 --length-cm 103 --unlock-level 27 [--dry-run]

Writes the row in core/weapons.def, client/weapons/<id>.cpp and the sections in config/weapons.toml,
config/attachments.toml and config/progress.toml. The result builds and is playable right away; it borrows geometry,
tuning, reload motion and sounds from --like until they are replaced (docs/WEAPON_WORKFLOW.md).
Everything is computed and validated first: on an error, no file is changed. Exit code: 0 = done, 1 = error.
"""

from __future__ import annotations

import argparse
from pathlib import Path
import re
import sys
import tomllib

TOOLS_DIR = Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

from weapon_table import ROOT, TABLE, Weapon, expand_selectors, parse_table  # noqa: E402

WEAPONS_TOML = Path("config/weapons.toml")
ATTACHMENTS_TOML = Path("config/attachments.toml")
PROGRESS_TOML = Path("config/progress.toml")
MODEL_DIR = Path("client/weapons")


class NewWeaponError(Exception):
    pass


def read(root: Path, path: Path) -> str:
    return (root / path).read_bytes().decode("utf-8").replace("\r\n", "\n")


def write(root: Path, path: Path, text: str) -> None:
    target = root / path
    # New files follow the weapon table, so a checkout keeps one line-ending style.
    sample = target if target.exists() else root / TABLE
    if b"\r\n" in sample.read_bytes():
        text = text.replace("\n", "\r\n")
    target.write_bytes(text.encode("utf-8"))


def toml_string(value: str) -> str:
    return '"' + value.replace("\\", "\\\\").replace('"', '\\"') + '"'


def section_span(text: str, name: str) -> tuple[int, int]:
    """Start and end of [name] up to the next section header (comments directly above that header stay with it)."""
    m = re.search(rf"(?m)^\[{re.escape(name)}\][^\n]*\n", text)
    if not m:
        raise NewWeaponError(f"Section [{name}] not found")
    nxt = re.search(r"(?m)^(?:#[^\n]*\n)*\[+[A-Za-z_]", text[m.end():])
    return m.start(), m.end() + nxt.start() if nxt else len(text)


def names_for(weapon_id: str, values_header: str) -> tuple[str, str]:
    enum = "".join(p[:1].upper() + p[1:] for p in weapon_id.split("_"))
    member = enum[0].lower() + enum[1:]
    if re.search(rf"\b{member}\b", values_header):
        member += "Weapon"
    return enum, member


def model_source(source: str, like: Weapon, new: Weapon) -> str:
    # Everything with external linkage needs a new name, otherwise the linker sees duplicates.
    renames = {f"slotAnchor{like.enum}": f"slotAnchor{new.enum}", f"build{like.enum}": f"build{new.enum}"}
    for name in re.findall(r"(?m)^void (build\w+)\(", source):
        renames.setdefault(name, name + new.enum)
    for name in re.findall(r"(?m)^namespace (\w+) \{", source):
        if name != "milly":
            renames[name] = f"{new.id}_parts" if name.endswith("_parts") else f"{new.id}_{name}"
    for old, name in renames.items():
        source = re.sub(rf"\b{old}\b", name, source)
    for needed in (f"void build{new.enum}(", f"Vec3 slotAnchor{new.enum}("):
        if needed not in source:
            raise NewWeaponError(f"{like.id}.cpp has no function matching {needed}...)")
    return (f"// STARTING POINT: geometry copied from {like.id}.cpp by tools/weapon_new.py. Replace it with the real "
            f"{new.id} shape\n// (docs/WEAPON_WORKFLOW.md, step b), then delete this note.\n") + source


def add_attachments(text: str, weapons: list[Weapon], like: Weapon, new: Weapon) -> tuple[str, set[str]]:
    """Gives the new weapon the parts of `like`, except parts made for that one weapon. Returns text and its part ids."""
    fits: set[str] = set()
    before = [w for w in weapons if w.id != new.id]
    for part, table in tomllib.loads(text).items():
        entries = table["weapons"]
        wanted = like.id in expand_selectors(entries, before) and expand_selectors(entries, before) != [like.id]
        present = new.id in expand_selectors(entries, weapons)
        start, end = section_span(text, part)
        if wanted != present:
            entry = new.id if wanted else "!" + new.id
            head, count = re.subn(r"(?m)^(weapons\s*=\s*\[[^\]]*?),?(\s*\])", rf'\g<1>, "{entry}"\g<2>', text[start:end], count=1)
            if count != 1:
                raise NewWeaponError(f"[{part}]: cannot edit the weapons list")
            text = text[:start] + head + text[end:]
        if wanted:
            fits.add(part)
            if isinstance(table.get(like.id), dict):
                s, e = section_span(text, f"{part}.{like.id}")
                block = text[s:e].rstrip("\n").replace(f"[{part}.{like.id}]", f"[{part}.{new.id}]", 1)
                text = text[:e].rstrip("\n") + "\n\n" + block + "\n\n" + text[e:].lstrip("\n")
    return text, fits


def add_progress(text: str, like: Weapon, new: Weapon, fits: set[str]) -> str:
    unlocks = tomllib.loads(text)["unlocks"].get(like.id)
    if unlocks is None:
        raise NewWeaponError(f"config/progress.toml has no [unlocks.{like.id}]")
    levels = {int(level.removeprefix("level_")): [p for p in parts if p in fits] for level, parts in unlocks.items()}
    # Every level must grant something: fill gaps left by skipped parts from the nearest level that can spare one.
    for level, parts in levels.items():
        if not parts:
            donors = [n for n, p in levels.items() if len(p) > 1]
            if not donors:
                raise NewWeaponError(f"{like.id} has too few shared parts to fill {len(levels)} weapon levels")
            parts.append(levels[min(donors, key=lambda n: abs(n - level))].pop())
    lines = [f"[unlocks.{new.id}]"]
    for level, parts in levels.items():
        key = f"level_{level}"
        lines.append(f"{key:<8} = [{', '.join(toml_string(p) for p in parts)}]")
    _, end = section_span(text, f"unlocks.{like.id}")
    text = text[:end].rstrip("\n") + "\n\n" + "\n".join(lines) + "\n\n" + text[end:].lstrip("\n")
    start, end = section_span(text, "player_level")
    return text[:end].rstrip("\n") + f"\n{new.id} = {new.unlock_level}\n\n" + text[end:].lstrip("\n")


def plan(root: Path, weapon_id: str, name: str, like_id: str, length_cm: float, unlock_level: int) -> dict[Path, str]:
    """All file contents after registration. Raises NewWeaponError; writes nothing."""
    if not re.fullmatch(r"[a-z][a-z0-9]*(_[a-z0-9]+)*", weapon_id):
        raise NewWeaponError(f'"{weapon_id}" is not a valid id (lowercase letters, digits, single underscores)')
    if not name.strip() or not 5 <= length_cm <= 300 or not 1 <= unlock_level <= 1000:
        raise NewWeaponError("Need a name, a length of 5-300 cm and an unlock level of 1-1000")
    table_text = read(root, TABLE)
    weapons = parse_table(table_text)
    like = next((w for w in weapons if w.id == like_id), None)
    if like is None:
        raise NewWeaponError(f'Unknown weapon "{like_id}"; choose one of: {", ".join(w.id for w in weapons)}')
    enum, member = names_for(weapon_id, read(root, Path("core/values.h")))
    model = MODEL_DIR / f"{weapon_id}.cpp"
    tuning = read(root, WEAPONS_TOML)
    taken = {w.id for w in weapons} | {w.enum.lower() for w in weapons}
    if weapon_id in taken or enum.lower() in taken or weapon_id in tomllib.loads(tuning) or (root / model).exists():
        raise NewWeaponError(f'"{weapon_id}" already exists')


    new = Weapon(enum, weapon_id, like.category, member, unlock_level, like.acts_like, length_cm / 100, like.loot, like.mirror)
    all_weapons = weapons + [new]

    start, end = section_span(tuning, like.id)
    block = tuning[start:end].rstrip("\n").replace(f"[{like.id}]", f"[{new.id}]", 1)
    block, count = re.subn(r"(?m)^(name\s*=\s*).*$", lambda m: m[1] + toml_string(name), block, count=1)
    if count != 1:
        raise NewWeaponError(f"[{like.id}] in config/weapons.toml has no name")
    tuning = tuning[:end].rstrip("\n") + "\n\n" + block + "\n\n" + tuning[end:].lstrip("\n")

    attachments, fits = add_attachments(read(root, ATTACHMENTS_TOML), all_weapons, like, new)
    files = {
        TABLE: table_text.rstrip("\n") + "\n" + new.row() + "\n",
        model: model_source(read(root, MODEL_DIR / f"{like.id}.cpp"), like, new),
        WEAPONS_TOML: tuning,
        ATTACHMENTS_TOML: attachments,
        PROGRESS_TOML: add_progress(read(root, PROGRESS_TOML), like, new, fits),
    }
    parse_table(files[TABLE])
    for path in (WEAPONS_TOML, ATTACHMENTS_TOML, PROGRESS_TOML):
        tomllib.loads(files[path])
    return files


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Register a new weapon as a working copy of an existing one.")
    ap.add_argument("weapon_id", help="config id, e.g. m249")
    ap.add_argument("--name", required=True, help="display name")
    ap.add_argument("--like", required=True, help="existing weapon id with the closest mechanics (also sets the category)")
    ap.add_argument("--length-cm", type=float, required=True, help="real overall length")
    ap.add_argument("--unlock-level", type=int, required=True, help="player level that unlocks it")
    ap.add_argument("--dry-run", action="store_true", help="validate and list the files only")
    args = ap.parse_args(argv)
    try:
        files = plan(ROOT, args.weapon_id, args.name, args.like, args.length_cm, args.unlock_level)
    except (NewWeaponError, ValueError, OSError) as e:
        print(f"ERROR: {e}", file=sys.stderr)
        return 1
    for path, text in files.items():
        if not args.dry_run:
            write(ROOT, path, text)
        print(("would write " if args.dry_run else "wrote ") + path.as_posix())
    print(f"""
Next steps:
  1. Tune [{args.weapon_id}] in config/weapons.toml and the [<part>.{args.weapon_id}] overrides in config/attachments.toml.
  2. Follow docs/WEAPON_WORKFLOW.md to replace the copied geometry in client/weapons/{args.weapon_id}.cpp.
  3. Create the icon: python tools/icons_from_model.py {args.weapon_id}   (tests fail until it exists)
  4. A new weapon changes the network format: coordinate the NET_PROTOCOL_VERSION bump in core/net.h with Ammar.
  5. For its own reload motion, sounds or framing, set "acts like" in core/weapons.def to {names_for(args.weapon_id, "")[0]}
     and add its cases; docs/WEAPON_WORKFLOW.md lists the places.""")
    return 0


if __name__ == "__main__":
    sys.exit(main())
