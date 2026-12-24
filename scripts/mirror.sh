#!/usr/bin/env bash
# Shows the headset's left-eye view in a window. View only: input and audio stay on the headset.
set -euo pipefail

projectRoot="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
source "$projectRoot/scripts/quest.sh" "${1:-}"

scrcpyVersion="v5.2"
scrcpyChecksum="b5a13b73dd82d39dd2816b68e28c2f1ef8944d116b29b21b7f0ffd4cda174a9d"
scrcpyDirectory="$projectRoot/.tools/scrcpy"
leftEyeOfQuest3="2064:2208:0:0"

if [ ! -x "$scrcpyDirectory/scrcpy" ]; then
    archive="$(mktemp)"
    trap 'rm -f "$archive"' EXIT
    curl -fsSL -o "$archive" "https://github.com/Genymobile/scrcpy/releases/download/$scrcpyVersion/scrcpy-linux-x86_64-$scrcpyVersion.tar.gz"
    echo "$scrcpyChecksum  $archive" | sha256sum --check --quiet
    mkdir -p "$scrcpyDirectory"
    tar -xzf "$archive" -C "$scrcpyDirectory" --strip-components=1
fi

ADB="$adbProgram" "$scrcpyDirectory/scrcpy" -s "$questSerial" --no-audio --no-control \
    --crop="$leftEyeOfQuest3" --max-size=1280 --window-title="Quest 3"
