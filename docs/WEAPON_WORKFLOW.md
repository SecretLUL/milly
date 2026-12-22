# Mandatory 4-Step Weapon Workflow (Milly)

This guide is mandatory for **all contributors and AI agents** creating a new 3D weapon or visually reworking an existing weapon.
It builds directly on the **weapon build pipeline** (`client/weapons/`, `client/weapons_checker.*`, `tools/weapon_check.py`, `tools/icons_from_model.py`).

> **Core rules:**
> - **References come strictly from Google Nano Banana 3** (`gemini-nano-banana-3`) via `tools/weapon_reference.py`. Do not ask the developer for images, and do not use other image models or web photos as references.
> - **No approval stops:** The whole workflow runs autonomously. The tools' exit codes replace manual sign-off; on a failure, fix the reported deviations and run again.
> - **No external 3D file formats / no TOML live-reload for geometry:** Weapons remain compact, deterministic C++20 under `client/weapons/<name>.cpp` (one file per weapon).
> - **All automated launches must be silent & sandboxed:** Always pass `--hidden --mute --sandbox`; never modify real player data files (`save.toml`, `builds.toml`, `settings.toml`).

---

## Before Step (a): Register a New Weapon

Skip this for a visual rework. For a new weapon, let the generator do the registration:

```bash
python tools/weapon_new.py <weapon_id> --name "<display name>" --like <closest existing weapon> --length-cm 103 --unlock-level 27
```

It adds the row in `core/weapons.def` and the sections in `config/weapons.toml`, `config/attachments.toml` and `config/progress.toml`, and copies the model of `--like` as a starting point. The weapon builds and is playable immediately. Parts made only for the copied weapon (e.g. its conversion kits) are left out.

- **`core/weapons.def` is the only list of weapons.** Enum, ids, categories, unlock defaults, loot and PvP pools, model dispatch, CMake sources and the Python tools all derive from it. Only append rows, never reorder them.
- **`acts like` column:** a new weapon borrows reload motion, sounds, casings, poses and workbench framing from this weapon. To give it its own, set the column to its own enum name and add its cases next to those of the old one (search for `WeaponClass::<OldName>` in `client/` and `core/`). Without own cases it falls back to generic defaults.
- **Code rule:** compare with `actsLike(weaponClass, WeaponClass::X)` or `weaponCategory(...)` for behavior and presentation. Use `== WeaponClass::X` only when exactly that weapon is meant (saved loadouts, loaned weapons).
- **`weapons` lists in `config/attachments.toml`** accept ids, `"@all"`, categories such as `"@lmgs"`, and removals such as `"!rpg"`, applied from left to right.
- **Network format:** a new weapon needs a `NET_PROTOCOL_VERSION` bump in `core/net.h`; coordinate it with Ammar.

---

## The 4 Mandatory Steps

### Step (a): Generate References & Record 3D Orientation Table
Before writing the first line of C++:

1. **Look up the real overall length** (plus height and width if a reliable source lists them) and note the source. A generated image has no reliable scale, so the real dimensions are the only source of truth for size. Never invent a dimension; leave out unknown optional ones.

2. **Generate the reference set** (needs `GEMINI_API_KEY`; paid, about $0.05 per 2K image plus tokens, 4 to 16 images):
   ```bash
   python tools/weapon_reference.py <weapon_id> --name "<exact model and variant>" --length-cm 111 \
     [--height-cm 20] [--width-cm 6] --source "<URL>" --features "<characteristic parts, materials, colors>"
   ```
   The tool generates side, top, front and 3/4 views, each based on the earlier ones. It measures every image, lets a vision model check it, and regenerates with concrete feedback. Exit code `0` = passed, `2` = failed after all attempts (refine `--name`/`--features` and rerun), `1` = setup or API error.

3. **Use the results in `refs/weapons/<weapon_id>/`:**
   - `profile.csv`: top edge, bottom edge and width every 10 mm. The width comes from the top view and includes protruding parts such as bolt handles. Use it for blockout coordinates and `loft.h` ring tables.
   - `grid.png`: side profile on the 1 cm grid, same origin as `profile.csv`
   - `side.png`, `top.png`, `front.png`: compared automatically by `weapon_check.py`
   - `angle.png`: visual reference for depth and handle planes. **Never project an opening, loop or handle seen only here into the `Y-Z` side contour** (see commit `0bd95b9`).

   All images are already flipped into studio orientation (muzzle right), so `--ref-mirror` is not needed. Milly weapon coordinates: **`+Z`** forward to the muzzle, **`+Y`** up, **`+X`** weapon right side (centerline `x = 0`).

