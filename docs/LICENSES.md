# Third-Party & Original Assets in Milly: Sources and Licenses

Every asset file in the repository is documented here with its source, author, and license.

All third-party sounds listed below are licensed under **CC0 1.0** (Creative Commons Zero: public domain dedication, free to use and redistribute without attribution). License text: https://creativecommons.org/publicdomain/zero/1.0/

Licenses were verified on their respective source pages on 2026-11-20 (Kenney packs also include a local `License.txt`).

## Sounds (`assets/sounds/`)

| File in Project | Source | Author | License | Modifications |
|---|---|---|---|---|
| `shot_1.wav`, `shot_2.wav` | "The Free Firearm Sound Library", `AR-15/D_32P.wav` (AR-15 close mic). https://opengameart.org/content/the-free-firearm-sound-library | Ben Jaszczak & contributors, submitted by bart | CC0 | Two single shots trimmed, faded out, converted from 24-bit/96 kHz to 16-bit/48 kHz |
| `enemy_shot_1.wav`, `enemy_shot_2.wav` | Same library, `AK-47/C_31P.wav` (AK-47 mid-distance) | Same as above | CC0 | Same as above, downmixed to mono |
| `buckshot_1.wav`, `buckshot_2.wav` | Same library, `Nova/O_21P.wav` (Benelli Nova pump shotgun, close mic) | Same as above | CC0 | Two single shots trimmed, faded out, converted to 16-bit/48 kHz |
| `reload.wav` | "Gun reload sounds", `assaultriflereload1_0.wav`. https://opengameart.org/content/gun-reload-sounds | SpringySpringo | CC0 | Unmodified, renamed only |
| `shot_smg_1.wav`, `shot_smg_2.wav` | "The Free Firearm Sound Library", `Carl Gustav M45/G_31P.wav` (9 mm SMG, close mic) | Same as `shot_1.wav` | CC0 | Two single shots trimmed, faded out, converted to 16-bit/48 kHz |
| `shot_pistol_1.wav`, `shot_pistol_2.wav` | Same library, `Walther PPQ/X_39P.wav` (9 mm pistol, close mic) | Same as above | CC0 | Same as above |
| `shot_buckshot_1.wav`, `shot_buckshot_2.wav` | Same library, `Model 12/K_22P.wav` (Winchester Model 12 pump shotgun, close mic) | Same as above | CC0 | Same as above |
| `shot_sniper_1.wav`, `shot_sniper_2.wav` | "The Free Firearm Sound Library", `Tikka/W_29P.wav` & `W_24P.wav` (Tikka T3 .30-06, close & mid) and `Mosin Nagant/M_21P.wav` & `M_26P.wav` (Mosin Nagant 7.62×54, close & mid) | Same as `shot_1.wav` | CC0 | Two shots per file high-pass filtered (above 35 Hz), transient-aligned, slightly pitch-shifted, layered with reverb and a procedurally synthesized sub-bass thump, converted to 16-bit/48 kHz |
| `reload_pistol.wav` | "Gun reload sounds", `gunreload1.wav` | SpringySpringo | CC0 | Unmodified, renamed only |
| `step_1.ogg` to `step_5.ogg` | "Impact Sounds" 1.0, `footstep_concrete_000` to `_004`. https://kenney.nl/assets/impact-sounds | Kenney (www.kenney.nl) | CC0 | Unmodified, renamed only |
| `impact_1.ogg` to `impact_5.ogg` | "Impact Sounds" 1.0, `impactMining_000` to `_004` | Kenney | CC0 | Unmodified, renamed only |
| `hit_body_1.ogg` to `hit_body_5.ogg` | "Impact Sounds" 1.0, `impactSoft_medium_000` to `_004` | Kenney | CC0 | Unmodified, renamed only |
| `landing_1.ogg` to `landing_3.ogg` | "Impact Sounds" 1.0, `impactSoft_heavy_000` to `_002` | Kenney | CC0 | Unmodified, renamed only |
| `damage_1.ogg` to `damage_3.ogg` | "Impact Sounds" 1.0, `impactPunch_heavy_000` to `_002` | Kenney | CC0 | Unmodified, renamed only |
| `metal_ring_1.ogg` to `metal_ring_3.ogg` | "Impact Sounds" 1.0, `impactMetal_light_000` to `_002` | Kenney | CC0 | Unmodified, renamed only |
| `plate_break_1.ogg`, `plate_break_2.ogg` | "Impact Sounds" 1.0, `impactPlate_heavy_000` & `_001` | Kenney | CC0 | Unmodified, renamed only |
| `explosion_1.wav` | "Mechanical Explosion", `mechanical_explosion.wav`. https://opengameart.org/content/mechanical-explosion | Spring Spring | CC0 | Unmodified, renamed only |
| `explosion_2.wav` | "Chunky Explosion", `Chunky Explosion.mp3`. https://opengameart.org/content/chunky-explosion | Joth | CC0 | Converted from MP3 to 16-bit WAV (via ffmpeg), trimmed at 3.5 s, 1 s fade-out |
| `grenade_bounce_1.wav` to `grenade_bounce_3.wav` | "Metal Impact Sounds", `clink1.wav` to `clink3.wav`. https://opengameart.org/content/metal-impact-sounds | BMacZero (Brian MacIntosh) | CC0 | Unmodified, renamed only |
| `helmet_hit_1.wav`, `helmet_hit_2.wav` | "Metal Impact Sounds", `bing1.wav` & `bong1.wav` | BMacZero (Brian MacIntosh) | CC0 | Unmodified, renamed only |
| `knife_hit_1.ogg`, `knife_hit_2.ogg` | "RPG Audio" 1.0, `knifeSlice` & `knifeSlice2`. https://kenney.nl/assets/rpg-audio | Kenney | CC0 | Unmodified, renamed only |
| `grenade_pin.ogg` | "RPG Audio" 1.0, `metalLatch` | Kenney | CC0 | Unmodified, renamed only |
| `revive.ogg` | "RPG Audio" 1.0, `cloth1` | Kenney | CC0 | Unmodified, renamed only |
| `pump_back.ogg`, `pump_forward.ogg` | "RPG Audio" 1.0, `metalLatch` & `metalClick` | Kenney | CC0 | Unmodified, renamed only; played sequentially at lower pitch for shotgun pumping |
| `round.ogg` | "RPG Audio" 1.0, `beltHandle1` | Kenney | CC0 | Unmodified, renamed only (shell insertion) |
| `weapon_draw.ogg` | "RPG Audio" 1.0, `handleSmallLeather` | Kenney | CC0 | Unmodified, renamed only (weapon switch) |
| `plate_velcro.wav` | "202 More Sound Effects", `Velcro/Velcro_01.wav` from `MoreSounds.zip`. https://opengameart.org/content/202-more-sound-effects | OwlishMedia | CC0 | Unmodified, renamed only |
| `flash_bang.ogg` | "25 CC0 bang / firework SFX", `bang_06.ogg` from `25-CC0-bang-sfx.zip`. https://opengameart.org/content/25-cc0-bang-firework-sfx | rubberduck | CC0 | Unmodified, renamed only |
| `shot_1..4.wav`, `shot_smg_1..3.wav`, `shot_buckshot_1..2.wav`, `buckshot_1..2.wav`, `enemy_shot_1..3.wav` | "The Free Firearm Sound Library" (close & mid recordings of AR-15, Carl Gustav M45, Model 12, Nova, AK-47) + Kenney "RPG Audio" (`metalClick`, `metalLatch`) | Ben Jaszczak et al. / Kenney | CC0 | High-pass filtered (sub-sonic removed), layered from close, mid, mechanical, and punch buses, loudness-normalized (16-bit/48 kHz) |
| `shot_pistol_1..3.wav` | "The Free Firearm Sound Library" (`Walther PPQ/X_39P.wav`, `X_31P.wav` + low-mid body from `1911/A_42P.wav`) + Kenney "RPG Audio" (`metalClick`) | Ben Jaszczak et al. / Kenney | CC0 | Two-bus layering (9 mm low-mid body 150–460 Hz + Walther PPQ snap & slide click), 48 Hz high-pass, soft limiter at ~−1.2 dBFS (16-bit/48 kHz stereo) |
| `shot_deagle_1..3.wav` | "The Free Firearm Sound Library" (`1911/A_42P.wav` & `A_34P.wav`, `1917/B_24P.wav` & `B_16P.wav`, `Arisaka/E_25P.wav` & `E_18P.wav`, `Model 12/K_22P.wav`), OGA "25 CC0 bang / firework SFX" (`cannon_01..03.ogg`), Kenney "RPG Audio" (`metalLatch.ogg`) & "Impact Sounds" (`impactMetal_heavy_000.ogg`) | Ben Jaszczak et al. / rubberduck / Kenney | CC0 | Three-bus .50 AE layering: tight sub-bass/cannon punch (50–250 Hz), aggressive crack & heavy steel slide, thunderous tail (1.38 s), 34 Hz high-pass, soft limiter at −0.75 dBFS (16-bit/48 kHz stereo) |
| `old_shot.wav`, `old_shot_smg.wav`, `old_shot_buckshot.wav`, `old_shot_pistol.wav` | Same library (single unlayered close recording each) | Same as above | CC0 | Pre-M5c reference cuts for Old vs. New comparison in the Sound Preview menu |
| `hitmarker_1..3.wav`, `hitmarker_armor_1..2.wav`, `headshot_1..2.wav`, `kill_1..2.wav`, `headshot_kill_1..2.wav`, `streak.wav`, `medal.wav`, `level_up.wav`, `heartbeat.wav` | Kenney "Impact Sounds" (`impactGeneric_light`, `impactPlate_*`, `impactGlass_*`, `impactMetal_light`, `impactPunch_heavy`, `impactSoft_heavy`, `impactBell_heavy`), Kenney "RPG Audio" (`metalClick`, `metalLatch`, `bookPlace`, `handleCoins`), OGA "Metal Impact Sounds" (`clink1..2`, `bing1`), OGA "25 CC0 bang / firework SFX" (`cannon_01..03`, `bang_04`) | Kenney / BMacZero / rubberduck | CC0 | Layered, filtered, combined with punch & tonal shimmer, loudness-normalized to 16-bit/48 kHz |
| `casing_brass_1..3.wav`, `casing_buckshot_1..2.wav`, `impact_metal_1..3.wav`, `impact_wood_1..3.wav`, `ricochet_1..3.wav`, `bullet_whizz_1..3.wav`, `body_fall_1..3.wav`, `weapon_drop_1..2.wav`, `cloth_sprint_1..3.wav`, `slide_1..2.wav`, `menu_click.wav`, `menu_hover.wav`, `magazine_low_1..2.wav`, `rack_1..2.wav`, `breath_in.wav`, `breath_out.wav` | Kenney "Impact Sounds" (`impactMetal_*`, `impactWood_*`, `impactPlank_*`, `impactSoft_*`, `impactGeneric_light`), Kenney "RPG Audio" (`handleCoins*`, `dropLeather`, `cloth*`, `clothBelt*`, `metalPot*`, `beltHandle2`, `metalClick`, `metalLatch`, `drawKnife1`, `bookFlip1`), OGA "Metal Impact Sounds" (`clink1..3`); `bullet_whizz` & `breath_*` synthesized from filtered noise | Kenney / BMacZero / synthesized | CC0 | Filtered, layered, loudness-normalized to 16-bit/48 kHz |
| `ambience_wind.ogg` | Synthesized from filtered stereo noise (`tools/sounds_step13.py`) | Original | CC0 | Pure exterior wind without melody (55–1150 Hz, gentle gusts), seamless 14 s loop, −24 dBFS, 48 kHz OGG |
| `ambience_industrial.ogg` | "Factory ambiance", `Factory.ogg`. https://opengameart.org/content/factory-ambiance | yd | CC0 | Filtered (32–1750 Hz), seamless 14 s loop (2.5 s crossfade), normalized to −24 dBFS, 48 kHz OGG |
| `ambience_hall.ogg` | "30 CC0 SFX loops", `ambient_01.ogg` & `ambient_03.ogg` from `sfx_loops.zip`. https://opengameart.org/content/30-cc0-sfx-loops | rubberduck | CC0 | Mixed, 1100 Hz low-pass, seamless 12 s loop (2.2 s crossfade), normalized to −24 dBFS, 48 kHz OGG |
| `music_menu.ogg` | "Pondering the Cosmos", `Ruskerdax - Pondering the Cosmos_0.mp3`. https://opengameart.org/content/pondering-the-cosmos | Ruskerdax | CC0 | Seamless 283 s full-track loop (2.1 s to 285.2 s, sample-matched with 2.5 s crossfade), 28 Hz high-pass, 48 kHz OGG |
| `accent_wave.ogg`, `accent_end.ogg` | Procedurally synthesized analog-synth stingers (`tools/sounds_step13.py`, matched to `music_menu.ogg`) | Original | CC0 | Sub-drop + warm/dark analog synth chord with stereo reverb, 48 kHz OGG |
| `enemy_radio_contact_1..7.wav`, `enemy_radio_grenade_1..5.wav`, `enemy_radio_combat_1..10.wav` | Original English voice recordings by Ammar + radio static from "Static" (`ScatterNoise1.mp3`, https://opengameart.org/content/static) | Ammar Nashar / xhunterko (static) | Original / CC0 | Auto-sliced, tactical radio bandpass (380–3400 Hz), subtle saturation, squelch clicks & pitch/helmet variations (`tools/voices_distort.py`) |
| `enemy_equipment_1..3.wav` | Kenney "RPG Audio" 1.0 (`clothBelt`, `clothBelt2`, `cloth2`, `handleSmallLeather`, `metalClick`, `metalLatch`). https://kenney.nl/assets/rpg-audio | Kenney | CC0 | Layered, bandpass 260–5500 Hz, normalized to −20 dBFS, 16-bit/48 kHz mono |
| `enemy_pain_1..8.wav` | Original recordings by Ammar | Ammar Nashar | Original | Sliced, natural presence EQ (110–6800 Hz), light compression & pitch variation (`tools/voices_distort.py`) |
| `bomber_scream_1..3.wav`, `bomber_call_1..3.wav` | Original voice recordings by co-developer ("AAAAAAAA" and "FOR OUR LEADER") | Co-developer | Original | Sliced into 3 vocal variants with scream presence EQ, compressor, saturation & short yard reverb, normalized to ~−12 dBFS (16-bit/48 kHz mono) |
| `pyro_flame.wav`, `pyro_tank_explosion.wav`, `phantom_teleport.wav`, `phantom_katana_draw.wav`, `phantom_katana_slash.wav`, `sentry_deploy.wav`, `sentry_target.wav`, `sentry_shot.wav`, `drone_explosion.wav`, `emp_explosion.wav` | Procedurally synthesized in Python/NumPy/SciPy for Milly | Original | CC0 | Multi-layered Phase-1 boss effects (Pyro, Phantom, Technician incl. Sentry Guns, Shield Drone & EMP), high-pass filtered, soft-limited, 16-bit/48 kHz mono PCM WAV |
| `boss_juggernaut_*_1..2.wav` (6), `boss_pyro_*_1..2.wav` (6), `boss_phantom_*_1..2.wav` (6), `boss_technician_*_1.wav` (5), `boss_vex_*_1.wav` (10) | Original English voice recordings by Ammar + radio static from "Static" (`ScatterNoise1.mp3`, https://opengameart.org/content/static) | Ammar Nashar / xhunterko (static) | Original / CC0 | Auto-sliced, per-boss vocal processing (heavy helmet sub-radio, gas-mask resonance, shadow doubling + reverb, digital headset beep, mech PA loudspeaker) via `tools/boss_voices_distort.py` (16-bit/48 kHz mono WAV) |

Raw source packs are stored locally under `downloads/` only (gitignored).
The scripts `tools/sounds_prepare.py`, `tools/sounds_step13.py`, `tools/voices_distort.py`, and `tools/boss_voices_distort.py` generate the processed files above.

**Synthesized at runtime (no external files):** Hitmarker tone, kill tone, headshot tone, dry-fire click, test tone, underbarrel grenade launch & switch click, knife/throw whoosh, flashbang ringing, smoke grenade hiss, wave start/end signals, spotted cue, and all 15 procedural Commander VEX boss sounds (`client/audio_events.cpp`, Original / CC0).

**Derived at startup from files above:** Suppressed shots are filtered and shortened at runtime from `shot_1..2.wav`, `shot_smg_*`, `shot_buckshot_*`, `shot_pistol_*`, `shot_sniper_*`, and `shot_deagle_*` (no separate WAV files).

## Shaders

`assets/shader/scene.fs` is based on the raylib example `shaders_shadowmap_rendering` (zlib license, Copyright (c) 2023-2025 TheManTheMythTheGameDev), heavily modified.

## Fonts

Milly bundles fonts in `assets/fonts/`, all licensed under the **SIL Open Font License 1.1** (free to use and redistribute with the game; full license texts are stored alongside as `OFL_*.txt`). Downloaded unmodified from Google Fonts (`https://github.com/google/fonts`, `ofl/`).

| Files in Project | Font | Author (per license) | License | Modified |
|---|---|---|---|---|
| `BarlowSemiCondensed-Medium.ttf`, `BarlowSemiCondensed-SemiBold.ttf`, `OFL_BarlowSemiCondensed.txt` | Barlow Semi Condensed (`ofl/barlowsemicondensed`) | The Barlow Project Authors (https://github.com/jpt/barlow), 2017 | SIL OFL 1.1 | No |
| `Rajdhani-Medium.ttf`, `Rajdhani-Bold.ttf`, `OFL_Rajdhani.txt` | Rajdhani (`ofl/rajdhani`) | Indian Type Foundry, 2014 | SIL OFL 1.1 | No |
| `ChakraPetch-Medium.ttf`, `ChakraPetch-SemiBold.ttf`, `OFL_ChakraPetch.txt` | Chakra Petch (`ofl/chakrapetch`) | The Chakra Petch Project Authors (https://github.com/m4rc1e/Chakra-Petch), 2018 | SIL OFL 1.1 | No |

If a bundled font file is missing, the game falls back to Windows Segoe UI (`C:\Windows\Fonts`) or raylib's built-in font.

## Icons

All icons in `assets/icons/` (SVG files, including enemy/boss icons, perks, field upgrades such as `field_adrenaline.svg`, killstreaks, medals, and weapon silhouettes) are custom-made for Milly (Original / CC0). None originate from external icon packs.

## Profile Pictures & Accessories

The colored profile pictures in `assets/profile/` (`picture_milly.svg`, `picture_combat_bear.svg`, `picture_commander.svg`, `picture_blood_moon.svg`) and all 12 accessory icons (`assets/icons/profile_*.svg`) are hand-drawn for Milly (Original / CC0). All remaining profile pictures and banners are procedurally generated from icons and camouflage patterns.

## Libraries

- **nanosvg** (`nanosvg.h`, `nanosvgrast.h`): fetched at build time from https://github.com/memononen/nanosvg (commit `239e102`). Author: Mikko Mononen. License: zlib.
- **stb_vorbis**: included inside the miniaudio package (`extras/stb_vorbis.c`). Author: Sean Barrett. License: Public Domain or MIT.
- **ma_reverb_node / verblib**: included inside the miniaudio package (`extras/nodes/ma_reverb_node/`, based on Freeverb). Author: Philip Bennefall. License: MIT-0 or Public Domain.
- **Core dependencies** (raylib, miniaudio, Dear ImGui, rlImGui, Jolt Physics, Recast/Detour, ENet, toml++, doctest) are fetched automatically via CMake `FetchContent` (pinned in `CMakeLists.txt`; see [`docs/TECH_NOTES.md`](TECH_NOTES.md) for licenses).
