#!/usr/bin/env bash
# Generates levels for the same song and seed with the Linux build and with autochart-engine.dll, and tells how close they are.
# usage: compare-with-linux.sh <Ogg Vorbis song>...
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/../.."
workDirectory=build/pc/compare
rm -rf "$workDirectory"
mkdir -p "$workDirectory"

# compareLevel <number> <song> <difficulty>
compareLevel() {
    local name="$1-$3" song="$workDirectory/$1.egg"
    cp "$2" "$song"
    ./build/host/autochart_cli generate --song "$song" --difficulty "$3" --seed 7 --cover assets/cover.png \
        --out "$workDirectory/linux-$name" >/dev/null 2>&1
    cat >"$workDirectory/request.json" <<JSON
{"song": "$song", "levelFolder": "$workDirectory/windows-$name", "modelFolder": "models/beat-saber",
 "temporaryFolder": "$workDirectory/tmp", "defaultCover": "assets/cover.png", "difficulty": "$3", "seed": 7}
JSON
    ./pc/scripts/wine.sh build/pc/native/run_job.exe generate "$workDirectory/request.json" 2>/dev/null
    python3 -I pc/scripts/compare_levels.py "$workDirectory/linux-$name" "$workDirectory/windows-$name"
}

number=0
for song in "$@"; do
    number=$((number + 1))
    compareLevel "$number" "$song" Hard
    compareLevel "$number" "$song" ExpertPlus
done
