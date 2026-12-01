#!/bin/sh
set -eu

PORT="${MILLY_PORT:-27015}"
CONFIG="${MILLY_CONFIG:-/app/config}"
DATA="${MILLY_DATA:-/app/data}"
API_PORT="${MILLY_API_PORT:-8770}"
API_HOST="${MILLY_API_HOST:-0.0.0.0}"

set -- /app/milly_server --coop --port "$PORT" --config "$CONFIG"

if [ "${MILLY_ACCOUNT_MODE:-0}" = "1" ] || [ "${MILLY_ACCOUNT_MODE:-0}" = "true" ]; then
    set -- "$@" --data "$DATA" --api-port "$API_PORT" --api-host "$API_HOST"
fi

if [ "${MILLY_UNLOCK_ALL:-0}" = "1" ] || [ "${MILLY_UNLOCK_ALL:-0}" = "true" ]; then
    set -- "$@" --unlock-all
fi

if [ -f /app/update/paket/manifest.txt ]; then
    set -- "$@" --update /app/update
fi

if [ -n "${MILLY_EXTRA_ARGS:-}" ]; then
    # shellcheck disable=SC2086
    set -- "$@" $MILLY_EXTRA_ARGS
fi

exec "$@"