4. **Mandatory "3D Orientation & Ergonomics" table** (fill out before writing C++ for every relevant assembly: grips, carry handles, magazines, sights, bipods, folding stocks):

   | Assembly | Plane / Primary Axis | Grip Axis & Hand Grasp | Orthogonal Visibility Check (Side / Front / Top) |
   | :--- | :--- | :--- | :--- |
   | **Example: Minigun front carry handle** | `X-Y` transverse inverted-U at fixed `z` (top bar along `X`) | Left hand grasps horizontally along `X` overhand, fingers curled toward `+Z` | **Side (`view_left`):** thin vertical edge, *no* loop hole; **Front (`view_front`):** open inverted-U arch; **Top (`view_top`):** transverse bar spanning `-X..+X` |
   | **Example: Rear pistol grip** | `Y-Z` longitudinal, tilted forward around `X` | Right hand wraps around vertical/tilted post, thumb on `+Y`/`-X` side | **Side:** full tilted profile; **Front:** narrow width along `X`; **Top:** centered at `x = 0` |
   | **Example: Curved box magazine** | `Y-Z` longitudinal curve (or `X-Z` side-mounted if applicable) | Left hand grasps during reload (`magDrop` / `magRemoved`) | **Side:** full curve & length; **Front:** slim rectangular cross-section; **Top:** centered or clearly offset on side |
   | **Example: Bipod / folding stock / sights** | State stowed & deployed axes (`X-Y` splayed legs, `X-Z` side-fold, etc.) | No clipping with hands or receiver in stowed or deployed pose | **Side / Front / Top:** verify clearance, leg splay in `view_front`, hinge offset in `view_top` |

---

### Step (b): Build Blockout & Pass the 3-Axis Blockout Gate
1. Open `client/weapons/<weapon_id>.cpp`, remove the copied geometry of a newly generated weapon, and build **only the main assemblies** first (receiver, stock, barrel, handguard, grips, carry handles, magazine) using clean primitives.
2. **Use LEGO docking instead of blind coordinates** (see `client/weapons/builder.h`):
   - Every `WeaponBuilder` method returns a `PartBox` (`min`/`max`, `left()`, `right()`, `bottom()`, `top()`, `back()`, `front()`, `width()`, `height()`, `length()`, `center()`, `size()`).
   - Dock subsequent parts directly relative to prior parts (`DOCK_OVERLAP = 1 mm` prevents unintended air gaps):
     - `b.above(base, ...)` / `b.onTop(base, ...)`
     - `b.below(base, ...)` / `b.onBottom(base, ...)`
     - `b.inFrontOf(base, ...)` / `b.behind(base, ...)`
     - `b.leftOf(base, ...)` / `b.rightOf(base, ...)`
     - `b.tubeInFrontOf(base, ...)`
3. Build (`tools\build.bat release --no-linux --no-nas` on Windows or `./tools/build_linux.sh release` on Linux) and run the inspection bench:
   ```bash
   python tools/weapon_check.py <weapon_id> --skip-ingame --output output/blockout_<weapon_id>
   # Finds refs/weapons/<weapon_id>/ automatically. Exit code: 0 = passed, 1 = geometry error, 2 = reference gate failed.
   ```
4. **Mandatory 3-Axis Blockout Gate (must pass before Step (c)):**
   The gate checks overall dimensions and the side, front and top IoU. On exit code `2`, read `report.json`: `failures` names the failed criteria and `deviations` lists the largest mismatches with their position in cm. Fix those and rerun until it passes. Never lower a threshold or pass `--no-gate` to get through.
   A passing IoU does not prove correct details, so also inspect `pruefblatt_<weapon_id>.png`, `ref_overlay.png`, and `ref_diff.png` (**Green** = match, **Red** = 3D overhang, **Blue** = missing reference). Do **not** start Step (c) details until **all four** views agree with the reference set and Step (a) orientation table:
   - **`view_left.png`** — side silhouette, overall length/height on the 1 cm grid, high IoU overlap, and *no* fake holes from 3/4 projection.
   - **`view_front.png`** — cross-section, receiver/barrel widths, and transverse arches/handles/bipods (`X-Y` plane).
   - **`view_top.png`** — top-down silhouette, rail/carry-handle/magazine widths, and symmetry (`X-Z` plane).
   - **`view_angle.png`** — 3/4 perspective compared directly against `angle.png`.

---

### Step (c): Dock Details, Primitives, Moving Parts, Attachments & Skins
Once the 3-axis blockout gate passes, add details cleanly:

1. **Available primitives & helpers in `client/weapons/builder.h`:**
   - `part` / `steel` / `polymer` / `bare` (`Shape::Box`, `Shape::Bevel`)
   - `cylinderZ` / `cylinderY` / `cylinderX` (`Shape::Cylinder`)
   - `wedge` (`Shape::Wedge`)
   - `loft` in `client/weapons/loft.h` – rounded stocks, grips and frames from ring tables in mm (see `pistol.cpp`); prefer it over stacked boxes for curved bodies. Keep width and rounding nearly constant between neighboring rings where the player looks at them; jumps pass all automatic checks but show up as rings in first person
   - `coneZ` / `coneY` / `coneX` (`Shape::Cone`) – e.g. warhead tips, cones, front sight posts
   - `frustumZ` / `frustumY` / `frustumX` (`Shape::Frustum`) – e.g. venturi nozzles, muzzle tapers, optic bells, gas blocks
   - `arc(start, control, end, width, thickness, segments, ...)` – quadratic Bézier curve with unified plane, automatic joint overlap, and anti-Z-fighting width offset for trigger guards, curved magazines, carry handles, and crossbow limbs
