#!/usr/bin/env python3
"""Generate curated English GitHub release notes for Milly using the Gemini API.

Uses the current `google-genai` SDK (>= 3.5.0) Interactions API with
`gemini-4-neon` (thinking_level="low") by default. Deterministic release facts
(git history, protocol version, Downloads table, and Full Changelog compare
link) are assembled directly from git so package names, URLs, and versions are
never hallucinated.

Examples:
    # Preview collected context without calling the Gemini API
    python tools/generate_changelog.py --tag v3.4.0 --dry-run

    # Generate notes for an existing tag using GEMINI_API_KEY
    python tools/generate_changelog.py --tag v3.4.0 --out output/release_notes.md

    # Check on stdin whether an existing release body is still a GitHub stub
    gh release view v3.4.0 --json body --jq '.body' | python tools/generate_changelog.py --check-stub
"""

from __future__ import annotations

import argparse
from dataclasses import dataclass
import os
from pathlib import Path
import re
import subprocess
import sys
from typing import Iterable, Optional

DEFAULT_MODEL = "gemini-4-neon"
DEFAULT_THINKING_LEVEL = "low"
DEFAULT_REPO = "SecretLUL/milly"
DEFAULT_MAX_OUTPUT_TOKENS = 4096

MAX_COMMITS_CHARS = 36_000
MAX_DIFFSTAT_LINES = 200
MAX_CONFIG_DIFF_CHARS = 10_000

SEMVER_TAG_RE = re.compile(r"^v?(\d+)\.(\d+)(?:\.(\d+))?$")
PROTOCOL_VERSION_RE = re.compile(r"NET_PROTOCOL_VERSION\s*=\s*(\d+)")
PROTOCOL_COMMENT_RE = re.compile(r"^\s*//\s*v(\d+)\b.*$")

SYSTEM_INSTRUCTION = """\
You write curated English GitHub release notes for Milly, a native C++20 \
first-person PvE/PvP wave shooter (Windows & Linux client + dedicated server).

Follow Milly's exact release note structure and tone:
1. Language: clear, punchy, player-facing English (never German).
2. Structure:
   - Start immediately with `## Overview` (no top-level `#` title).
   - Paragraph 1: Concise summary of the release's headline changes.
   - Paragraph 2: Network protocol & update paragraph using the EXACT protocol \
facts provided in the prompt:
     * If protocol version changed (vOLD -> vNEW): state that this release \
bumps the **Network Protocol to vNEW** (`NET_PROTOCOL_VERSION = NEW`), briefly \
explain why based on the git context, note that existing Windows installations \
update automatically on launch via the built-in self-updater, and note that \
dedicated servers must update to **<tag>** (`protocol vNEW`).
     * If protocol version did NOT change: state that this release stays on \
**Network Protocol vNEW** (`NET_PROTOCOL_VERSION = NEW`)—existing Windows \
installations update automatically on launch via the built-in self-updater, \
and no protocol migration is needed.
   - Horizontal rule `---`
   - Grouped `### <Theme Title>` sections (e.g., new weapons, gameplay/balance, \
UI/menus, fixes, localization) with concise bullet points formatted as \
`- **Short Label:** Clear explanation.`
3. Accuracy & discipline:
   - Use ONLY facts present in the provided commits, protocol notes, file \
summary, and config diffs. NEVER invent numbers, weapon counts, unlock levels, \
or features that are not in the input.
   - Keep patch releases concise and focused; give minor/major releases well-\
organized thematic sections.
   - Skip internal-only CI/refactor churn unless it affects players or \
self-hosters; briefly fold minor test/cleanup commits if relevant.
   - Do NOT include a `## Downloads` section, a download table, or a \
`**Full Changelog:**` line—those are appended automatically after your output.
   - Output raw Markdown only (no outer ```markdown code fence).
"""


@dataclass(frozen=True)
class ReleaseContext:
    tag: str
    prev_tag: Optional[str]
    target_ref: str
    release_kind: str
    repo: str
    protocol_current: Optional[int]
    protocol_previous: Optional[int]
    protocol_notes: list[str]
    commits_text: str
    diffstat_text: str
    config_diff_text: str


def parse_semver_tag(tag: str) -> Optional[tuple[int, int, int]]:
    """Parse tags like 'v3.3.0', 'v1.0', or '3.1.1' into a 3-tuple."""
    match = SEMVER_TAG_RE.match(tag.strip())
    if not match:
        return None
    major = int(match.group(1))
    minor = int(match.group(2))
    patch = int(match.group(3)) if match.group(3) is not None else 0
    return (major, minor, patch)


