#!/usr/bin/env python3
"""Generate Boss and Overdrive combat music for Milly using Google Lyria 3.5.

Workflow:
  1. Audition 6 fast 30-second samples (3 Boss styles + 3 Overdrive styles)
     saved as directly playable MP3 files in `output/music_samples/`:
       python tools/generate_music.py --mode samples

  2. Generate full-length studio tracks (`lyria-3.5`) for your chosen styles,
     automatically loudness-matched to `music_menu.ogg` (-16.5 LUFS), wrapped
     with a seamless loop crossfade, and encoded as 48 kHz stereo Vorbis `.ogg`
     directly into `assets/sounds/`:
       python tools/generate_music.py --mode full --boss industrial_metal --overdrive dark_synthwave

  3. Offline conversion of any existing MP3/WAV into a game-ready looping OGG:
       python tools/generate_music.py --convert output/music_samples/boss_full_raw.mp3 --target boss

Requires:
  - `GEMINI_API_KEY` environment variable (except for `--dry-run`, `--list`, `--convert`)
  - `pip install -U "google-genai>=3.5.0"`
  - `ffmpeg` and `ffprobe` on PATH (for `--mode full` and `--convert`)
"""

from __future__ import annotations

import argparse
import base64
from dataclasses import dataclass
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from typing import Optional

CLIP_MODEL = "lyria-3-clip-preview"
FULL_MODEL = "lyria-3.5"

TARGET_SAMPLE_RATE = 48_000
TARGET_CHANNELS = 2
TARGET_LUFS = -16.5
TARGET_TRUE_PEAK = -1.0
TARGET_LRA = 8.0
DEFAULT_CROSSFADE_SEC = 2.5
VORBIS_QUALITY = "5"


@dataclass(frozen=True)
class MusicPreset:
    category: str       # "boss" or "overdrive"
    key: str            # CLI identifier
    filename_stem: str  # sample file stem (without extension)
    label: str          # human-readable label
    clip_prompt: str    # 30-second audition prompt for lyria-3-clip-preview
    full_prompt: str    # full-length loopable prompt for lyria-3.5


PRESETS: dict[tuple[str, str], MusicPreset] = {}


def _register(preset: MusicPreset) -> None:
    PRESETS[(preset.category, preset.key)] = preset


# --- Boss music presets (Mini-Bosses & Commander VEX) ---
_register(
    MusicPreset(
        category="boss",
        key="industrial_metal",
        filename_stem="boss_1_industrial_metal",
        label="Boss 1: Dark Industrial / Cyberpunk-Metal",
        clip_prompt=(
            "Dark industrial cyberpunk metal boss fight theme, 130 BPM, D minor. "
            "Crushing drop-tuned distorted electric guitar riffs, pounding mechanical war drums, "
            "heavy analog sub-bass, aggressive distorted brass synth stabs, metallic percussion hits, "
            "high-stakes sci-fi FPS boss battle energy. Pure instrumental only, no vocals, no lyrics, no singing."
        ),
        full_prompt=(
            "A full-length loopable dark industrial cyberpunk metal boss fight soundtrack for a sci-fi first-person shooter, "
            "130 BPM, D minor, around 2 minutes long with consistent driving combat energy from start to finish and no silent fade-out. "
            "[Intro] Immediate heavy industrial drum groove and pulsing analog sub-bass lock in fast. "
            "[Main Theme] Crushing drop-tuned distorted electric guitars, pounding mechanical war drums, "
            "aggressive distorted synth brass stabs, and metallic percussion accents. "
            "[Breakdown] Tense rhythmic industrial bass and screeching cybernetic synth tension before slamming back in. "
            "[Climax] Relentless double-kick industrial metal riff and towering dark synth lead. "
            "Pure instrumental only, strictly no vocals, no lyrics, no singing, no spoken words."
        ),
    )
)

