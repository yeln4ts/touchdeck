#!/usr/bin/env bash
# Build the TouchDeck firmware in firmware/build.
# ESP-IDF 5.5 lives outside the repository; tools/local.env (not committed) says where:
#   TD_IDF=/path/to/esp-idf  TD_IDF_TOOLS=/path/to/idf-tools  [TD_EXTRA_PATH=/dir/with/cmake]
set -eo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
[ -f "$repo/tools/local.env" ] && source "$repo/tools/local.env"
: "${TD_IDF:?Set TD_IDF (path to esp-idf) in tools/local.env}"
export IDF_TOOLS_PATH="${TD_IDF_TOOLS:-$HOME/.espressif}"
[ -n "$TD_EXTRA_PATH" ] && export PATH="$TD_EXTRA_PATH:$PATH"
source "$TD_IDF/export.sh" >/dev/null
cd "$repo/firmware"
idf.py -D IDF_TARGET=esp32s3 build
