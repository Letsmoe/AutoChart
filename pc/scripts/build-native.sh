#!/usr/bin/env bash
# Builds autochart-engine.dll and its tests for Windows into build/pc/native. With AUTOCHART_SITE_ADDRESS=http://localhost:<port> it
# builds the one for a site on this computer, into build/pc/native-test.
set -euo pipefail

# shellcheck source=pc/scripts/environment.sh
source "$(dirname "${BASH_SOURCE[0]}")/environment.sh"
siteAddress="${AUTOCHART_SITE_ADDRESS:-}"
buildDirectory="$projectRoot/build/pc/native"
if [ -n "$siteAddress" ]; then
    buildDirectory="$projectRoot/build/pc/native-test"
fi

cmake -S "$projectRoot/pc/native" -B "$buildDirectory" -G Ninja -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
    -DCMAKE_TOOLCHAIN_FILE="$projectRoot/pc/native/windows-toolchain.cmake" \
    -DAUTOCHART_PC_TOOLCHAIN="$toolchainDirectory" -DAUTOCHART_SITE_ADDRESS="$siteAddress"
cmake --build "$buildDirectory" -j "${JOBS:-6}"