_register(
    MusicPreset(
        category="boss",
        key="epic_orchestral",
        filename_stem="boss_2_epic_orchestral",
        label="Boss 2: Epic Orchestral + Electronic Beats",
        clip_prompt=(
            "Epic dark cinematic orchestral and electronic hybrid boss fight theme, 128 BPM, C minor. "
            "Thunderous taiko and war drums, menacing low brass horns and cellos, urgent rhythmic string ostinatos "
            "layered with modern dark sci-fi synth bass and electronic percussion pulses. "
            "Pure instrumental only, no vocals, no choir lyrics, no singing."
        ),
        full_prompt=(
            "A full-length loopable epic dark cinematic orchestral and electronic hybrid boss fight soundtrack "
            "for a sci-fi tactical shooter, 128 BPM, C minor, around 2 minutes long with sustained dramatic combat momentum and no quiet fade-out. "
            "[Intro] Thunderous war drums and urgent low string ostinato enter immediately. "
            "[Main Theme] Menacing low brass horns, aggressive staccato cellos and violas layered over punchy modern electronic percussion and dark synth bass. "
            "[Bridge] Rising orchestral tension with pulsing sub-bass and brass swells. "
            "[Climax] Full cinematic orchestral assault fused with driving electronic drums and dark sci-fi synths. "
            "Pure instrumental only, strictly no vocals, no lyrics, no choir words, no singing."
        ),
    )
)

_register(
    MusicPreset(
        category="boss",
        key="darksynth",
        filename_stem="boss_3_darksynth",
        label="Boss 3: Dark Synthwave / Darksynth",
        clip_prompt=(
            "Original instrumental dark electronic synthwave boss composition, 126 BPM, F minor. "
            "Pulsing modular bass sequence, gritty analog poly-synth chords, tense angular sci-fi lead melody, "
            "punchy electronic snare and kick drums, brooding tactical sci-fi atmosphere. "
            "Original composition, pure instrumental only, no vocals, no lyrics, no singing."
        ),
        full_prompt=(
            "An original full-length loopable dark electronic synthwave boss battle soundtrack for a tactical sci-fi shooter, "
            "126 BPM, F minor, around 2 minutes long with steady relentless momentum and no quiet fade-out. "
            "[Intro] Pulsing modular analog bass sequence and punchy electronic drums establish an ominous groove immediately. "
            "[Main Theme] Gritty analog poly-synth chords, dark rhythmic bassline, and a tense angular sci-fi synth lead. "
            "[Bridge] Brooding cosmic synth textures and filtered bass sequence building intense pressure. "
            "[Climax] Full-power modular arpeggios, heavy electronic snare hits, and soaring original analog lead. "
            "Original composition, pure instrumental only, strictly no vocals, no lyrics, no singing."
        ),
    )
)

# --- Overdrive music presets (Post-Wave-10 Overdrive & Evacuation) ---
_register(
    MusicPreset(
        category="overdrive",
        key="dark_synthwave",
        filename_stem="overdrive_1_dark_synthwave",
        label="Overdrive 1: Fast Dark-Synthwave / Industrial-Electro (~142 BPM)",
        clip_prompt=(
            "High-octane dark synthwave and industrial electro combat music, 142 BPM, A minor. "
            "Relentless driving 16th-note analog bassline, razor-sharp distorted synth leads, "
            "punchy four-on-the-floor kick drum and crisp snare, surging adrenaline sci-fi wave survival energy. "
            "Pure instrumental only, no vocals, no lyrics, no singing."
        ),
        full_prompt=(
            "A full-length loopable high-octane dark synthwave and industrial-electro combat track for an intense sci-fi wave survival mode, "
            "142 BPM, A minor, around 2 minutes long with continuous driving momentum and no quiet outro. "
            "[Intro] Fast 16th-note analog bassline and crisp four-on-the-floor kick lock in immediately. "
            "[Main Groove] Razor-sharp distorted synth riffs, tight industrial hi-hats, punchy snare, and energetic neon arpeggios. "
            "[Escalation] Layered aggressive synth leads and gritty bass overdrive pushing pure adrenaline. "
            "[Climax] Full-throttle dark electro-synthwave groove with relentless forward drive. "
            "Pure instrumental only, strictly no vocals, no lyrics, no singing."
        ),
    )
)

