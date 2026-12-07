# Milly – Release & Deployment Workflow

Read this file only when deploying the Linux server, cutting a versioned GitHub release, or updating the landing page.

## 1. Automated NAS Linux Server Deployment

- `tools\build.bat release` automatically deploys the Linux server only when all three checks pass:
  1. Owner's SSH configuration is present.
  2. Current branch is `main`.
  3. Protocol version matches.
- Deployment is automatically skipped on feature branches and contributor machines.
- Never commit `tools/nas_local.psd1` or private keys (`*.pem`, `*.key`, `*.pfx`, `*.p12`, `.env`). *(Note: `client/update_key.h` contains only the public key.)*

## 2. Versioned GitHub Releases (`vX.Y.Z`)

Full friend/GitHub releases run **only on the owner's PC**:

1. Ensure `main` is clean, up to date, and passes `tools/checks.ps1` (run ASan only when explicitly requested).
2. Close any running `Milly.exe` (otherwise exit code `3`).
3. Run:
   ```bat
   release.bat --version vX.Y.Z
   ```

## 3. Curated GitHub Release Notes (Every Release)

When a versioned release (`vX.Y.Z`) is published, `.github/workflows/release-assets.yml` runs the `release-notes` job automatically using the `GEMINI_API_KEY` repository secret and `tools/generate_changelog.py` (`gemini-4-neon`, `thinking_level="low"`, `store=False`):

- **Automatic replacement of stubs:** Replaces GitHub's `--generate-notes` stub with Milly's curated English release notes and deterministically appends the Downloads table and `Full Changelog` compare link.
- **Overwrite protection & fallback:** Already-curated notes are preserved on workflow re-runs unless `regenerate_notes=true` is selected in `workflow_dispatch`. If `GEMINI_API_KEY` is missing or the API fails, asset uploads still succeed and GitHub's fallback notes remain intact.
- **Manual polish / local preview:**
  - Preview collected git context locally without an API call: `python tools/generate_changelog.py --tag vX.Y.Z --dry-run`
  - Manually edit at any time with `gh release edit vX.Y.Z` (e.g. to set a descriptive title on major `vX.0.0` releases).
- **Style & required sections** (matching `v3.1.1` / `v3.3.0`):
  - **Language:** English.
  - **Title convention:** Short title (`Milly vX.Y.Z`) for minor/patch releases; longer descriptive title for major releases (`vX.0.0`).
  - **Required sections:** Overview (including `NET_PROTOCOL_VERSION` status), grouped highlights & fixes, Downloads table, and Full Changelog link.

## 4. Major Releases Only (`vX.0.0`): Website Changelog & Deploy

For every major release (`vX.0.0`), update both landing pages before deploying:

1. Add a curated **3-column changelog card** to `docs/index.html`:
   - Container: `<article class="changelog-entry" data-version="vX.0.0">`
   - Content: 3 `.changelog-group` cards matching `v1.0` / `v2.0.0`
   - Keep mutable counts off the landing page.
2. Bump `?v=` cache-busters on changed assets.
3. Deploy the website via:
   ```powershell
   tools\nas_web_deploy.ps1
   ```
