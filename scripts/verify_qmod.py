"""Checks a built .qmod the way the headset would see it.

The manifest is validated, every listed file must be present, and every shared library the mod needs, and
every symbol it imports, must be provided by the package, by a core mod the headset installs for this game
version, or by Android itself.
"""

import json
import os
import re
import subprocess
import sys
import tempfile
import urllib.request
import zipfile
from pathlib import Path

projectRoot = Path(__file__).resolve().parent.parent
downloadDirectory = projectRoot / ".tools" / "downloads" / "coremods"
ndkDirectory = Path(os.environ.get("ANDROID_NDK_HOME", Path.home() / "Android/Sdk/ndk/29.0.14206865"))
toolDirectory = ndkDirectory / "toolchains/llvm/prebuilt/linux-x86_64"
systemLibraryDirectory = toolDirectory / "sysroot/usr/lib/aarch64-linux-android/24"
androidLibraries = {"libc.so", "libm.so", "libdl.so", "liblog.so", "libandroid.so", "libmediandk.so", "libz.so"}
# Installed with the game's modloader itself, not by a mod.
modloaderLibrary = "libsl2.so"

# The versions the mod manager installs for game 1.45.3_30054 (bs-coremods), plus beatsaber-hook's flamingo
# and bsml's tinyxml2.
coreMods = {
    "paper2_scotland2": "https://github.com/Fernthedev/paperlog/releases/download/v4.8.0/paper2_scotland2.qmod",
    "beatsaber-hook": "https://github.com/QuestPackageManager/beatsaber-hook/releases/download/v9.5.3/beatsaber-hook.qmod",
    "flamingo": "https://github.com/QuestPackageManager/Flamingo/releases/download/v1.3.1/flamingo.qmod",
    "custom-types": "https://github.com/QuestPackageManager/Il2CppQuestTypePatching/releases/download/v0.21.2/CustomTypes.qmod",
    "bsml": "https://github.com/bsq-ports/Quest-BSML/releases/download/v0.6.5/BSML.qmod",
    "songcore": "https://github.com/raineaeternal/Quest-SongCore/releases/download/v1.3.5/SongCore.qmod",
}

failures: list[str] = []


def check(condition: bool, message: str) -> None:
    if not condition:
        failures.append(message)


def readElf(tool: str, *arguments: str) -> str:
    command = [str(toolDirectory / "bin" / tool), *arguments]
    return subprocess.run(command, capture_output=True, check=True, text=True).stdout


def neededLibraries(library: Path) -> list[str]:
    lines = readElf("llvm-readelf", "-d", str(library)).splitlines()
    return [line.split("[")[1].split("]")[0] for line in lines if "(NEEDED)" in line]


def symbols(library: Path, selector: str) -> set[str]:
    lines = readElf("llvm-nm", "-D", selector, str(library)).splitlines()
    names = set()
    for line in lines:
        fields = line.split()
        # Weak undefined symbols may stay unresolved.
        if fields and not (selector == "--undefined-only" and fields[-2].lower() == "w"):
            names.add(fields[-1].split("@")[0])
    return names


def coreModLibraries(workDirectory: Path) -> dict[str, Path]:
    libraries = {}
    downloadDirectory.mkdir(parents=True, exist_ok=True)
    for name, url in coreMods.items():
        package = downloadDirectory / f"{name}.qmod"
        if not package.is_file():
            request = urllib.request.Request(url, headers={"User-Agent": "generic-client"})
            package.write_bytes(urllib.request.urlopen(request).read())
        with zipfile.ZipFile(package) as archive:
            manifest = json.loads(archive.read("mod.json"))
            listed = manifest.get("libraryFiles", []) + manifest.get("modFiles", []) + manifest.get("lateModFiles", [])
            for file in listed:
                libraries[Path(file).name] = Path(archive.extract(file, workDirectory / name))
    libraries[modloaderLibrary] = projectRoot / "extern/libs" / modloaderLibrary
    return libraries


def checkManifest(manifest: dict, names: set[str]) -> None:
    for key in ("_QPVersion", "name", "id", "author", "version", "packageId", "packageVersion"):
        check(bool(manifest.get(key)), f"manifest field {key} is empty")
    check(manifest["packageId"] == "com.beatgames.beatsaber", "wrong packageId")
    check(manifest["packageVersion"] == "1.45.3_30054", "wrong packageVersion")
    check(manifest.get("modloader") == "Scotland2", "wrong modloader")
    listed = manifest["modFiles"] + manifest["lateModFiles"] + manifest["libraryFiles"]
    listed += [copy["name"] for copy in manifest["fileCopies"]]
    listed.append(manifest["coverImage"])
    for name in listed:
        check(name in names, f"{name} is listed but not in the package")
    for name in names - set(listed) - {"mod.json"}:
        check(False, f"{name} is in the package but not listed")
    for copy in manifest["fileCopies"]:
        check(
            copy["destination"].startswith("/sdcard/ModData/com.beatgames.beatsaber/Mods/AutoChart/"),
            f"unexpected destination {copy['destination']}",
        )


def checkLibrary(library: Path, providers: dict[str, Path]) -> None:
    provided: set[str] = set()
    for needed in neededLibraries(library):
        if needed in androidLibraries:
            provided |= symbols(systemLibraryDirectory / needed, "--defined-only")
            continue
        check(needed in providers, f"{library.name} needs {needed}, which nothing provides")
        if needed in providers:
            provided |= symbols(providers[needed], "--defined-only")
    unresolved = sorted(symbols(library, "--undefined-only") - provided)
    check(not unresolved, f"{library.name} has {len(unresolved)} unresolved symbols, e.g. {unresolved[:5]}")
    print(f"{library.name}: needs {', '.join(neededLibraries(library))}; {len(unresolved)} unresolved symbols")


def checkForPersonalPaths(package: Path, names: set[str]) -> None:
    homeFolder = re.compile(rb"/(?:home|Users)/[^/\\s]+/")
    for name in sorted(names):
        found = homeFolder.search((package / name).read_bytes())
        check(found is None, f"{name} holds a path of the PC it was built on")


def checkVersion(library: Path, version: str) -> None:
    # The mod compares this one with the newest release.
    check(f"\0{version}\0".encode() in library.read_bytes(), f"the library is not version {version}; run: task deps")


def main() -> None:
    packagePath = Path(sys.argv[1])
    with tempfile.TemporaryDirectory() as temporary:
        workDirectory = Path(temporary)
        providers = coreModLibraries(workDirectory)
        with zipfile.ZipFile(packagePath) as archive:
            check(archive.testzip() is None, "the archive is damaged")
            names = set(archive.namelist())
            archive.extractall(workDirectory / "package")
        manifest = json.loads((workDirectory / "package" / "mod.json").read_text())
        checkManifest(manifest, names)
        checkForPersonalPaths(workDirectory / "package", names)

        packaged = {name: workDirectory / "package" / name for name in manifest["libraryFiles"] + manifest["lateModFiles"]}
        providers |= packaged
        for library in packaged.values():
            checkLibrary(library, providers)
        checkVersion(packaged["libautochart.so"], manifest["version"])
        entryPoints = symbols(packaged["libautochart.so"], "--defined-only")
        check({"setup", "late_load"} <= entryPoints, "modloader entry points are not exported")

    if failures:
        sys.exit("\n".join(failures))
    print(f"{packagePath.name} passed: {len(names)} files, {len(manifest['dependencies'])} dependencies")


main()