_register(
    MusicPreset(
        category="overdrive",
        key="cyberpunk_dnb",
        filename_stem="overdrive_2_cyberpunk_dnb",
        label="Overdrive 2: Aggressive Cyberpunk Drum-and-Bass (~170 BPM)",
        clip_prompt=(
            "Aggressive cyberpunk drum and bass breakbeat combat music, 170 BPM, E minor. "
            "Fast rolling breakbeats, crisp snare snaps, deep growling neurofunk reese bass sweeps, "
            "tense futuristic sci-fi synth stabs, chaotic high-speed evacuation energy. "
            "Pure instrumental only, no vocals, no lyrics, no singing."
        ),
        full_prompt=(
            "A full-length loopable aggressive cyberpunk drum-and-bass combat soundtrack for a frantic sci-fi evacuation mode, "
            "170 BPM, E minor, around 2 minutes long with relentless unbroken tempo and no slow fade-out. "
            "[Intro] Rapid rolling breakbeats and deep neurofunk reese bass launch immediately. "
            "[Main Groove] Crisp high-speed drum-and-bass percussion, snarling modulated basslines, and tense futuristic synth stabs. "
            "[Bridge] Filtered breakbeat tension with sci-fi risers before slamming back into full speed. "
            "[Climax] Maximum-energy cyberpunk neurofunk groove built for nonstop shooter action. "
            "Pure instrumental only, strictly no vocals, no lyrics, no singing."
        ),
    )
)

_register(
    MusicPreset(
        category="overdrive",
        key="industrial_metal_synth",
        filename_stem="overdrive_3_industrial_metal_synth",
        label="Overdrive 3: Driving Industrial Metal-Synth (~135 BPM)",
        clip_prompt=(
            "Driving industrial metal-synth combat track, 135 BPM, D minor. "
            "Tight chugging palm-muted rhythm guitars fused with pulsing distorted industrial synths, "
            "relentless mechanical snare and punchy double-kick groove, sustained high-intensity sci-fi assault. "
            "Pure instrumental only, no vocals, no lyrics, no singing."
        ),
        full_prompt=(
            "A full-length loopable driving industrial metal-synth combat soundtrack for a sci-fi horde shooter, "
            "135 BPM, D minor, around 2 minutes long with steady unstoppable aggression and no quiet outro. "
            "[Intro] Tight palm-muted guitar chugs and mechanical industrial drums start right away. "
            "[Main Groove] Aggressive distorted rhythm guitars fused with pulsing analog industrial synths and heavy bass. "
            "[Breakdown] Syncopated mechanical percussion and distorted synth pulse keeping tension high. "
            "[Climax] Relentless double-kick industrial metal and searing cybernetic synth rhythm. "
            "Pure instrumental only, strictly no vocals, no lyrics, no singing."
        ),
    )
)

