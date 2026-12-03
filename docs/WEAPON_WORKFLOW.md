# Mandatory 4-Step Weapon Workflow (Milly)

This guide is mandatory for **all contributors and AI agents** creating a new 3D weapon or visually reworking an existing weapon.
It builds directly on the **weapon build pipeline** (`client/weapons/`, `client/weapons_checker.*`, `tools/weapon_check.py`, `tools/icons_from_model.py`).

> **Core rules:**
> - **No new 3D weapon model without reference images:** Always obtain reference images from the developer before starting a new weapon (ideally a clean 90° side profile plus 3/4, front, or top views for complex assemblies).
> - **No external 3D file formats / no TOML live-reload for geometry:** Weapons remain compact, deterministic C++20 under `client/weapons/<name>.cpp` (one file per weapon).
> - **All automated launches must be silent & sandboxed:** Always pass `--hidden --mute --sandbox`; never modify real player data files (`save.toml`, `builds.toml`, `settings.toml`).

---

## The 4 Mandatory Steps

### Step (a): Separate Reference Views, Calibrate 1 cm Grid & Record 3D Orientation Table
Before writing the first line of C++:

1. **Separate reference photos strictly by camera angle (prevent 2D side-profile bias):**
   - **True 90° side profile only → `--grid-template` and `--reference` (IoU):** Never pass a 3/4 photo to `--grid-template` or `--reference`, and **never project an opening, loop, or handle seen in a 3/4 photo into the `Y-Z` side contour** (see commit `0bd95b9`, where the Minigun's transverse `X-Y` carry handle was mistakenly projected as a longitudinal `Y-Z` loop).
   - **3/4, front, and top photos → multi-view verification:** Use these explicitly to verify cross-sections, widths, and handle/rail planes against `view_front.png`, `view_top.png`, and `view_angle.png`.

2. **Overlay the 90° side profile onto the calibrated 1 cm coordinate grid:**
   ```bash
   python tools/weapon_check.py --grid-template path/to/side_profile.png --length-cm 82 --output output/template_weapon.png
   # If the muzzle points left in the reference image, also pass: --ref-mirror
   ```

3. **Inspect the generated PNG and record a measurement table** in Milly weapon coordinates:
   - **`+Z`**: forward toward the muzzle (in meters; labeled in cm on the grid)
   - **`+Y`**: upward (iron sights, top rail)
   - **`+X`**: sideways right (weapon centerline is `x = 0`)
   - Measure: stock/buttstock, receiver (lower/upper), grip angle & length, trigger guard, magazine, handguard, barrel, muzzle, sights, and attachment anchor points (`slotAnchor`).

4. **Mandatory "3D Orientation & Ergonomics" table** (fill out before writing C++ for every relevant assembly: grips, carry handles, magazines, sights, bipods, folding stocks):

   | Assembly | Plane / Primary Axis | Grip Axis & Hand Grasp | Orthogonal Visibility Check (Side / Front / Top) |
   | :--- | :--- | :--- | :--- |
   | **Example: Minigun front carry handle** | `X-Y` transverse inverted-U at fixed `z` (top bar along `X`) | Left hand grasps horizontally along `X` overhand, fingers curled toward `+Z` | **Side (`view_left`):** thin vertical edge, *no* loop hole; **Front (`view_front`):** open inverted-U arch; **Top (`view_top`):** transverse bar spanning `-X..+X` |
   | **Example: Rear pistol grip** | `Y-Z` longitudinal, tilted forward around `X` | Right hand wraps around vertical/tilted post, thumb on `+Y`/`-X` side | **Side:** full tilted profile; **Front:** narrow width along `X`; **Top:** centered at `x = 0` |
   | **Example: Curved box magazine** | `Y-Z` longitudinal curve (or `X-Z` side-mounted if applicable) | Left hand grasps during reload (`magDrop` / `magRemoved`) | **Side:** full curve & length; **Front:** slim rectangular cross-section; **Top:** centered or clearly offset on side |
   | **Example: Bipod / folding stock / sights** | State stowed & deployed axes (`X-Y` splayed legs, `X-Z` side-fold, etc.) | No clipping with hands or receiver in stowed or deployed pose | **Side / Front / Top:** verify clearance, leg splay in `view_front`, hinge offset in `view_top` |

---

### Step (b): Build Blockout & Pass the 3-Axis Blockout Gate
1. Create (or open) `client/weapons/<name>.cpp` (English filename, e.g. `assault_rifle.cpp` for weapon ID `assault_rifle`) and build **only the main assemblies** first (receiver, stock, barrel, handguard, grips, carry handles, magazine) using clean primitives.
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
   python tools/weapon_check.py <weapon_id> --reference path/to/side_profile.png --output output/blockout_<weapon_id>
   # Optional: --ref-mirror, --ref-threshold <VALUE>, --skip-ingame (fastest during blockout; studio hands view still renders)
   ```
4. **Mandatory 3-Axis Blockout Gate (must pass before Step (c)):**
   Inspect `pruefblatt_<weapon_id>.png`, `ref_overlay.png`, and `ref_diff.png` (**Green** = match, **Red** = 3D overhang, **Blue** = missing reference). Do **not** start Step (c) details until **all four** views agree with your reference photos and Step (a) orientation table:
   - **`view_left.png`** — side silhouette, overall length/height on the 1 cm grid, high IoU overlap, and *no* fake holes from 3/4 projection.
   - **`view_front.png`** — cross-section, receiver/barrel widths, and transverse arches/handles/bipods (`X-Y` plane).
   - **`view_top.png`** — top-down silhouette, rail/carry-handle/magazine widths, and symmetry (`X-Z` plane).
   - **`view_angle.png`** — 3/4 perspective compared directly against 3/4 reference photos.

---

### Step (c): Dock Details, Primitives, Moving Parts, Attachments & Skins
Once the 3-axis blockout gate passes, add details cleanly:

1. **Available primitives & helpers in `client/weapons/builder.h`:**
   - `part` / `steel` / `polymer` / `bare` (`Shape::Box`, `Shape::Bevel`)
   - `cylinderZ` / `cylinderY` / `cylinderX` (`Shape::Cylinder`)
   - `wedge` (`Shape::Wedge`)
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
   python tools/weapon_check.py <weapon_id> --reference path/to/side_profile.png
   # Plus at least one skin/attachment check for regular weapons (e.g. Streak Energy + optic):
   python tools/weapon_check.py <weapon_id> --build "optic=holo,cosmetic=camo_streak_energy" --output output/weapon_check/<weapon_id>_skin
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
   Include in your summary report: dimensions (W×H×L cm), part count, geometry check result, reference IoU %, tested skins/attachments, hand-pose verification method, and anything that was not run.
