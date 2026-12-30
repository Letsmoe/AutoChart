#!/usr/bin/env bash
# Tests what the plugin does without the game, and the install script.
set -euo pipefail

# shellcheck source=pc/scripts/environment.sh
source "$(dirname "${BASH_SOURCE[0]}")/environment.sh"

dotnet run --project "$projectRoot/pc/tests/AutoChart.Tests.csproj" --artifacts-path "$projectRoot/build/pc/dotnet" \
    --property:RestoreLockedMode=true
python3 -I "$projectRoot/pc/tests/test_install.py"