_register(
    MusicPreset(
        category="overdrive",
        key="dnb_melodic",
        filename_stem="overdrive_4_dnb_melodic",
        label="Overdrive 4: Melodic / Atmospheric Action DnB (~168 BPM)",
        clip_prompt=(
            "Original melodic futuristic action drum and bass track, 168 BPM, A minor. "
            "Soaring, catchy, memorable analog synth lead melody as the clear main hook, "
            "clean punchy two-step drum and bass beat with crisp snare, warm deep rolling sub-bass, "
            "lush cosmic synth chords, energetic and polished without chaotic glitches. "
            "Original composition, pure instrumental only, no vocals, no lyrics, no singing."
        ),
        full_prompt=(
            "An original full-length loopable fast high-octane cyberpunk action drum and bass combat track for an intense sci-fi shooter, "
            "locked at a fast 174 BPM, A minor, around 2 minutes long with relentless full-speed drum and bass rhythm from start to finish — "
            "strictly full-speed 174 BPM throughout, never slow, never half-time, no soft ambient breaks, no quiet fade-out. "
            "[Intro] Fast 174 BPM rolling two-step breakbeat drums, crisp snappy snare on beats 2 and 4, and tight deep rolling sub-bass hit at full energy immediately. "
            "[Drop 1] A sharp, catchy, energetic futuristic synth lead hook rides cleanly over relentless 174 BPM breakbeats, punchy kick and snare, and aggressive pulsing bass. "
            "[Drive] Tight high-speed drum and bass percussion with syncopated hi-hats, gritty rolling bassline, and punchy rhythmic synth stabs keeping maximum adrenaline. "
            "[Drop 2] Full-throttle 174 BPM action drum and bass drop bringing back the catchy futuristic lead hook with fierce clean drums and deep sub-bass — focused and punchy, not soft or dreamy. "
            "Original composition, pure instrumental only, strictly no vocals, no lyrics, no singing."
        ),
    )
)

_register(
    MusicPreset(
        category="overdrive",
        key="dnb_rock",
        filename_stem="overdrive_5_dnb_rock",
        label="Overdrive 5: Rock / Metal DnB with Guitar Hooks (~172 BPM)",
        clip_prompt=(
            "Original high-energy electronic rock and metal drum and bass anthem, 172 BPM, D minor. "
            "Catchy, soaring distorted electric guitar lead riff and tight rhythm guitars as the unmistakable main hook, "
            "slamming live-style drum and bass beat with explosive punchy snare, bright sawtooth synth harmonies, "
            "tight driving bassline, stadium adrenaline energy without messy sound effects. "
            "Original composition, pure instrumental only, no vocals, no lyrics, no singing."
        ),
        full_prompt=(
            "An original full-length loopable electronic rock and metal drum and bass combat soundtrack for a fast-paced sci-fi shooter, "
            "172 BPM, D minor, around 2 minutes long with relentless anthemic drive and no quiet fade-out. "
            "[Intro] Slamming drum and bass drums and a punchy distorted guitar riff launch immediately. "
            "[Main Hook] Catchy, soaring electric guitar lead melody doubled by bright sawtooth synths over explosive snare hits and driving bass. "
            "[Bridge] Tight palm-muted guitar chugs and rising synth harmony build tension into the drop. "
            "[Climax] Full-throttle rock drum and bass anthem hook with crisp powerful drums and memorable melodic guitar riffs. "
            "Original composition, pure instrumental only, strictly no vocals, no lyrics, no singing."
        ),
    )
)

_register(
    MusicPreset(
        category="overdrive",
        key="dnb_neurofunk",
        filename_stem="overdrive_6_dnb_neurofunk",
        label="Overdrive 6: Dark Melodic Neurofunk / Techstep (~170 BPM)",
        clip_prompt=(
            "Original sleek dark melodic neurofunk drum and bass track, 170 BPM, F minor. "
            "Haunting, catchy minor-key lead synth motif that anchors the track, "
            "surgical tight drum and bass percussion with crisp punchy snare, deep smooth rolling sub-bass and subtle dark bass movement, "
            "clean modern sci-fi mix without harsh chaotic noise. "
            "Original composition, pure instrumental only, no vocals, no lyrics, no singing."
        ),
        full_prompt=(
            "An original full-length loopable sleek dark melodic neurofunk drum and bass soundtrack for a tactical sci-fi shooter, "
            "170 BPM, F minor, around 2 minutes long with focused hypnotic intensity and no quiet fade-out. "
            "[Intro] Tight surgical drum and bass groove and deep smooth rolling sub-bass lock in immediately. "
            "[Main Hook] A haunting, memorable minor-key synth lead motif carries the melody cleanly over crisp snare hits and dark atmospheric pads. "
            "[Bridge] Filtered bass pulse and tense melodic synth arpeggio build controlled pressure. "
            "[Climax] Full dark melodic neurofunk drop combining the catchy lead motif, deep sub-bass, and razor-sharp drums without clutter. "
            "Original composition, pure instrumental only, strictly no vocals, no lyrics, no singing."
        ),
    )
)


