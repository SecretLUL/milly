#!/usr/bin/env python3
"""Unit tests for tools/generate_music.py (no network or API key required)."""

from __future__ import annotations

import base64
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import types
import unittest
from unittest import mock

TOOLS_DIR = Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

import generate_music as gm  # noqa: E402


class GenerateMusicTests(unittest.TestCase):
    def test_all_presets_registered_and_instrumental(self) -> None:
        boss = gm.presets_for_category("boss")
        overdrive = gm.presets_for_category("overdrive")
        self.assertEqual(len(boss), 3)
        self.assertEqual(len(overdrive), 6)
        self.assertEqual(
            {p.key for p in overdrive} >= {"dnb_melodic", "dnb_rock", "dnb_neurofunk"},
            True,
        )
        for p in boss + overdrive:
            self.assertIn("no vocals", p.clip_prompt.lower())
            self.assertIn("no vocals", p.full_prompt.lower())

    def test_get_preset_invalid_raises(self) -> None:
        with self.assertRaises(ValueError):
            gm.get_preset("boss", "polka")

    def test_seamless_loop_filter_logic(self) -> None:
        graph_long, used_long = gm.build_seamless_loop_filter(duration_sec=120.0, crossfade_sec=2.5)
        self.assertTrue(used_long)
        self.assertIn("acrossfade=d=2.5000", graph_long)
        self.assertIn("loudnorm=I=-16.5", graph_long)

        graph_short, used_short = gm.build_seamless_loop_filter(duration_sec=4.0, crossfade_sec=2.5)
        self.assertFalse(used_short)
        self.assertNotIn("acrossfade", graph_short)

    def test_generate_audio_bytes_uses_lyria_and_store_false(self) -> None:
        captured: dict[str, object] = {}
        payload = b"ID3-fake-mp3-payload"

        class FakeInteractions:
            def create(self, **kwargs: object) -> object:
                captured.update(kwargs)
                return types.SimpleNamespace(
                    status="completed",
                    output_audio=types.SimpleNamespace(
                        data=base64.b64encode(payload).decode("ascii"),
                        mime_type="audio/mpeg",
                    ),
                )

        class FakeClient:
            def __init__(self, **kwargs: object) -> None:
                captured["client_kwargs"] = kwargs
                self.interactions = FakeInteractions()

        fake_genai_mod = types.ModuleType("google.genai")
        fake_genai_mod.Client = FakeClient  # type: ignore[attr-defined]
        fake_google_pkg = types.ModuleType("google")
        fake_google_pkg.genai = fake_genai_mod  # type: ignore[attr-defined]

        with mock.patch.dict(os.environ, {"GEMINI_API_KEY": "test-dummy-key"}, clear=False):
            with mock.patch.dict(sys.modules, {"google": fake_google_pkg, "google.genai": fake_genai_mod}):
                raw, mime = gm.generate_audio_bytes("Test prompt", model=gm.FULL_MODEL)

        self.assertEqual(raw, payload)
        self.assertEqual(mime, "audio/mpeg")
        self.assertEqual(captured["client_kwargs"], {"http_options": {"api_version": "v1beta"}})
        self.assertEqual(captured["model"], "lyria-3.5")
        self.assertEqual(captured["store"], False)

    def test_generate_audio_bytes_retries_on_recitation(self) -> None:
        prompts_seen: list[str] = []
        payload = b"ID3-retry-ok"

        class FakeInteractions:
            def create(self, **kwargs: object) -> object:
                prompts_seen.append(str(kwargs["input"]))
                if len(prompts_seen) == 1:
                    raise RuntimeError("Request blocked due to copyright/recitation content.")
                return types.SimpleNamespace(
                    status="completed",
                    output_audio=types.SimpleNamespace(
                        data=base64.b64encode(payload).decode("ascii"),
                        mime_type="audio/mpeg",
                    ),
                )

        class FakeClient:
            def __init__(self, **kwargs: object) -> None:
                self.interactions = FakeInteractions()

        fake_genai_mod = types.ModuleType("google.genai")
        fake_genai_mod.Client = FakeClient  # type: ignore[attr-defined]
        fake_google_pkg = types.ModuleType("google")
        fake_google_pkg.genai = fake_genai_mod  # type: ignore[attr-defined]

        with mock.patch.dict(os.environ, {"GEMINI_API_KEY": "test-dummy-key"}, clear=False):
            with mock.patch.dict(sys.modules, {"google": fake_google_pkg, "google.genai": fake_genai_mod}):
                raw, _ = gm.generate_audio_bytes("Test prompt", model=gm.CLIP_MODEL, max_attempts=3)

        self.assertEqual(raw, payload)
        self.assertEqual(len(prompts_seen), 2)
        self.assertNotEqual(prompts_seen[0], prompts_seen[1])

    @unittest.skipUnless(shutil.which("ffmpeg") and shutil.which("ffprobe"), "ffmpeg/ffprobe required")
    def test_convert_to_game_ogg_produces_48khz_stereo_vorbis(self) -> None:
        with tempfile.TemporaryDirectory(prefix="milly_music_test_") as tmpdir:
            src_wav = Path(tmpdir) / "synthetic.wav"
            out_ogg = Path(tmpdir) / "music_test.ogg"
            # Generate 8 seconds of stereo sine tone with 0.3s silence on both ends
            subprocess.run(
                [
                    "ffmpeg",
                    "-y",
                    "-v",
                    "error",
                    "-f",
                    "lavfi",
                    "-i",
                    "sine=frequency=220:sample_rate=44100:duration=8",
                    "-af",
                    "adelay=300|300,apad=pad_dur=0.3",
                    "-ac",
                    "2",
                    str(src_wav),
                ],
                check=True,
            )
            info = gm.convert_to_game_ogg(src_wav, out_ogg, crossfade_sec=1.5)
            self.assertTrue(out_ogg.is_file())
            self.assertTrue(info["seamless_crossfade"])
            # Trimmed ~8s minus 1.5s crossfade -> ~6.5s
            self.assertGreater(float(info["duration_sec"]), 5.0)
            self.assertLess(float(info["duration_sec"]), 7.5)

            probe = subprocess.run(
                [
                    "ffprobe",
                    "-v",
                    "error",
                    "-show_entries",
                    "stream=codec_name,sample_rate,channels",
                    "-of",
                    "default=noprint_wrappers=1",
                    str(out_ogg),
                ],
                text=True,
                capture_output=True,
                check=True,
            ).stdout
            self.assertIn("codec_name=vorbis", probe)
            self.assertIn("sample_rate=48000", probe)
            self.assertIn("channels=2", probe)


if __name__ == "__main__":
    unittest.main()
