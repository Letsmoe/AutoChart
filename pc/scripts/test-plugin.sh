#!/usr/bin/env bash
# Installs each package into a made-up game folder and runs the plugin's work there, in a copy of the game's Mono.
# Needs the packages and the songs of test-native.sh.
set -euo pipefail

# shellcheck source=pc/scripts/environment.sh
source "$(dirname "${BASH_SOURCE[0]}")/environment.sh"
cd "$projectRoot"

gameDirectory=build/pc/made-up-game
gameReferences="$referenceDirectory/BeatSaber-1.47.0"

windowsPath() {
    echo "Z:$(realpath "$1")"
}

installInto() {
    rm -rf "$1"
    mkdir -p "$1/Beat Saber_Data/Managed"
    touch "$1/Beat Saber.exe"
    cp "$gameReferences/UnityEngine.CoreModule.dll" "$1/Beat Saber_Data/Managed/"
    python3 -I pc/scripts/install.py install --game "$1" --package "$2" --libraries "$toolchainDirectory/downloads" --yes >/dev/null
}

for package in build/pc/AutoChart-*"$(<pc/version.txt)"-bs*.zip; do
    basename "$package"
    installInto "$gameDirectory" "$package"
    ./pc/scripts/wine.sh build/pc/native/mono_host.exe "$(windowsPath "$gameReferences-mono")" "$(windowsPath "$gameReferences")" \
        "$(windowsPath build/pc/dotnet/bin/AutoChart.RuntimeCheck/release/AutoChart.RuntimeCheck.exe)" \
        "$(windowsPath "$gameDirectory")" "$(windowsPath build/pc/test-songs/tone.ogg)" \
        "$(windowsPath "$gameReferences")" "$(windowsPath "$gameDirectory/Beat Saber_Data/Managed")" \
        "$(windowsPath "$gameDirectory/Libs")" "$(windowsPath "$gameDirectory/Plugins")"
done
