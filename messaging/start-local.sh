#!/usr/bin/env sh
set -eu
ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
cd "$ROOT"
: "${MZ_INVITE_CODE:?Définis MZ_INVITE_CODE avec un code d'invitation avant de lancer le relais}"
export MZ_MESSAGES_DB="${MZ_MESSAGES_DB:-$ROOT/messaging/messages.sqlite3}"
exec python -m uvicorn messaging.server.app:app --host 127.0.0.1 --port "${MZ_MESSAGES_PORT:-8765}"
