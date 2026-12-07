#!/usr/bin/env python3
"""Unit tests for tools/generate_changelog.py (no network or API key required)."""

from __future__ import annotations

import os
from pathlib import Path
import sys
import types
import unittest
from unittest import mock

TOOLS_DIR = Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

import generate_changelog as gc  # noqa: E402


class GenerateChangelogTests(unittest.TestCase):
    def test_parse_semver_tag_and_find_previous_tag(self) -> None:
        self.assertEqual(gc.parse_semver_tag("v1.0"), (1, 0, 0))
        self.assertEqual(gc.parse_semver_tag("v3.10.2"), (3, 10, 2))
        self.assertIsNone(gc.parse_semver_tag("nightly-build"))

        tags = ["v1.0", "v2.0.0", "v3.2.0", "v3.10.0", "v3.3.0", "not-a-tag"]
        self.assertEqual(gc.find_previous_tag("v3.10.0", tags), "v3.3.0")
        self.assertEqual(gc.find_previous_tag("v3.3.0", tags), "v3.2.0")
        self.assertEqual(gc.find_previous_tag("v1.0.0", tags), None)

    def test_classify_release_kind(self) -> None:
        self.assertEqual(gc.classify_release_kind("v4.0.0"), "major")
        self.assertEqual(gc.classify_release_kind("v3.4.0"), "minor")
        self.assertEqual(gc.classify_release_kind("v3.3.1"), "patch")

    def test_extract_protocol_version_and_comments(self) -> None:
        sample = """\
// v20 (06.12.2026): Napalm Tactical Map Tablet.
// v21 (06.12.2026): FN SCAR-H (18th weapon, WEAPON_COUNT = 18).
// v22 (06.12.2026): K9 Dogs & K9 Unit killstreak
//      (Friendly K9 pack in PacketFieldKsWorld bit 4).
inline constexpr std::uint32_t NET_PROTOCOL_VERSION = 22;
"""
        self.assertEqual(gc.extract_protocol_version(sample), 22)
        comments = gc.extract_protocol_comments(sample, prev_version=20, curr_version=22)
        self.assertEqual(len(comments), 3)
        self.assertTrue(comments[0].startswith("// v21"))
        self.assertTrue(comments[1].startswith("// v22"))
        self.assertIn("Friendly K9 pack", comments[2])

    def test_is_stub_release_body(self) -> None:
        self.assertTrue(gc.is_stub_release_body(""))
        self.assertTrue(gc.is_stub_release_body("   \n"))
        self.assertTrue(
            gc.is_stub_release_body(
                "## What's Changed\n* fix stuff by @SecretLUL in #1\n\n"
                "**Full Changelog**: https://github.com/SecretLUL/milly/compare/v3.2.0...v3.3.0\n"
            )
        )
        self.assertFalse(
            gc.is_stub_release_body(
                "## Overview\n\nCurated summary.\n\n---\n\n## Downloads\n\n| Platform | Package | Notes |\n"
            )
        )
        self.assertFalse(gc.is_stub_release_body("Custom hand-written release notes."))

    def test_assemble_release_notes_strips_fences_and_duplicate_footer(self) -> None:
        raw_model_output = """\
```markdown
## Overview

Milly **v3.4.0** introduces new polish.

This release stays on **Network Protocol v22** (`NET_PROTOCOL_VERSION = 22`)—existing Windows installations update automatically on launch via the built-in self-updater, and no protocol migration is needed.

---

### Highlights
- **Feature A:** Improved responsiveness.

---

## Downloads

Hallucinated table!

**Full Changelog:** https://example.com/wrong
```
"""
        assembled = gc.assemble_release_notes(
            editorial_markdown=raw_model_output,
            tag="v3.4.0",
            prev_tag="v3.3.0",
            repo="SecretLUL/milly",
        )
        self.assertTrue(assembled.startswith("## Overview\n"))
        self.assertNotIn("```markdown", assembled)
        self.assertNotIn("Hallucinated table!", assembled)
        self.assertIn("`ghcr.io/secretlul/milly-server:v3.4.0`", assembled)
        self.assertIn("https://github.com/SecretLUL/milly/compare/v3.3.0...v3.4.0", assembled)
        self.assertEqual(assembled.count("## Downloads"), 1)

    def test_assemble_release_notes_rejects_missing_overview(self) -> None:
        with self.assertRaises(ValueError):
            gc.assemble_release_notes("Just random text", "v3.4.0", "v3.3.0", "SecretLUL/milly")

    def test_generate_editorial_uses_neon_low_effort_and_store_false(self) -> None:
        captured: dict[str, object] = {}

        class FakeInteractions:
            def create(self, **kwargs: object) -> object:
                captured.update(kwargs)
                return types.SimpleNamespace(output_text="## Overview\n\nMocked notes.")

        class FakeClient:
            def __init__(self) -> None:
                self.interactions = FakeInteractions()

        fake_genai_mod = types.ModuleType("google.genai")
        fake_genai_mod.Client = FakeClient  # type: ignore[attr-defined]
        fake_google_pkg = types.ModuleType("google")
        fake_google_pkg.genai = fake_genai_mod  # type: ignore[attr-defined]

        with mock.patch.dict(os.environ, {"GEMINI_API_KEY": "test-dummy-key"}, clear=False):
            with mock.patch.dict(sys.modules, {"google": fake_google_pkg, "google.genai": fake_genai_mod}):
                result = gc.generate_editorial_with_gemini(
                    prompt="Test prompt",
                    model=gc.DEFAULT_MODEL,
                    thinking_level=gc.DEFAULT_THINKING_LEVEL,
                    max_output_tokens=2048,
                )

        self.assertEqual(result, "## Overview\n\nMocked notes.")
        self.assertEqual(captured["model"], "gemini-4-neon")
        self.assertEqual(captured["store"], False)
        self.assertEqual(
            captured["generation_config"],
            {"max_output_tokens": 2048, "thinking_level": "low"},
        )
        self.assertEqual(captured["system_instruction"], gc.SYSTEM_INSTRUCTION)

    def test_collect_release_context_against_real_v3_3_0_tag(self) -> None:
        repo_root = Path(__file__).resolve().parent.parent
        ctx = gc.collect_release_context(
            repo_root=repo_root,
            tag="v3.3.0",
            prev_tag=None,
            target_ref=None,
            repo="SecretLUL/milly",
        )
        self.assertEqual(ctx.prev_tag, "v3.2.0")
        self.assertEqual(ctx.release_kind, "minor")
        self.assertEqual(ctx.protocol_previous, 20)
        self.assertEqual(ctx.protocol_current, 22)
        self.assertIn("SCAR-H", ctx.commits_text)
        self.assertTrue(any("v22" in line for line in ctx.protocol_notes))


if __name__ == "__main__":
    unittest.main()