2. **Avoid Z-fighting:**
   - Two parts with **different colors or material types** must never have overlapping coplanar exterior faces (`< 0.12 mm`).
   - Surface details (engravings, plates, rails, badges, glowing dots) must always sit at least **0.3–1.0 mm** proud of the backing surface or cleanly recessed.
3. **Explicitly mark intentionally floating exceptions:**
   - Only genuine exceptions (such as a floating holographic reticle) belong in a `{ auto s = b.floating(); ... }` scope. Everything else must be physically connected.
4. **Support all 41 skins cleanly:**
   - For camouflaged base surfaces, always call `b.applyCamo(light, dark, p.pattern())`, and for darker/lighter skin accents always use `b.tone(color, factor)` (instead of raw `darken(...)`) so animated/patterned skins (`Streak Energy`, `Dark Matter`, `Leopard`, etc.) have no untextured flat accent blocks.
5. **Wire up moving parts & attachments:**
   - Verify that bolt (`bolt`), charging handle (`chargingHandle`), pump forend (`pumpRatio`), folding stock (`stockVisible`), bipod (`bipodRatio`), and detached magazine (`magRemoved`) do not detach or leave floating pieces even at their extreme positions.
   - Dock all compatible attachments from `config/attachments.toml` cleanly via `slotAnchor(...)`.

---

### Step (d): Mandatory Sign-Off (All 4 Checks)
A new or reworked weapon is only complete when **all four** checks pass and have been visually verified:

1. **Automated 3D geometry & skin checker (0 errors):**
   ```bash
   # Windows: .\build\release\bin\milly.exe ...  |  Linux: ./Milly ...
   ./Milly --check-weapons <weapon_id>
   ./build/linux-release/bin/milly_tests -sf="*test_weapons_geometry*"
   ```
   Required result: **0 floating islands**, **0 critical Z-fights**, **0 attachment errors**, **0 pose errors**, **0 missed skin accent parts**.

2. **7-view studio sheet (incl. Studio Hands) + in-game hand pose & ADS sight picture:**
   ```bash
   python tools/weapon_check.py <weapon_id>
   # Plus at least one skin/attachment check for regular weapons (e.g. Streak Energy + optic):
   python tools/weapon_check.py <weapon_id> --no-reference --build "optic=holo,cosmetic=camo_streak_energy" --output output/weapon_check/<weapon_id>_skin
   ```
   Inspect `pruefblatt_<weapon_id>.png` (all 6 studio views, 1 cm grid, **7. Studio Hands (3/4)**, in-game hand pose, ADS view, and reference diff) yourself and verify:
   - No floating parts, air gaps, clipped edges, or wrong-plane assemblies
   - Iron sights cleanly aligned in ADS (unobstructed sight picture)
   - Both hands grip their handles/forend along the exact axis defined in Step (a) with natural wrist/finger alignment
   - Skin pattern flows continuously with no untextured solid-color blocks

   **Mandatory hand-pose verification for special / killstreak weapons (`minigun`, etc.):**
   Because special weapons have no firing-range loadout slot, you **must** verify their first-person hand pose using:
   - The calibrated **Studio Hands (`view_hands.png`)** panel directly on `pruefblatt_<weapon_id>.png` (rendered with `pose.hands = true` for every weapon, including special weapons), **and/or**
   - A local co-op killstreak test against `127.0.0.1` (never against live servers):
     ```bash
     # Terminal 1 (local server without --data):
     ./build/linux-release/bin/milly_server --coop --port 27999 --test-killstreaks-ready
     # Terminal 2 (silent & sandboxed client activating killstreak slot 3, BTN_STREAK_3 = 134217728):
     ./Milly --test-image coop_match --test-image-after 4 --hidden --mute --sandbox \
       --server 127.0.0.1 --port 27999 --test-buttons-after 134217728 --output output/ks_hand_check
     ```

3. **Update & verify the weapon SVG icon:**
   ```bash
   python tools/icons_from_model.py <weapon_id>
   ```
   Check the generated `assets/icons/weapon_<weapon_id>.svg` and model coverage percentage in the log. (Special weapons like `minigun` are supported; hand-crafted icons without the auto-generation header are skipped automatically unless `--force` is passed.)

4. **Run the full core test suite:**
   ```bash
   # Windows: .\build\release\bin\milly_tests.exe  |  Linux: ./build/linux-release/bin/milly_tests
   ./build/linux-release/bin/milly_tests
   ```
   Include in your summary report: dimensions (W×H×L cm), part count, geometry check result, reference IoU % (side/front/top), tested skins/attachments, hand-pose verification method, and anything that was not run.
