#!/usr/bin/env bash
# Copies what the plugin is compiled and checked against out of the game folder, which it only reads.
# usage: BEAT_SABER_DIR="<the game's folder>" copy-game-references.sh
set -euo pipefail

# shellcheck source=pc/scripts/environment.sh
source "$(dirname "${BASH_SOURCE[0]}")/environment.sh"

gameDirectory="${BEAT_SABER_DIR:?Set it to the folder that holds Beat Saber.exe.}"
managedDirectory="$gameDirectory/Beat Saber_Data/Managed"
if [ ! -f "$managedDirectory/Main.dll" ]; then
    echo "There is no Beat Saber in $gameDirectory." >&2
    exit 1
fi
if [ -d "$gameDirectory/IPA" ]; then
    echo "This game is modded already. Its assemblies may differ from the original ones." >&2
fi

gameReferences="$referenceDirectory/BeatSaber-1.47.0"
mkdir -p "$gameReferences" "$gameReferences-mono"
cp "$managedDirectory"/*.dll "$gameReferences/"
cp -R "$gameDirectory/MonoBleedingEdge/." "$gameReferences-mono/"
echo "Copied the game's assemblies to $gameReferences."
