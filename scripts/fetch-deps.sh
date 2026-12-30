#!/usr/bin/env bash
# Downloads third-party tools and sources into .tools, verifying each against a pinned checksum.
set -euo pipefail

projectRoot="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
downloadDirectory="$projectRoot/.tools/downloads"
thirdPartyDirectory="$projectRoot/.tools/third_party"
userAgent="generic-client"

# fetch <url> <sha256> <fileName>
fetch() {
    local url="$1" checksum="$2" filePath="$downloadDirectory/$3"
    mkdir -p "$(dirname "$filePath")"
    if [ ! -f "$filePath" ]; then
        curl -sSfL -A "$userAgent" -o "$filePath" "$url"
    fi
    echo "$checksum  $filePath" | sha256sum --check --quiet
}

# checkout <url> <commit> <directory>
checkout() {
    local url="$1" commit="$2" directory="$3"
    if [ -d "$directory" ]; then
        return
    fi
    git init --quiet "$directory"
    git -C "$directory" fetch --quiet --depth 1 "$url" "$commit"
    git -C "$directory" checkout --quiet FETCH_HEAD
}

# unpack <archive> <directory> [tar or unzip arguments...]
unpack() {
    local archive="$downloadDirectory/$1" directory="$2"
    shift 2
    if [ -d "$directory" ]; then
        return
    fi
    mkdir -p "$directory"
    if [[ "$archive" == *.aar || "$archive" == *.zip ]]; then
        unzip -q "$archive" "$@" -d "$directory"
        return
    fi
    tar -xf "$archive" -C "$directory" "$@"
}

fetch https://github.com/QuestPackageManager/QPM.CLI/releases/download/v1.5.12/qpm-linux-x64.zip \
    82850f5b325f5249cec15f5816511adcbc11610f19200ccbe88760596897ebd2 qpm/qpm-linux-x64.zip
fetch https://repo1.maven.org/maven2/com/microsoft/onnxruntime/onnxruntime-android/1.32.0/onnxruntime-android-1.32.0.aar \
    8e8dbb412ed4939675a157702f0c1e3621b436a645af7f7244536ac20bfad628 ort-android/ort.aar
fetch https://github.com/microsoft/onnxruntime/releases/download/v1.32.0/onnxruntime-linux-x64-1.32.0.tgz \
    bb169b7e374731730d2ae406fb39de7be4b315f413a9132efe896261c31bb503 ort-linux/onnxruntime-linux-x64-1.32.0.tgz
fetch https://downloads.xiph.org/releases/ogg/libogg-1.3.6.tar.xz \
    5c8253428e181840cd20d41f3ca16557a9cc04bad4a3d04cce84808677fa1061 xiph/libogg-1.3.6.tar.xz
fetch https://downloads.xiph.org/releases/vorbis/libvorbis-1.3.7.tar.xz \
    b33cc4934322bcbf6efcbacf49e3ca01aadbea4114ec9589d1b1e9d20f72954b xiph/libvorbis-1.3.7.tar.xz
fetch https://github.com/nlohmann/json/releases/download/v3.12.0/json.hpp \
    "$(cat "$projectRoot/scripts/json.hpp.sha256")" json/json.hpp
fetch https://github.com/LoupVaillant/Monocypher/releases/download/4.0.2/monocypher-4.0.2.tar.gz \
    38d07179738c0c90677dba3ceb7a7b8496bcfea758ba1a53e803fed30ae0879c monocypher/monocypher-4.0.2.tar.gz

if [ ! -x "$projectRoot/.tools/qpm/qpm" ]; then
    mkdir -p "$projectRoot/.tools/qpm"
    unzip -o -q "$downloadDirectory/qpm/qpm-linux-x64.zip" -d "$projectRoot/.tools/qpm"
    chmod +x "$projectRoot/.tools/qpm/qpm"
fi
unpack ort-android/ort.aar "$thirdPartyDirectory/ort-android" 'headers/*' 'jni/arm64-v8a/libonnxruntime.so'
unpack ort-linux/onnxruntime-linux-x64-1.32.0.tgz "$thirdPartyDirectory/ort-linux" --strip-components=1
unpack xiph/libogg-1.3.6.tar.xz "$thirdPartyDirectory/libogg" --strip-components=1
unpack xiph/libvorbis-1.3.7.tar.xz "$thirdPartyDirectory/libvorbis" --strip-components=1
unpack monocypher/monocypher-4.0.2.tar.gz "$thirdPartyDirectory/monocypher" --strip-components=1
mkdir -p "$thirdPartyDirectory/json/nlohmann"
cp "$downloadDirectory/json/json.hpp" "$thirdPartyDirectory/json/nlohmann/json.hpp"
# Schemas the level writer's output is validated against.
checkout https://github.com/KivalEvan/BeatSaber-JSMap.git 103cff95063859eb8b7812bdaafc543a023c3cd1 "$thirdPartyDirectory/jsmap"
checkout https://github.com/lolPants/beatmap-schemas.git bea4e48dc431388dc2d016bb4d705a2d012dfd7e "$thirdPartyDirectory/beatmap-schemas"
