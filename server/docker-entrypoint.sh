#!/bin/sh
set -eu

PORT="${MILLY_PORT:-27015}"
WERTE="${MILLY_WERTE:-/app/werte}"
DATEN="${MILLY_DATEN:-/app/daten}"
API_PORT="${MILLY_API_PORT:-8770}"
API_HOST="${MILLY_API_HOST:-0.0.0.0}"

set -- /app/milly_server --koop --port "$PORT" --werte "$WERTE"

if [ "${MILLY_KONTO_MODUS:-0}" = "1" ] || [ "${MILLY_KONTO_MODUS:-0}" = "true" ]; then
    set -- "$@" --daten "$DATEN" --api-port "$API_PORT" --api-host "$API_HOST"
fi

if [ "${MILLY_ALLES_FREI:-0}" = "1" ] || [ "${MILLY_ALLES_FREI:-0}" = "true" ]; then
    set -- "$@" --alles-frei
fi

if [ -f /app/update/paket/manifest.txt ]; then
    set -- "$@" --update /app/update
fi

if [ -n "${MILLY_EXTRA_ARGS:-}" ]; then
    # shellcheck disable=SC2086
    set -- "$@" $MILLY_EXTRA_ARGS
fi

exec "$@"
