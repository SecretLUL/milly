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

After every versioned release (major, minor, or patch), replace the auto-generated stub using `gh release edit vX.Y.Z`:

- **Language:** English.
- **Title convention:**
  - Minor & patch releases: short title (`Milly vX.Y.Z`).
  - Major releases (`vX.0.0`): longer descriptive title.
- **Required sections** (matching `v2.0.0` / `v2.0.1`):
  - Overview
  - Grouped highlights & fixes
  - Downloads table
  - Full changelog link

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