def presets_for_category(category: str) -> list[MusicPreset]:
    return [p for (cat, _), p in PRESETS.items() if cat == category]


def get_preset(category: str, key: str) -> MusicPreset:
    preset = PRESETS.get((category, key))
    if preset is None:
        valid = ", ".join(p.key for p in presets_for_category(category))
        raise ValueError(f"Unknown {category} style '{key}'. Valid styles: {valid}")
    return preset


RETRY_SUFFIXES = (
    "",
    " Compose a completely original, distinct instrumental melody and rhythm.",
    " Emphasize original rhythmic percussion and unique harmonic progression.",
)


def _is_recitation_error(exc: Exception) -> bool:
    msg = str(exc).lower()
    return "recitation" in msg or "copyright" in msg


def generate_audio_bytes(prompt: str, model: str, max_attempts: int = 3) -> tuple[bytes, str]:
    """Call Lyria via google-genai Interactions API and return (audio_bytes, mime_type)."""
    if not (os.environ.get("GEMINI_API_KEY") or os.environ.get("GOOGLE_API_KEY")):
        raise RuntimeError(
            "GEMINI_API_KEY is not set in the environment. "
            "Set it as a Windows User Environment Variable (or `$env:GEMINI_API_KEY = '...'` in PowerShell) "
            "and open a new terminal."
        )

    try:
        from google import genai
    except ImportError as exc:
        raise RuntimeError(
            "The 'google-genai' package (>= 3.5.0) is required. Install it with: pip install -U \"google-genai>=3.5.0\""
        ) from exc

    # Lyria music models (`lyria-3-clip-preview`, `lyria-3.5`) are served on v1beta.
    client = genai.Client(http_options={"api_version": "v1beta"})
    last_exc: Optional[Exception] = None
    for attempt in range(max_attempts):
        suffix = RETRY_SUFFIXES[min(attempt, len(RETRY_SUFFIXES) - 1)]
        attempt_prompt = f"{prompt}{suffix}"
        try:
            interaction = client.interactions.create(
                model=model,
                input=attempt_prompt,
                store=False,
            )
            generated_audio = interaction.output_audio
            if not generated_audio or not generated_audio.data:
                raise RuntimeError(
                    f"Model '{model}' did not return audio data (status={getattr(interaction, 'status', '?')})."
                )
            raw_data = generated_audio.data
            audio_bytes = base64.b64decode(raw_data) if isinstance(raw_data, str) else bytes(raw_data)
            mime_type = getattr(generated_audio, "mime_type", None) or "audio/mpeg"
            return audio_bytes, mime_type
        except Exception as exc:
            last_exc = exc
            if _is_recitation_error(exc) and attempt + 1 < max_attempts:
                print(
                    f"    Recitation filter triggered on attempt {attempt + 1}/{max_attempts}; "
                    f"retrying with slightly varied phrasing...",
                    flush=True,
                )
                continue
            raise

    assert last_exc is not None
    raise last_exc


def extension_for_mime(mime_type: str) -> str:
    lower = mime_type.lower()
    if "wav" in lower:
        return ".wav"
    if "ogg" in lower:
        return ".ogg"
    return ".mp3"


def probe_duration_sec(audio_path: Path) -> float:
    ffprobe = shutil.which("ffprobe")
    if not ffprobe:
        raise RuntimeError("ffprobe not found on PATH. Install FFmpeg to convert full-length tracks.")
    res = subprocess.run(
        [
            ffprobe,
            "-v",
            "error",
            "-show_entries",
            "format=duration",
            "-of",
            "default=noprint_wrappers=1:nokey=1",
            str(audio_path),
        ],
        text=True,
        capture_output=True,
        check=False,
    )
    if res.returncode != 0 or not res.stdout.strip():
        raise RuntimeError(f"ffprobe failed for {audio_path}: {res.stderr.strip()}")
    return float(res.stdout.strip())


