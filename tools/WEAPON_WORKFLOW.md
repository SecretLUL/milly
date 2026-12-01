# Mandatory 4-Step Weapon Workflow (Milly)

This guide is mandatory for **all contributors and AI agents** creating a new 3D weapon or visually reworking an existing weapon.
It builds directly on the **weapon build pipeline** (`client/weapons/`, `client/weapons_checker.*`, `tools/weapon_check.py`, `tools/icons_from_model.py`).

> **Core rules:**
> - **No new 3D weapon model without a reference image:** Always obtain a reference image from the developer before starting a new weapon.
> - **No external 3D file formats / no TOML live-reload for geometry:** Weapons remain compact, deterministic C++20 under `client/weapons/<name>.cpp` (one file per weapon).
> - **All automated launches must be silent & sandboxed:** Always pass `--versteckt --stumm --sandkasten`; never modify real player data files (`save.toml`, `builds.toml`, `settings.toml`).

---

## The 4 Mandatory Steps

### Step (a): Place Reference Image on 1 cm Grid & Record Measurement Table
Before writing the first line of C++:

1. Overlay the reference image (ideally a clean side profile) onto the calibrated 1 cm coordinate grid:
   ```powershell
   python tools\weapon_check.py --raster-vorlage path\to\reference.png --laenge-cm 82 --ausgabe output\template_weapon.png
   # If the muzzle points left in the reference image, also pass: --ref-spiegeln
   ```
2. Inspect the generated PNG yourself and create a brief **measurement table** in Milly weapon coordinates:
   - **`+Z`**: forward toward the muzzle (in meters; labeled in cm on the grid)
   - **`+Y`**: upward (iron sights, top rail)
   - **`+X`**: sideways (weapon centerline is `x = 0`)
   - Measure: stock/buttstock, receiver (lower/upper), grip angle & length, trigger guard, magazine, handguard, barrel, muzzle, sights, and attachment anchor points (`slotAnker`).

---

### Step (b): Build Blockout (Rough Silhouette) & Compare Against Reference Overlay
1. Create (or open) `client/weapons/<name>.cpp` (English filename, e.g. `assault_rifle.cpp` for weapon ID `sturmgewehr`) and build **only the main assemblies** first (receiver, stock, barrel, handguard, grip, magazine) using clean primitives.
2. **Use LEGO docking instead of blind coordinates** (see `client/weapons/builder.h`):
   - Every `Bauer` method returns a `TeilBox` (`min`/`max`, `links()`, `rechts()`, `unten()`, `oben()`, `hinten()`, `vorn()`, `breite()`, `hoehe()`, `laenge()`, `mitte()`, `groesse()`).
   - Dock subsequent parts directly relative to prior parts (`ANDOCK_UEBERLAPP = 1 mm` prevents unintended air gaps):
     - `b.darueber(base, ...)` / `b.aufOberkante(base, ...)`
     - `b.darunter(base, ...)` / `b.unterUnterkante(base, ...)`
     - `b.davor(base, ...)` / `b.dahinter(base, ...)`
     - `b.linksAn(base, ...)` / `b.rechtsAn(base, ...)`
     - `b.rohrDavor(base, ...)`
3. Build (`tools\build.bat release --ohne-linux --ohne-nas` or `./tools/build_linux.sh release`) and immediately run the **reference comparison**:
   ```powershell
   python tools\weapon_check.py <weapon_id> --referenz path\to\reference.png --ausgabe output\blockout_<weapon_id>
   # Optional: --ref-spiegeln, --ref-schwelle <VALUE>, --ohne-ingame (fastest during blockout)
   ```
4. Inspect `pruefblatt_<weapon_id>.png`, `referenz_overlay.png`, and `referenz_diff.png`:
   - **Green** = match, **Red** = 3D model protrudes beyond reference, **Blue** = reference area missing from 3D model.
   - Refine proportions and overall length until the silhouette fits cleanly (high IoU overlap, no misaligned assemblies).

---

### Step (c): Dock Details, Primitives, Moving Parts, Attachments & Skins
Once the blockout fits, add details cleanly:

