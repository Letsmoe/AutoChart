#!/usr/bin/env bash
# Tests autochart-engine.dll with Proton's Wine. Needs ffmpeg for the songs.
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/../.."
songDirectory=build/pc/test-songs
mkdir -p "$songDirectory"

makeSongs() {
    local picture="$songDirectory/orange.png" tone="$songDirectory/tone.wav"
    local ffmpeg=(ffmpeg -nostdin -y -v error)
    "${ffmpeg[@]}" -f lavfi -i "color=c=0xFF8000:s=300x200" -frames:v 1 "$picture"
    "${ffmpeg[@]}" -f lavfi -i "aevalsrc=0.5*sin(440*2*PI*t)|0.5*sin(440*2*PI*t):s=44100:d=30" "$tone"
    local withPicture=(-i "$tone" -i "$picture" -map 0:a -map 1:v -c:v copy -disposition:v attached_pic)
    "${ffmpeg[@]}" "${withPicture[@]}" -id3v2_version 3 "$songDirectory/tone.mp3"
    "${ffmpeg[@]}" "${withPicture[@]}" -id3v2_version 4 "$songDirectory/tone-id3v24.mp3"
    "${ffmpeg[@]}" "${withPicture[@]}" "$songDirectory/tone.flac"
    "${ffmpeg[@]}" "${withPicture[@]}" "$songDirectory/tone.m4a"
    uv run --no-project --with mutagen==1.47.0 python -I pc/scripts/make_ogg_song.py "$tone" "$picture" "$songDirectory/tone.ogg"
}

if [ ! -f "$songDirectory/tone.ogg" ]; then
    makeSongs
fi

addressFile="$(mktemp -d)/address"
python3 -I pc/tests/made_up_site.py "$addressFile" &
siteProcess=$!
trap 'kill "$siteProcess"' EXIT
timeout 10 bash -c 'until [ -f "$1" ]; do sleep 0.1; done' _ "$addressFile"
AUTOCHART_TEST_SITE="$(<"$addressFile")"
export AUTOCHART_TEST_SITE
# The public build refuses the made-up site, so the build for a site on this computer runs those tests.
for buildDirectory in native native-test; do
    ./pc/scripts/wine.sh "build/pc/$buildDirectory/autochart_pc_tests.exe"
done