def build_seamless_loop_filter(duration_sec: float, crossfade_sec: float) -> tuple[str, bool]:
    """Return an FFmpeg filtergraph that creates a seamless loop + loudness match.

    Uses the tail-to-head wrap crossfade trick when the track is long enough:
    the final `crossfade_sec` of the track are crossfaded over the opening
    `crossfade_sec`, making the loop wrap point sample-continuous.
    """
    loudnorm = f"loudnorm=I={TARGET_LUFS}:TP={TARGET_TRUE_PEAK}:LRA={TARGET_LRA}"
    if crossfade_sec > 0.0 and duration_sec > (crossfade_sec * 2.0 + 2.0):
        split_at = duration_sec - crossfade_sec
        graph = (
            f"[0:a]atrim=start=0:end={split_at:.4f},asetpts=PTS-STARTPTS[body];"
            f"[0:a]atrim=start={split_at:.4f}:end={duration_sec:.4f},asetpts=PTS-STARTPTS[tail];"
            f"[tail][body]acrossfade=d={crossfade_sec:.4f}:c1=tri:c2=tri,{loudnorm}[out]"
        )
        return graph, True
    return f"[0:a]{loudnorm}[out]", False


def convert_to_game_ogg(
    input_audio: Path,
    output_ogg: Path,
    crossfade_sec: float = DEFAULT_CROSSFADE_SEC,
) -> dict[str, object]:
    """Trim silence, wrap seamless loop crossfade, loudness-match, and encode 48 kHz stereo Vorbis."""
    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg:
        raise RuntimeError("ffmpeg not found on PATH. Install FFmpeg to encode game-ready .ogg tracks.")

    output_ogg.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="milly_music_") as tmpdir:
        trimmed_wav = Path(tmpdir) / "trimmed.wav"
        trim_filter = (
            "silenceremove=start_periods=1:start_threshold=-45dB:start_silence=0.05,"
            "areverse,"
            "silenceremove=start_periods=1:start_threshold=-45dB:start_silence=0.05,"
            "areverse"
        )
        res1 = subprocess.run(
            [
                ffmpeg,
                "-y",
                "-v",
                "error",
                "-i",
                str(input_audio),
                "-af",
                trim_filter,
                "-ar",
                str(TARGET_SAMPLE_RATE),
                "-ac",
                str(TARGET_CHANNELS),
                str(trimmed_wav),
            ],
            text=True,
            capture_output=True,
            check=False,
        )
        if res1.returncode != 0:
            raise RuntimeError(f"ffmpeg silence trim failed: {res1.stderr.strip()}")

        trimmed_dur = probe_duration_sec(trimmed_wav)
        filter_complex, used_crossfade = build_seamless_loop_filter(trimmed_dur, crossfade_sec)
        res2 = subprocess.run(
            [
                ffmpeg,
                "-y",
                "-v",
                "error",
                "-i",
                str(trimmed_wav),
                "-filter_complex",
                filter_complex,
                "-map",
                "[out]",
                "-ar",
                str(TARGET_SAMPLE_RATE),
                "-ac",
                str(TARGET_CHANNELS),
                "-c:a",
                "libvorbis",
                "-q:a",
                VORBIS_QUALITY,
                str(output_ogg),
            ],
            text=True,
            capture_output=True,
            check=False,
        )
        if res2.returncode != 0:
            raise RuntimeError(f"ffmpeg loop/encode failed: {res2.stderr.strip()}")

    final_dur = probe_duration_sec(output_ogg)
    return {
        "output": str(output_ogg),
        "duration_sec": round(final_dur, 2),
        "size_bytes": output_ogg.stat().st_size,
        "seamless_crossfade": used_crossfade,
    }


