#!/usr/bin/env bash
# Runs the project-local qpm with its cache and config kept inside .tools.
set -euo pipefail

projectRoot="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
export XDG_CONFIG_HOME="$projectRoot/.tools/qpm-home/config"
export XDG_DATA_HOME="$projectRoot/.tools/qpm-home/data"
export XDG_CACHE_HOME="$projectRoot/.tools/qpm-home/cache"
export HOME="$projectRoot/.tools/qpm-home/home"
mkdir -p "$HOME"
exec "$projectRoot/.tools/qpm/qpm" "$@"
