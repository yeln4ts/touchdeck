#!/usr/bin/env bash
set -eo pipefail
repo="$(cd "$(dirname "$0")" && pwd)"
export IDF_TOOLS_PATH="$repo/idf-tools"
export PATH="$repo/build-tools/bin:$PATH"
source "$repo/esp-idf/export.sh"
cd "$repo/touchdeck-v1"
idf.py -D IDF_TARGET=esp32s3 build