def target_ogg_path(repo_root: Path, category: str) -> Path:
    if category == "boss":
        return repo_root / "assets" / "sounds" / "music_boss.ogg"
    if category == "overdrive":
        return repo_root / "assets" / "sounds" / "music_overdrive.ogg"
    raise ValueError(f"Unsupported target category '{category}' (expected 'boss' or 'overdrive').")


def parse_args(argv: Optional[list[str]] = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Generate Milly Boss & Overdrive music samples or full-length looping tracks via Lyria 3.5.",
    )
    parser.add_argument(
        "--mode",
        choices=("samples", "full"),
        default="samples",
        help="'samples' generates 30s audition MP3s (lyria-3-clip-preview); 'full' generates full tracks (lyria-3.5) as .ogg.",
    )
    parser.add_argument(
        "--category",
        choices=("all", "boss", "overdrive"),
        default="all",
        help="Category to generate in --mode samples (default: all).",
    )
    parser.add_argument(
        "--keys",
        nargs="+",
        help="Optional preset keys to restrict --mode samples (e.g. --keys dnb_melodic dnb_rock dnb_neurofunk).",
    )
    parser.add_argument(
        "--boss",
        help="Boss preset key for --mode full (e.g. industrial_metal, epic_orchestral, darksynth).",
    )
    parser.add_argument(
        "--overdrive",
        help="Overdrive preset key for --mode full (e.g. dark_synthwave, cyberpunk_dnb, industrial_metal_synth).",
    )
    parser.add_argument(
        "--samples-dir",
        default="output/music_samples",
        help="Directory for 30s audition MP3s and raw full-length MP3 backups (default: output/music_samples).",
    )
    parser.add_argument(
        "--crossfade",
        type=float,
        default=DEFAULT_CROSSFADE_SEC,
        help=f"Seamless loop crossfade duration in seconds for --mode full / --convert (default: {DEFAULT_CROSSFADE_SEC}).",
    )
    parser.add_argument(
        "--overwrite",
        action="store_true",
        help="Regenerate sample files even if they already exist in --samples-dir.",
    )
    parser.add_argument(
        "--convert",
        help="Offline mode: convert an existing MP3/WAV into a looping, loudness-matched game .ogg.",
    )
    parser.add_argument(
        "--target",
        choices=("boss", "overdrive"),
        help="Target track for --convert ('boss' -> music_boss.ogg, 'overdrive' -> music_overdrive.ogg).",
    )
    parser.add_argument(
        "--out",
        help="Optional explicit output path for --convert (overrides assets/sounds/music_<target>.ogg).",
    )
    parser.add_argument(
        "--list",
        action="store_true",
        help="List all available Boss and Overdrive music presets and exit.",
    )
    parser.add_argument(
        "--dry-run",
        action="store_true",
        help="Print planned model calls, prompts, and output paths without calling the Gemini API.",
    )
    return parser.parse_args(argv)