def classify_release_kind(tag: str) -> str:
    parsed = parse_semver_tag(tag)
    if parsed is None:
        return "release"
    _, minor, patch = parsed
    if minor == 0 and patch == 0:
        return "major"
    if patch == 0:
        return "minor"
    return "patch"


def find_previous_tag(target_tag: str, all_tags: Iterable[str]) -> Optional[str]:
    """Return the highest semantic-version tag strictly lower than target_tag."""
    target_ver = parse_semver_tag(target_tag)
    candidates: list[tuple[tuple[int, int, int], str]] = []
    for raw in all_tags:
        tag = raw.strip()
        if not tag or tag == target_tag:
            continue
        ver = parse_semver_tag(tag)
        if ver is None:
            continue
        if target_ver is not None and ver >= target_ver:
            continue
        candidates.append((ver, tag))
    if not candidates:
        return None
    candidates.sort(key=lambda item: item[0])
    return candidates[-1][1]


def extract_protocol_version(net_h_text: str) -> Optional[int]:
    match = PROTOCOL_VERSION_RE.search(net_h_text)
    return int(match.group(1)) if match else None


def extract_protocol_comments(
    net_h_text: str,
    prev_version: Optional[int],
    curr_version: Optional[int],
) -> list[str]:
    """Extract `// vN` protocol comments relevant to this release."""
    if curr_version is None:
        return []
    min_ver = (prev_version + 1) if (prev_version is not None and curr_version > prev_version) else curr_version
    lines = net_h_text.splitlines()
    collected: list[str] = []
    in_relevant_block = False
    for line in lines:
        if "NET_PROTOCOL_VERSION" in line:
            break
        m = PROTOCOL_COMMENT_RE.match(line)
        if m:
            ver = int(m.group(1))
            in_relevant_block = min_ver <= ver <= curr_version
            if in_relevant_block:
                collected.append(line.strip())
        elif in_relevant_block and line.lstrip().startswith("//"):
            collected.append(line.strip())
        else:
            in_relevant_block = False
    return collected


def is_stub_release_body(body: str) -> bool:
    """Return True if a GitHub release body is empty or GitHub's auto-generated stub.

    Returns False for curated release notes so manual edits are never clobbered
    unless regeneration is explicitly forced.
    """
    stripped = body.strip()
    if not stripped:
        return True
    has_overview = bool(re.search(r"(?m)^##\s+Overview\b", stripped))
    has_downloads = bool(re.search(r"(?m)^##\s+Downloads\b", stripped))
    if has_overview and has_downloads:
        return False
    if "## What's Changed" in stripped:
        return True
    if stripped.startswith("**Full Changelog**:"):
        return True
    return False


def strip_code_fences(text: str) -> str:
    """Strip accidental outer ```markdown ... ``` fences around generated notes."""
    cleaned = text.strip()
    fence_match = re.match(r"^```(?:markdown|md)?\s*\n(.*?)\n```\s*$", cleaned, re.DOTALL | re.IGNORECASE)
    if fence_match:
        return fence_match.group(1).strip()
    return cleaned


def sanitize_editorial_markdown(raw_text: str) -> str:
    """Clean Gemini output and strip any duplicate Downloads/Changelog footer."""
    text = strip_code_fences(raw_text).replace("\r\n", "\n").strip()

    # Remove any accidental Downloads section or Full Changelog footer added by the model.
    footer_re = re.compile(
        r"(?:\n---\s*)?\n##\s+Downloads\b.*$",
        re.DOTALL | re.IGNORECASE,
    )
    text = footer_re.sub("", text).rstrip()
    text = re.sub(
        r"\n+\*\*Full Changelog:?\*\*:?\s*https?://\S+\s*$",
        "",
        text,
        flags=re.IGNORECASE,
    ).rstrip()
    text = re.sub(r"\n+---\s*$", "", text).rstrip()
    return text


