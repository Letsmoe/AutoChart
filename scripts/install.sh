#!/usr/bin/env bash
# Developer install of the built .qmod over adb. The game must already be modded for 1.45.3 with its core
# mods; the mod manager will not list a mod installed this way.
set -euo pipefail

projectRoot="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
source "$projectRoot/scripts/quest.sh" "${1:-}"

qmodPath="$projectRoot/AutoChart.qmod"
modDataDirectory="/sdcard/ModData/com.beatgames.beatsaber"
modloaderDirectory="$modDataDirectory/Modloader"

if [ ! -f "$qmodPath" ]; then
    echo "Build the package first: task package" >&2
    exit 1
fi

installedLibraries="$(questAdb shell "ls $modloaderDirectory/libs $modloaderDirectory/mods $modloaderDirectory/early_mods" | tr -d '\r')"
for library in libbeatsaber-hook.so libbsml.so libcustom-types.so libflamingo.so libpaper2_scotland2.so libsongcore.so; do
    if ! grep -qx "$library" <<<"$installedLibraries"; then
        echo "$library is not installed. Mod the game and install the core mods first." >&2
        exit 1
    fi
done

installedVersion="$(questAdb shell dumpsys package com.beatgames.beatsaber | tr -d '\r' | awk -F= '/versionName=/ && !found { print $2; found = 1 }')"
if [ "$installedVersion" != "1.45.3_30054" ]; then
    echo "Beat Saber is version '$installedVersion'; this mod is built for 1.45.3_30054." >&2
    exit 1
fi

stagingDirectory="$(mktemp -d)"
trap 'rm -rf "$stagingDirectory"' EXIT
unzip -q "$qmodPath" -d "$stagingDirectory"

# push <fileInPackage> <destination on the headset>
push() {
    questAdb shell "mkdir -p '$(dirname "$2")'"
    questAdb push "$stagingDirectory/$1" "$2"
}

questAdb shell am force-stop com.beatgames.beatsaber
push libautochart.so "$modloaderDirectory/mods/libautochart.so"
push libonnxruntime.so "$modloaderDirectory/libs/libonnxruntime.so"
push cover.png "$modDataDirectory/Mods/AutoChart/cover.png"
for modelFile in manifest.json "$stagingDirectory"/*.onnx; do
    name="$(basename "$modelFile")"
    push "$name" "$modDataDirectory/Mods/AutoChart/model/beat-saber/$name"
done
questAdb shell "mkdir -p '$modDataDirectory/Mods/AutoChart/Songs'"
echo "Installed. Start Beat Saber from the headset."