def main(argv: Optional[list[str]] = None) -> int:
    args = parse_args(argv)
    repo_root = Path(__file__).resolve().parent.parent

    if args.list:
        for cat in ("boss", "overdrive"):
            print(f"=== {cat.upper()} PRESETS ===")
            for p in presets_for_category(cat):
                print(f"  {p.key:24s}  {p.label}")
        return 0

    if args.convert:
        src = Path(args.convert)
        if not src.is_file():
            print(f"ERROR: Input audio file not found: {src}", file=sys.stderr)
            return 2
        if args.out:
            dest = Path(args.out)
        elif args.target:
            dest = target_ogg_path(repo_root, args.target)
        else:
            print("ERROR: --convert requires either --target boss|overdrive or --out <path>.", file=sys.stderr)
            return 2
        info = convert_to_game_ogg(src, dest, crossfade_sec=args.crossfade)
        print(
            f"Converted -> {info['output']} "
            f"({info['duration_sec']} s, {info['size_bytes']} B, seamless_loop={info['seamless_crossfade']})"
        )
        return 0

    samples_dir = Path(args.samples_dir)
    if not samples_dir.is_absolute():
        samples_dir = repo_root / samples_dir

    if args.mode == "samples":
        cats = ("boss", "overdrive") if args.category == "all" else (args.category,)
        selected: list[MusicPreset] = []
        for cat in cats:
            selected.extend(presets_for_category(cat))
        if args.keys:
            wanted = set(args.keys)
            known = {p.key for p in selected}
            unknown = sorted(wanted - known)
            if unknown:
                print(
                    f"ERROR: Unknown preset key(s) for category '{args.category}': {', '.join(unknown)}. "
                    "Run with --list to see valid keys.",
                    file=sys.stderr,
                )
                return 2
            selected = [p for p in selected if p.key in wanted]

        if args.dry_run:
            print(f"# DRY RUN — mode=samples, model={CLIP_MODEL}, out_dir={samples_dir}")
            for p in selected:
                print(f"\n[{p.filename_stem}.mp3] {p.label}")
                print(f"  Prompt: {p.clip_prompt}")
            return 0

        samples_dir.mkdir(parents=True, exist_ok=True)
        for idx, p in enumerate(selected, start=1):
            default_path = samples_dir / f"{p.filename_stem}.mp3"
            if default_path.exists() and not args.overwrite:
                print(f"[{idx}/{len(selected)}] Skipping existing {default_path.name} (pass --overwrite to regenerate)")
                continue
            print(f"[{idx}/{len(selected)}] Generating {p.label} ({CLIP_MODEL})...", flush=True)
            audio_bytes, mime = generate_audio_bytes(p.clip_prompt, model=CLIP_MODEL)
            out_path = samples_dir / f"{p.filename_stem}{extension_for_mime(mime)}"
            out_path.write_bytes(audio_bytes)
            print(f"    Saved: {out_path} ({len(audio_bytes):,} B)")

        print(f"\nAll samples ready in: {samples_dir}")
        return 0

    # --- mode == "full" ---
    jobs: list[MusicPreset] = []
    if args.boss:
        jobs.append(get_preset("boss", args.boss))
    if args.overdrive:
        jobs.append(get_preset("overdrive", args.overdrive))
    if not jobs:
        print(
            "ERROR: --mode full requires at least one of --boss <style> or --overdrive <style>. "
            "Run with --list to see preset keys.",
            file=sys.stderr,
        )
        return 2

    if args.dry_run:
        print(f"# DRY RUN — mode=full, model={FULL_MODEL}, crossfade={args.crossfade}s")
        for p in jobs:
            dest = target_ogg_path(repo_root, p.category)
            raw_backup = samples_dir / f"{p.category}_{p.key}_full_raw.mp3"
            print(f"\n[{p.category.upper()}: {p.key}] -> {dest}")
            print(f"  Raw backup: {raw_backup}")
            print(f"  Prompt: {p.full_prompt}")
        return 0

    samples_dir.mkdir(parents=True, exist_ok=True)
    for idx, p in enumerate(jobs, start=1):
        print(f"[{idx}/{len(jobs)}] Generating full-length {p.label} ({FULL_MODEL})...", flush=True)
        audio_bytes, mime = generate_audio_bytes(p.full_prompt, model=FULL_MODEL)
        raw_path = samples_dir / f"{p.category}_{p.key}_full_raw{extension_for_mime(mime)}"
        raw_path.write_bytes(audio_bytes)
        print(f"    Raw track saved: {raw_path} ({len(audio_bytes):,} B)")

        dest_ogg = target_ogg_path(repo_root, p.category)
        info = convert_to_game_ogg(raw_path, dest_ogg, crossfade_sec=args.crossfade)
        print(
            f"    Game track ready: {info['output']} "
            f"({info['duration_sec']} s, {info['size_bytes']:,} B, seamless_loop={info['seamless_crossfade']})"
        )

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
