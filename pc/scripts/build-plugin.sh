#!/usr/bin/env bash
# Builds AutoChart.dll for the game into build/pc/dotnet. Needs copy-game-references.sh once before.
set -euo pipefail

# shellcheck source=pc/scripts/environment.sh
source "$(dirname "${BASH_SOURCE[0]}")/environment.sh"
export AUTOCHART_PC_TOOLCHAIN="$toolchainDirectory"

for project in plugin/AutoChart.csproj tests/runtime/AutoChart.RuntimeCheck.csproj; do
    dotnet build "$projectRoot/pc/$project" --configuration Release --artifacts-path "$projectRoot/build/pc/dotnet" \
        --property:RestoreLockedMode=true --nologo --verbosity quiet -maxcpucount:"${JOBS:-6}"
done
