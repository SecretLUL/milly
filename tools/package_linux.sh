#!/usr/bin/env bash
# Packt ein sofort spielbares Linux-Paket (output/Milly-Linux-x86_64.tar.gz)
# ohne lokalen Spielstand, Bauten oder Einstellungen.
set -euo pipefail

WURZEL="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BIN_CLIENT="$WURZEL/build/linux-release/bin/milly"
BIN_SERVER="$WURZEL/build/linux-release/bin/milly_server"

if [[ ! -x "$BIN_CLIENT" ]]; then
    echo "FEHLER: $BIN_CLIENT fehlt. Bitte zuerst ./tools/build_linux.sh release ausführen." >&2
    exit 1
fi

AUSGABE="$WURZEL/output"
STAGING="$AUSGABE/milly-linux"
ARCHIV="${1:-$AUSGABE/Milly-Linux-x86_64.tar.gz}"

rm -rf "$STAGING"
mkdir -p "$STAGING"

cp "$BIN_CLIENT" "$STAGING/Milly"
chmod +x "$STAGING/Milly"
if [[ -x "$BIN_SERVER" ]]; then
    cp "$BIN_SERVER" "$STAGING/milly_server"
    chmod +x "$STAGING/milly_server"
fi

cp -r "$WURZEL/config" "$STAGING/config"
cp -r "$WURZEL/assets" "$STAGING/assets"
cp "$WURZEL/LICENSE" "$STAGING/LICENSE"

cat > "$STAGING/run.sh" <<'EOF'
#!/usr/bin/env bash
cd "$(dirname "${BASH_SOURCE[0]}")"
exec ./Milly "$@"
EOF
chmod +x "$STAGING/run.sh"

cat > "$STAGING/README_LINUX.txt" <<'EOF'
Milly (Linux x86_64)
====================

Start:
  ./Milly          (or ./run.sh)

Requirements:
  - GPU with OpenGL 4.3 support (Mesa / NVIDIA / AMD)
  - X11 (or XWayland on Wayland desktops)
  - Audio via PipeWire, PulseAudio, or ALSA
  - libcurl (for online accounts / server browser)

Dedicated Co-op Server (optional):
  ./milly_server --koop --port 27015

Controls (customizable in Settings):
  WASD: Move | Shift: Sprint / Hold Breath | Space: Jump & Mantle | Ctrl: Crouch / Slide
  LMB: Fire | RMB: Aim | R: Reload | V: Fire Mode | X: Underbarrel | 1/2/Wheel: Switch Weapon
  E: Armor Plate / Revive | F: Knife | G: Lethal | Q: Tactical | C: Field Upgrade | 5/6/7: Killstreaks
  B: Workbench | Tab: Scoreboard | F1: Settings | F12: Screenshot | Esc: Pause
EOF

mkdir -p "$(dirname "$ARCHIV")"
tar -C "$AUSGABE" -czf "$ARCHIV" "milly-linux"
GROESSE="$(du -h "$ARCHIV" | cut -f1)"
echo "FERTIG: $ARCHIV ($GROESSE)"
