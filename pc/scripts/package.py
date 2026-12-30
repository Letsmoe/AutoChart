"""Assembles build/pc/AutoChart-<version>-bs<game version>.zip, which is unpacked into the game's folder.

usage: package.py [--test]   With --test it packs the build for a site on this computer, under a name that says so.
"""

import argparse
import json
import os
import re
import sys
import zipfile
from pathlib import Path

projectRoot = Path(__file__).resolve().parent.parent.parent
toolchainDirectory = Path(os.environ.get("AUTOCHART_PC_TOOLCHAIN", projectRoot / ".tools" / "pc"))
buildDirectory = projectRoot / "build" / "pc"
thirdPartyDirectory = projectRoot / ".tools" / "third_party"
programDirectory = "Libs/AutoChart"
# The same for every build of the same files.
fileTime = (2020, 1, 1, 0, 0, 0)
modelFiles = [
    "manifest.json",
    "features.onnx",
    "encoder_int8.onnx",
    "decoder_int8.onnx",
    "lights_frames_int8.onnx",
    "lights_steps_int8.onnx",
    "extras_frames_int8.onnx",
    "extras_steps_int8.onnx",
]


def onnxRuntimeDirectory() -> Path:
    return next((toolchainDirectory / "onnxruntime").glob("onnxruntime-win-x64-*"))


def licenceFiles() -> dict[str, Path]:
    compiler = toolchainDirectory / "llvm-mingw"
    return {
        "AutoChart": projectRoot / "LICENSE",
        "ONNX Runtime": onnxRuntimeDirectory() / "LICENSE",
        "libogg": thirdPartyDirectory / "libogg" / "COPYING",
        "libvorbis": thirdPartyDirectory / "libvorbis" / "COPYING",
        "Monocypher": thirdPartyDirectory / "monocypher" / "LICENCE.md",
        "zlib": toolchainDirectory / "zlib" / "LICENSE",
        "MinGW-w64 runtime": compiler / "x86_64-w64-mingw32/share/mingw32/COPYING.MinGW-w64-runtime.txt",
        "winpthreads": compiler / "x86_64-w64-mingw32/share/mingw32/COPYING.winpthreads.txt",
        "libc++, libunwind and compiler-rt": compiler / "LICENSE.TXT",
        "Third-party components of ONNX Runtime": onnxRuntimeDirectory() / "ThirdPartyNotices.txt",
    }


def mitLicence(copyrightLine: str) -> str:
    permission = (projectRoot / "LICENSE").read_text(encoding="utf-8").split("Permission is hereby granted", 1)[1]
    return f"MIT License\n\n{copyrightLine}\n\nPermission is hereby granted{permission}"


def licenceTexts() -> str:
    texts = {name: path.read_text(encoding="utf-8-sig") for name, path in licenceFiles().items()}
    # The library is a single header that names its licence without the text.
    texts["nlohmann/json"] = mitLicence("Copyright (c) 2013 - 2025 Niels Lohmann <https://nlohmann.me>")
    drLicence = (toolchainDirectory / "dr_libs" / "dr_wav.h").read_text(encoding="utf-8").rsplit("/*", 1)[1]
    texts["dr_libs (dr_flac, dr_mp3, dr_wav)"] = drLicence.replace("*/", "")
    ruler = "=" * 80
    return "\n".join(f"{ruler}\n{name}\n{ruler}\n\n{text.strip()}\n" for name, text in texts.items())


def packagedFiles(nativeDirectory: Path) -> dict[str, Path]:
    files = {
        "Plugins/AutoChart.dll": buildDirectory / "dotnet/bin/AutoChart/release/AutoChart.dll",
        "Libs/Native/autochart-engine.dll": nativeDirectory / "autochart-engine.dll",
        "Libs/Native/autochart-onnxruntime.dll": nativeDirectory / "autochart-onnxruntime.dll",
        f"{programDirectory}/cover.png": projectRoot / "assets/cover.png",
    }
    for name in modelFiles:
        files[f"{programDirectory}/model/{name}"] = projectRoot / "models/beat-saber" / name
    return files


def readManifest() -> dict:
    manifest = json.loads((projectRoot / "pc/plugin/manifest.json").read_text(encoding="utf-8"))
    version = (projectRoot / "pc/version.txt").read_text().strip()
    if manifest["version"] != version:
        sys.exit(f"pc/plugin/manifest.json has version {manifest['version']}, pc/version.txt has {version}")
    return manifest


def addFile(archive: zipfile.ZipFile, name: str, content: bytes) -> None:
    entry = zipfile.ZipInfo(name, fileTime)
    entry.compress_type = zipfile.ZIP_DEFLATED
    entry.external_attr = 0o644 << 16
    archive.writestr(entry, content)


def localSiteIn(library: Path) -> str:
    """The address of a site on this computer that the library was built for, or nothing."""
    address = re.search(rb"http://localhost:(\d+)", library.read_bytes())
    if address is None:
        return ""
    return f"localhost{address[1].decode()}"


def packageLabel(library: Path, isTest: bool) -> str:
    site = localSiteIn(library)
    if isTest and not site:
        sys.exit(f"{library} is not built for a site on this computer")
    if not isTest and b"localhost" in library.read_bytes():
        sys.exit(f"{library} is built for a site on this computer")
    if isTest:
        return f"TEST-{site}-"
    return ""


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--test", action="store_true", help="pack build/pc/native-test")
    isTest = parser.parse_args().test
    nativeDirectory = buildDirectory / "native"
    if isTest:
        nativeDirectory = buildDirectory / "native-test"

    manifest = readManifest()
    files = packagedFiles(nativeDirectory)
    missing = [str(path) for path in [*files.values(), *licenceFiles().values()] if not path.is_file()]
    if missing:
        sys.exit("missing files:\n" + "\n".join(missing))

    revealing = [name for name, path in files.items() if str(Path.home()).encode() in path.read_bytes()]
    if revealing:
        sys.exit("these files hold a path of this computer:\n" + "\n".join(revealing))

    label = packageLabel(nativeDirectory / "autochart-engine.dll", isTest)
    output = buildDirectory / f"AutoChart-{label}{manifest['version']}-bs{manifest['gameVersion']}.zip"
    with zipfile.ZipFile(output, "w") as archive:
        for name, path in files.items():
            addFile(archive, name, path.read_bytes())
        addFile(archive, f"{programDirectory}/LICENSES.txt", licenceTexts().encode())
    print(f"wrote {output} ({output.stat().st_size / 1e6:.1f} MB)")


main()