def build_downloads_footer(tag: str, prev_tag: Optional[str], repo: str) -> str:
    """Build Milly's deterministic Downloads table and Full Changelog compare link."""
    repo_clean = repo.strip().strip("/")
    # Docker workflow publishes `ghcr.io/<owner>/milly-server:<tag>`
    owner = repo_clean.split("/", 1)[0].lower() if "/" in repo_clean else "secretlul"
    docker_image = f"ghcr.io/{owner}/milly-server:{tag}"

    lines = [
        "---",
        "",
        "## Downloads",
        "",
        "| Platform | Package | Notes |",
        "|---|---|---|",
        "| **Windows 10/11 (x64)** | **`Milly_Setup.exe`** | Signed auto-updater, runtime DLLs included, no admin rights needed *(SmartScreen: More info → Run anyway)* |",
        "| **Linux (x86_64)** | **`Milly-Linux-x86_64.tar.gz`** | Built and attached automatically by GitHub Actions (`./Milly` or `./run.sh`; requires OpenGL 4.3, X11/XWayland & `libcurl`) |",
        f"| **Dedicated Server (Docker)** | `{docker_image}` | Also tagged `:latest` · See [docs/SELF_HOSTING.md](https://github.com/{repo_clean}/blob/main/docs/SELF_HOSTING.md) |",
    ]
    if prev_tag:
        lines.extend([
            "",
            f"**Full Changelog:** https://github.com/{repo_clean}/compare/{prev_tag}...{tag}",
        ])
    return "\n".join(lines) + "\n"


def assemble_release_notes(
    editorial_markdown: str,
    tag: str,
    prev_tag: Optional[str],
    repo: str,
) -> str:
    editorial = sanitize_editorial_markdown(editorial_markdown)
    if not editorial:
        raise ValueError("Model returned empty release notes.")
    if not re.search(r"(?m)^##\s+Overview\b", editorial):
        raise ValueError("Generated release notes are missing the required '## Overview' section.")
    footer = build_downloads_footer(tag=tag, prev_tag=prev_tag, repo=repo)
    return f"{editorial}\n\n{footer}"


def truncate_text(text: str, max_chars: int, label: str) -> str:
    if len(text) <= max_chars:
        return text
    return text[:max_chars].rstrip() + f"\n\n[... {label} truncated to {max_chars} chars ...]"


def run_git(args: list[str], cwd: Path, check: bool = True) -> subprocess.CompletedProcess[str]:
    result = subprocess.run(
        ["git", *args],
        cwd=str(cwd),
        text=True,
        encoding="utf-8",
        errors="replace",
        capture_output=True,
        check=False,
    )
    if check and result.returncode != 0:
        raise RuntimeError(f"git {' '.join(args)} failed (exit {result.returncode}): {result.stderr.strip()}")
    return result


def git_ref_exists(ref: str, cwd: Path) -> bool:
    return run_git(["rev-parse", "--verify", "--quiet", f"{ref}^{{commit}}"], cwd=cwd, check=False).returncode == 0


def git_show_file(ref: str, path: str, cwd: Path) -> Optional[str]:
    res = run_git(["show", f"{ref}:{path}"], cwd=cwd, check=False)
    return res.stdout if res.returncode == 0 else None