1. **Available primitives & helpers in `client/weapons/builder.h`:**
   - `teil` / `stahl` / `polymer` / `blank` (`Form::Quader`, `Form::Fase`)
   - `zylinderZ` / `zylinderY` / `zylinderX` (`Form::Zylinder`)
   - `keil` (`Form::Keil`)
   - `kegelZ` / `kegelY` / `kegelX` (`Form::Kegel`) – e.g. warhead tips, cones, front sight posts
   - `kegelstumpfZ` / `kegelstumpfY` / `kegelstumpfX` (`Form::Kegelstumpf`) – e.g. venturi nozzles, muzzle tapers, optic bells, gas blocks
   - `bogen(start, control, end, width, thickness, segments, ...)` – quadratic Bézier curve with unified plane, automatic joint overlap, and anti-Z-fighting width offset for trigger guards, curved magazines, carry handles, and crossbow limbs
2. **Avoid Z-fighting:**
   - Two parts with **different colors or material types** must never have overlapping coplanar exterior faces (`< 0.12 mm`).
   - Surface details (engravings, plates, rails, badges, glowing dots) must always sit at least **0.3–1.0 mm** proud of the backing surface or cleanly recessed.
3. **Explicitly mark intentionally floating exceptions:**
   - Only genuine exceptions (such as a floating holographic reticle) belong in a `{ auto s = b.schwebend(); ... }` scope. Everything else must be physically connected.
4. **Support all 41 skins cleanly:**
   - For camouflaged base surfaces, always call `b.tarne(light, dark, t.muster())`, and for darker/lighter skin accents always use `b.ton(color, factor)` (instead of raw `dunkler(...)`) so animated/patterned skins (`Streak Energy`, `Dark Matter`, `Leopard`, etc.) have no untextured flat accent blocks.
5. **Wire up moving parts & attachments:**
   - Verify that bolt (`verschluss`), charging handle (`spannhebel`), pump forend (`pumpAnteil`), folding stock (`schaftSichtbar`), bipod (`zweibeinAnteil`), and detached magazine (`magazinWeg`) do not detach or leave floating pieces even at their extreme positions.
   - Dock all compatible attachments from `config/attachments.toml` cleanly via `slotAnker(...)`.

---

### Step (d): Mandatory Sign-Off (All 4 Checks)
A new or reworked weapon is only complete when **all four** checks pass and have been visually verified:

1. **Automated 3D geometry & skin checker (0 errors):**
   ```powershell
   .\build\release\bin\milly.exe --pruefe-waffen <weapon_id>
   .\build\release\bin\milly_tests.exe -sf="*test_weapons_geometry*"
   ```
   Required result: **0 floating islands**, **0 critical Z-fights**, **0 attachment errors**, **0 pose errors**, **0 missed skin accent parts**.

2. **6-view studio sheet + in-game hand pose + ADS sight picture:**
   ```powershell
   python tools\weapon_check.py <weapon_id> --referenz path\to\reference.png
   # Plus at least one skin/attachment check (e.g. Streak Energy + optic):
   python tools\weapon_check.py <weapon_id> --bau "optik=holo,kosmetik=tarn_serien_energie" --ausgabe output\weapon_check\<weapon_id>_skin
   ```
   Inspect the generated `pruefblatt_<weapon_id>.png` (all 6 studio views, 1 cm grid, hand pose, ADS view, and reference diff) yourself and verify:
   - No floating parts, air gaps, or clipped edges
   - Iron sights cleanly aligned in ADS (unobstructed sight picture)
   - Hands grip the pistol grip and forend naturally
   - Skin pattern flows continuously with no untextured solid-color blocks

3. **Update & verify the weapon SVG icon:**
   ```powershell
   python tools\icons_from_model.py <weapon_id>
   ```
   Check the generated `assets/icons/weapon_<name>.svg` and coverage percentage in the log.

4. **Run the full core test suite:**
   ```powershell
   .\build\release\bin\milly_tests.exe
   ```
   Include in your summary report: dimensions (W×H×L cm), part count, geometry check result, reference IoU %, tested skins/attachments, and anything that was not run.
