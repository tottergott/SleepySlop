#!/bin/bash
# Builds the ESP32-S3 firmware and generates the ESP Web Tools web-flasher bundle.
#   tools/release.sh            (needs ESP-IDF 5.5: . ~/esp/esp-idf/export.sh)
set -e
cd "$(dirname "$0")/.."
source ~/esp/esp-idf/export.sh >/dev/null 2>&1 || true
export KEYPET_PUBLIC=1
idf.py -C firmware -B firmware/build-release build
python3 tools/gen_manifest.py firmware/build-release web-flasher
