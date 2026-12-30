#!/usr/bin/env bash
# Runs a Windows program with Proton's Wine, in a prefix of its own below the toolchain folder.
# PROTON_DIR names the Proton to use; without it the newest one in Steam's libraries is taken.
set -euo pipefail

# shellcheck source=pc/scripts/environment.sh
source "$(dirname "${BASH_SOURCE[0]}")/environment.sh"

newestProton() {
    local library
    while read -r library; do
        find "$library/steamapps/common" -maxdepth 1 -name 'Proton [0-9]*' 2>/dev/null || true
    done < <(sed -n 's/.*"path"[[:space:]]*"\(.*\)"/\1/p' "$HOME/.local/share/Steam/steamapps/libraryfolders.vdf") |
        awk -F/ '{ print $NF "\t" $0 }' | sort -V | tail -n 1 | cut -f 2
}

protonDirectory="${PROTON_DIR:-$(newestProton)}"
if [ ! -x "$protonDirectory/files/bin/wine" ]; then
    echo "No Proton found. Install one in Steam or set PROTON_DIR." >&2
    exit 1
fi

export WINEPREFIX="$toolchainDirectory/wine-prefix"
export WINEDEBUG="${WINEDEBUG:--all}"
# Without mscoree Windows refuses to load .NET assemblies as libraries, which it does in the game.
export WINEDLLOVERRIDES="mscoree=b;mshtml=;winemenubuilder.exe=d"
# Proton's own start script does this for games.
protonLibraries="$protonDirectory/files/lib"
export WINEDLLPATH="$protonLibraries/vkd3d:$protonLibraries/wine"
export WINEPATH="Z:$protonLibraries/vkd3d/x86_64-windows"
export LD_LIBRARY_PATH="$protonLibraries/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export GST_PLUGIN_SYSTEM_PATH_1_0="$protonLibraries/x86_64-linux-gnu/gstreamer-1.0"
unset DISPLAY WAYLAND_DISPLAY
exec "$protonDirectory/files/bin/wine" "$@"
