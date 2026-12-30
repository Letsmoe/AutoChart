#!/usr/bin/env bash
# Downloads the pinned tools and libraries of the PC build, verifying each against a checksum.
# Nothing here needs a licence to be accepted. AUTOCHART_PC_TOOLCHAIN chooses the folder.
set -euo pipefail

# shellcheck source=pc/scripts/environment.sh
source "$(dirname "${BASH_SOURCE[0]}")/environment.sh"
downloadDirectory="$toolchainDirectory/downloads"
mkdir -p "$downloadDirectory" "$referenceDirectory"

# fetch <url> <checksum> <fileName> [sha256sum or sha512sum]
fetch() {
    local url="$1" checksum="$2" filePath="$downloadDirectory/$3" checksumTool="${4:-sha256sum}"
    if [ ! -f "$filePath" ]; then
        curl -sSfL -A generic-client -o "$filePath.part" "$url"
        mv "$filePath.part" "$filePath"
    fi
    echo "$checksum  $filePath" | "$checksumTool" --check --quiet
}

# unpack <archive> <directory> [tar or unzip arguments...]
unpack() {
    local archive="$downloadDirectory/$1" directory="$2"
    shift 2
    if [ -d "$directory" ]; then
        return
    fi
    mkdir -p "$directory.part"
    if [[ "$archive" == *.zip ]]; then
        unzip -q "$archive" "$@" -d "$directory.part"
    else
        tar -xf "$archive" -C "$directory.part" "$@"
    fi
    mv "$directory.part" "$directory"
}

fetch https://github.com/mstorsjo/llvm-mingw/releases/download/20261215/llvm-mingw-20261215-ucrt-ubuntu-22.04-x86_64.tar.xz \
    7f4e94c4c3a22644d55d161c15c3c0cb4aae2373a83af87e460bb8c0af7058be llvm-mingw.tar.xz
fetch https://builds.dotnet.microsoft.com/dotnet/Sdk/10.0.405/dotnet-sdk-10.0.405-linux-x64.tar.gz \
    04194d97c08e371b9a91fa0617ad23dc6b228d3f7c776201c01af1433d569f95f3f30c88c6617c3bbc70f54eb8b4c4333a8b02bdb3ec80fb684dce54e2a37da5 \
    dotnet-sdk.tar.gz sha512sum
fetch https://github.com/microsoft/onnxruntime/releases/download/v1.32.0/onnxruntime-win-x64-1.32.0.zip \
    aaa1d04fcf86bd31e84b90bc0cbde80e632bd0720dcc5d8ba05c4fe45c09d127 onnxruntime-win-x64.zip
fetch https://github.com/madler/zlib/releases/download/v1.4/zlib-1.4.tar.xz \
    4f11c512053d7bab8d9e9b89bde3575add3e4c50a383b42ef6cb837035fc5a7c zlib.tar.xz

drLibraries=https://raw.githubusercontent.com/mackron/dr_libs/dfbebc36e7a17a0f9511798c1bd77d96f0e74413
fetch $drLibraries/dr_mp3.h bd539c0cafee96a73b6075607aa3caae375ca1eda7eeb8479b87b33b16212570 dr_mp3.h
fetch $drLibraries/dr_flac.h bd569c910a7c465e481fd50af84e2871e81e2154e30ac510d98f953cc0d5a546 dr_flac.h
fetch $drLibraries/dr_wav.h b5e762adf507b1d7ed02bc479475b5520a80522f32fa8e25701c4279e50f5969 dr_wav.h

# The mods the plugin is compiled against, as BeatMods hands them out for Beat Saber 1.47.0.
beatMods=https://beatmods.com/cdn/mod
fetch $beatMods/5ad3e34cbbaae17c34c4e3bb71a3682d.zip 819f51fb1175153150098b83bd64010c0e23e47f478afa1d0ea3de03df7f9194 BSIPA-4.3.8.zip
fetch $beatMods/9b360e2ffc37556bef285714979a0ffe.zip 34d3fe4b5ecf0cff2a4f4d25c34bb2744df089959af154ac51adee22e225336e SongCore-3.17.0.zip
fetch $beatMods/73972fee3ca17271c4108f396a5f7446.zip 59c0a3228045a3d15ba34c990cac0cdd07fa4cdb4bd4e7bdc580b0255ded0a89 BSML-1.14.4.zip
fetch $beatMods/5aa10bf037aaff8ae957d3db4848d6b9.zip 97791a68d2165806f72af719cba25671f23a416d93e71ec19c6498853a5e56e1 SiraUtil-3.5.2.zip

unpack llvm-mingw.tar.xz "$mingwDirectory" --strip-components=1
unpack dotnet-sdk.tar.gz "$DOTNET_ROOT"
unpack onnxruntime-win-x64.zip "$toolchainDirectory/onnxruntime"
unpack zlib.tar.xz "$toolchainDirectory/zlib" --strip-components=1
for modName in BSIPA-4.3.8 SongCore-3.17.0 BSML-1.14.4 SiraUtil-3.5.2; do
    unpack "$modName.zip" "$referenceDirectory/$modName"
done
mkdir -p "$toolchainDirectory/dr_libs"
cp "$downloadDirectory"/dr_*.h "$toolchainDirectory/dr_libs/"
echo "The tools are in $toolchainDirectory."
