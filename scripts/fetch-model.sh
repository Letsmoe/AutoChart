#!/usr/bin/env bash
# Puts the model into models/beat-saber: from the folder MODEL_EXPORT_DIR if it is set, else from the release.
set -euo pipefail

projectRoot="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
modelDirectory="$projectRoot/models/beat-saber"
archiveUrl="https://github.com/Letsmoe/AutoChart/releases/download/v0.1.0/autochart-model.zip"
archiveChecksum="70c0c92d011d550ac0d83f199b057b65e1d4af65f3b3ecb9686f628178c1df2a"
archivePath="$projectRoot/.tools/downloads/model/$archiveChecksum.zip"

mkdir -p "$modelDirectory"
if [ -n "${MODEL_EXPORT_DIR:-}" ]; then
    cp "$MODEL_EXPORT_DIR/manifest.json" "$MODEL_EXPORT_DIR"/*.onnx "$modelDirectory/"
    grep '"model_version"' "$modelDirectory/manifest.json"
    exit 0
fi

if [ ! -f "$archivePath" ]; then
    mkdir -p "$(dirname "$archivePath")"
    curl -sSfL -A generic-client -o "$archivePath.part" "$archiveUrl"
    mv "$archivePath.part" "$archivePath"
fi
echo "$archiveChecksum  $archivePath" | sha256sum --check --quiet
unzip -o -q "$archivePath" -d "$modelDirectory"
grep '"model_version"' "$modelDirectory/manifest.json"
