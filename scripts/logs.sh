#!/usr/bin/env bash
# Follows the mod's log lines and crashes. With --pull, copies the log files instead.
set -euo pipefail

projectRoot="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
source "$projectRoot/scripts/quest.sh" "${1:-}"

modDataDirectory="/sdcard/ModData/com.beatgames.beatsaber"

if [ "${2:-}" = "--pull" ]; then
    outputDirectory="$projectRoot/logs/$(date +%Y%m%d-%H%M%S)"
    mkdir -p "$outputDirectory"
    questAdb pull "$modDataDirectory/logs2" "$outputDirectory/" || echo "No log folder on the headset yet."
    questAdb logcat -d -v threadtime >"$outputDirectory/logcat.txt"
    echo "Saved to $outputDirectory"
    exit 0
fi

questAdb logcat -v time | grep --line-buffered -i -E 'autochart|songcore|bsml|scotland2|modloader|onnxruntime|AndroidRuntime|F DEBUG|F/DEBUG|libc +: Fatal'