def collect_release_context(
    repo_root: Path,
    tag: str,
    prev_tag: Optional[str],
    target_ref: Optional[str],
    repo: str,
) -> ReleaseContext:
    resolved_ref = target_ref
    if not resolved_ref:
        resolved_ref = tag if git_ref_exists(tag, repo_root) else "HEAD"
    elif not git_ref_exists(resolved_ref, repo_root):
        raise RuntimeError(f"Git ref '{resolved_ref}' does not exist in {repo_root}.")

    resolved_prev = prev_tag
    if resolved_prev is None:
        tags_out = run_git(["tag", "--list", "v*"], cwd=repo_root).stdout.splitlines()
        resolved_prev = find_previous_tag(tag, tags_out)
    elif resolved_prev and not git_ref_exists(resolved_prev, repo_root):
        raise RuntimeError(f"Previous tag '{resolved_prev}' does not exist in {repo_root}.")

    commit_range = f"{resolved_prev}..{resolved_ref}" if resolved_prev else resolved_ref

    log_format = "=== %h | %s ===%n%b"
    commits_out = run_git(
        ["log", "--no-merges", f"--format={log_format}", commit_range],
        cwd=repo_root,
    ).stdout.strip()
    if not commits_out:
        commits_out = run_git(
            ["log", f"--format={log_format}", commit_range],
            cwd=repo_root,
        ).stdout.strip()
    commits_text = truncate_text(commits_out or "(No commits found in range.)", MAX_COMMITS_CHARS, "commit log")

    if resolved_prev:
        diffstat_lines = run_git(
            ["diff", "--stat", resolved_prev, resolved_ref],
            cwd=repo_root,
        ).stdout.splitlines()
        if len(diffstat_lines) > MAX_DIFFSTAT_LINES:
            head = diffstat_lines[: MAX_DIFFSTAT_LINES - 2]
            tail = diffstat_lines[-1:]
            diffstat_text = "\n".join(head + [f"... ({len(diffstat_lines) - MAX_DIFFSTAT_LINES + 1} more files) ..."] + tail)
        else:
            diffstat_text = "\n".join(diffstat_lines)

        config_diff_raw = run_git(
            ["diff", "--unified=1", resolved_prev, resolved_ref, "--", "config/"],
            cwd=repo_root,
        ).stdout.strip()
        config_diff_text = truncate_text(config_diff_raw, MAX_CONFIG_DIFF_CHARS, "config diff")
    else:
        diffstat_text = "(Initial release — no previous tag diff.)"
        config_diff_text = ""

    curr_net_h = git_show_file(resolved_ref, "core/net.h", repo_root) or ""
    prev_net_h = git_show_file(resolved_prev, "core/net.h", repo_root) if resolved_prev else ""
    protocol_current = extract_protocol_version(curr_net_h)
    protocol_previous = extract_protocol_version(prev_net_h or "")
    protocol_notes = extract_protocol_comments(curr_net_h, protocol_previous, protocol_current)

    return ReleaseContext(
        tag=tag,
        prev_tag=resolved_prev,
        target_ref=resolved_ref,
        release_kind=classify_release_kind(tag),
        repo=repo,
        protocol_current=protocol_current,
        protocol_previous=protocol_previous,
        protocol_notes=protocol_notes,
        commits_text=commits_text,
        diffstat_text=diffstat_text.strip() or "(No file diff.)",
        config_diff_text=config_diff_text,
    )


def build_user_prompt(ctx: ReleaseContext) -> str:
    if ctx.protocol_current is not None and ctx.protocol_previous is not None:
        if ctx.protocol_current != ctx.protocol_previous:
            proto_summary = f"CHANGED from v{ctx.protocol_previous} to v{ctx.protocol_current} (dedicated servers MUST update)"
        else:
            proto_summary = f"UNCHANGED at v{ctx.protocol_current} (no protocol migration needed)"
    elif ctx.protocol_current is not None:
        proto_summary = f"v{ctx.protocol_current}"
    else:
        proto_summary = "Unknown"

    parts = [
        f"Generate GitHub release notes for **Milly {ctx.tag}**.",
        "",
        "## Release Metadata",
        f"- Tag: `{ctx.tag}`",
        f"- Previous tag: `{ctx.prev_tag or 'none'}`",
        f"- Release type: `{ctx.release_kind}`",
        f"- Network protocol (`NET_PROTOCOL_VERSION` in `core/net.h`): {proto_summary}",
    ]
    if ctx.protocol_notes:
        parts.extend([
            "",
            "## Protocol Comments from `core/net.h`",
            "```cpp",
            *ctx.protocol_notes,
            "```",
        ])

    parts.extend([
        "",
        "## Commits in This Release",
        ctx.commits_text,
        "",
        "## Changed Files Summary (`git diff --stat`)",
        "```",
        ctx.diffstat_text,
        "```",
    ])

    if ctx.config_diff_text:
        parts.extend([
            "",
            "## Gameplay Config Diff (`config/`)",
            "```diff",
            ctx.config_diff_text,
            "```",
        ])

    parts.extend([
        "",
        "Write ONLY the Markdown body from `## Overview` through the last feature/fix section.",
        "Do NOT include `## Downloads` or `**Full Changelog:**`.",
    ])
    return "\n".join(parts)


def generate_editorial_with_gemini(
    prompt: str,
    model: str,
    thinking_level: str,
    max_output_tokens: int,
) -> str:
    if not (os.environ.get("GEMINI_API_KEY") or os.environ.get("GOOGLE_API_KEY")):
        raise RuntimeError(
            "Neither GEMINI_API_KEY nor GOOGLE_API_KEY is set in the environment."
        )

    try:
        from google import genai
    except ImportError as exc:
        raise RuntimeError(
            "The 'google-genai' package (>= 3.5.0) is required. Install it with: pip install -U 'google-genai>=3.5.0'"
        ) from exc

    client = genai.Client()
    generation_config: dict[str, object] = {
        "max_output_tokens": max_output_tokens,
    }
    if thinking_level:
        generation_config["thinking_level"] = thinking_level

    interaction = client.interactions.create(
        model=model,
        system_instruction=SYSTEM_INSTRUCTION,
        input=prompt,
        store=False,
        generation_config=generation_config,
    )
    text = interaction.output_text
    if not text or not text.strip():
        raise RuntimeError(f"Gemini model '{model}' returned empty output_text.")
    return text


