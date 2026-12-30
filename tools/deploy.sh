#!/usr/bin/env bash
# Flash the TouchDeck: tools/deploy.sh [--list | --board SERIAL | --no-backup]
set -eo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
[ -f "$repo/tools/local.env" ] && source "$repo/tools/local.env"
exec "${TD_PYTHON:-python3}" -u "$repo/tools/deploy.py" "$@"
