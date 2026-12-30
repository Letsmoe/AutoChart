"""Writes and signs update.txt, which tells installed mods about a release. It is published beside the release's packages.

usage: make_update.py --key <private key> --notes "One line for the player" --output update.txt AutoChart.qmod AutoChart-PC.zip

The first line is the Ed25519 signature of everything after it. The private key belongs neither into the repository nor
onto a server: whoever has it can install programs on the players' devices.
"""

import argparse
import hashlib
import json
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

projectRoot = Path(__file__).resolve().parent.parent
publicKeyBytes = 32
# What fits beside the button in the game.
maxNotesLength = 48
pluginManifestStart = b'{\n  "$schema"'


def requirementsText(requirements: list[tuple[str, str]]) -> str:
    """As core/cmake/mod_facts.cmake writes them into the mod."""
    return ", ".join(f"{name} {version}" for name, version in requirements)


def describeQuestPackage(archive: zipfile.ZipFile) -> dict:
    manifest = json.loads(archive.read("mod.json"))
    dependencies = [(dependency["id"], dependency["version"]) for dependency in manifest["dependencies"]]
    return {
        "platform": "quest",
        "version": manifest["version"],
        "gameVersion": manifest["packageVersion"],
        "requirements": requirementsText(dependencies),
    }


def describePcPackage(archive: zipfile.ZipFile) -> dict:
    plugin = archive.read("Plugins/AutoChart.dll")
    text = plugin[plugin.index(pluginManifestStart) :].decode("utf-8", "replace")
    manifest, _ = json.JSONDecoder().raw_decode(text)
    return {
        "platform": "pc",
        "version": manifest["version"],
        "gameVersion": manifest["gameVersion"],
        "requirements": requirementsText(sorted(manifest["dependsOn"].items())),
    }


describers = {"AutoChart.qmod": describeQuestPackage, "AutoChart-PC.zip": describePcPackage}


def describe(path: Path) -> dict:
    if path.name not in describers:
        sys.exit(f"{path.name} is none of {', '.join(describers)}, the names the site hands out")
    with zipfile.ZipFile(path) as archive:
        description = describers[path.name](archive)
    content = path.read_bytes()
    return {**description, "file": path.name, "sha256": hashlib.sha256(content).hexdigest(), "bytes": len(content)}


def commonVersion(packages: list[dict]) -> str:
    versions = {package.pop("version") for package in packages}
    if len(versions) != 1:
        sys.exit(f"the packages have different versions: {', '.join(sorted(versions))}")
    return versions.pop()


def checkKey(key: Path) -> None:
    command = ["openssl", "pkey", "-in", str(key), "-pubout", "-outform", "DER"]
    publicKey = subprocess.run(command, capture_output=True, check=True).stdout[-publicKeyBytes:]
    if publicKey.hex() not in (projectRoot / "core/src/mod_update.cpp").read_text():
        sys.exit("the mod does not trust this key")


def signature(key: Path, content: bytes) -> str:
    with tempfile.NamedTemporaryFile() as file:
        file.write(content)
        file.flush()
        command = ["openssl", "pkeyutl", "-sign", "-rawin", "-inkey", str(key), "-in", file.name]
        return subprocess.run(command, capture_output=True, check=True).stdout.hex()


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--key", type=Path, required=True)
    parser.add_argument("--notes", required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("packages", type=Path, nargs="+")
    arguments = parser.parse_args()
    if len(arguments.notes) > maxNotesLength or "\n" in arguments.notes:
        sys.exit(f"the notes have to be one line of at most {maxNotesLength} characters")
    checkKey(arguments.key)

    packages = [describe(path) for path in arguments.packages]
    announcement = {"version": commonVersion(packages), "notes": arguments.notes, "packages": packages}
    content = json.dumps(announcement, indent=2).encode() + b"\n"
    arguments.output.write_bytes(signature(arguments.key, content).encode() + b"\n" + content)
    print(f"wrote {arguments.output} for version {announcement['version']}")


main()