def parse_args(argv: Optional[list[str]] = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Generate curated GitHub release notes for Milly with Gemini.",
    )
    parser.add_argument("--tag", help="Target release tag (e.g. v3.4.0).")
    parser.add_argument("--prev-tag", help="Override previous release tag (auto-detected by default).")
    parser.add_argument("--ref", help="Git ref to inspect (defaults to --tag if it exists, else HEAD).")
    parser.add_argument(
        "--repo",
        default=os.environ.get("GITHUB_REPOSITORY") or DEFAULT_REPO,
        help=f"GitHub owner/repo (default: {DEFAULT_REPO}).",
    )
    parser.add_argument(
        "--model",
        default=os.environ.get("GEMINI_CHANGELOG_MODEL") or DEFAULT_MODEL,
        help=f"Gemini model ID (default: {DEFAULT_MODEL}).",
    )
    parser.add_argument(
        "--thinking-level",
        default=os.environ.get("GEMINI_CHANGELOG_THINKING_LEVEL") or DEFAULT_THINKING_LEVEL,
        help=f"Gemini thinking_level (default: {DEFAULT_THINKING_LEVEL}).",
    )
    parser.add_argument(
        "--max-output-tokens",
        type=int,
        default=DEFAULT_MAX_OUTPUT_TOKENS,
        help=f"Max output tokens (default: {DEFAULT_MAX_OUTPUT_TOKENS}).",
    )
    parser.add_argument("--out", help="Write generated Markdown to this file instead of stdout.")
    parser.add_argument(
        "--dry-run",
        action="store_true",
        help="Collect git context and print the prompt & deterministic footer without calling Gemini.",
    )
    parser.add_argument(
        "--check-stub",
        action="store_true",
        help="Read an existing release body from stdin; exit 0 if it is empty/auto-generated stub, exit 1 if curated.",
    )
    return parser.parse_args(argv)


def main(argv: Optional[list[str]] = None) -> int:
    args = parse_args(argv)

    if args.check_stub:
        body = sys.stdin.read()
        return 0 if is_stub_release_body(body) else 1

    if not args.tag:
        print("ERROR: --tag is required (e.g. --tag v3.4.0).", file=sys.stderr)
        return 2

    repo_root = Path(__file__).resolve().parent.parent
    ctx = collect_release_context(
        repo_root=repo_root,
        tag=args.tag.strip(),
        prev_tag=args.prev_tag.strip() if args.prev_tag else None,
        target_ref=args.ref.strip() if args.ref else None,
        repo=args.repo,
    )
    prompt = build_user_prompt(ctx)

    if args.dry_run:
        footer = build_downloads_footer(ctx.tag, ctx.prev_tag, ctx.repo)
        preview = (
            f"# DRY RUN — model={args.model}, thinking_level={args.thinking_level}, store=False\n"
            f"# tag={ctx.tag}, prev_tag={ctx.prev_tag}, ref={ctx.target_ref}, "
            f"protocol={ctx.protocol_previous}->{ctx.protocol_current}\n\n"
            f"{prompt}\n\n"
            f"=== DETERMINISTIC FOOTER ===\n"
            f"{footer}"
        )
        if args.out:
            Path(args.out).write_text(preview, encoding="utf-8")
        else:
            sys.stdout.reconfigure(encoding="utf-8", errors="replace")
            print(preview)
        return 0

    editorial = generate_editorial_with_gemini(
        prompt=prompt,
        model=args.model,
        thinking_level=args.thinking_level,
        max_output_tokens=args.max_output_tokens,
    )
    final_notes = assemble_release_notes(
        editorial_markdown=editorial,
        tag=ctx.tag,
        prev_tag=ctx.prev_tag,
        repo=ctx.repo,
    )

    if args.out:
        out_path = Path(args.out)
        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_text(final_notes, encoding="utf-8")
    else:
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
        print(final_notes, end="")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
