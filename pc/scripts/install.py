"""Copies AutoChart, and on request the mods it needs, into a Beat Saber folder and takes them out again.

Without --yes it only shows what it would do. Works on Linux and Windows. Close the game first.

  python install.py install --game <folder> --package AutoChart.zip [--libraries <folder of zips>] [--yes]
  python install.py undo --game <folder> [--yes]
"""

import argparse
import hashlib
import json
import re
import shutil
import sys
import zipfile
from dataclasses import dataclass, field
from pathlib import Path, PurePosixPath

gameVersion = "1.47.0"
# Holds the game's version among other things, such as 1.47.0_38915. Unity's own versions have no underscore.
versionFile = "Beat Saber_Data/globalgamemanagers"
versionPattern = re.compile(rb"\d+\.\d+\.\d+_\d+")
backupName = "AutoChart Backup"
recordName = "installed.json"
# BSIPA changes this file when the game starts for the first time.
patchedFile = "Beat Saber_Data/Managed/UnityEngine.CoreModule.dll"
patchMark = b"IPA.Injector"
libraryPackages = ["BSIPA-4.3.8.zip", "SongCore-3.17.0.zip", "BSML-1.14.4.zip", "SiraUtil-3.5.2.zip"]


@dataclass
class Plan:
    files: dict[str, bytes] = field(default_factory=dict)
    added: list[str] = field(default_factory=list)
    replaced: list[str] = field(default_factory=list)


def isSafeName(name: str) -> bool:
    path = PurePosixPath(name)
    return not path.is_absolute() and ".." not in path.parts and ":" not in name and "\\" not in name


def filesIn(package: Path) -> dict[str, bytes]:
    with zipfile.ZipFile(package) as archive:
        names = [name for name in archive.namelist() if not name.endswith("/")]
        unsafe = [name for name in names if not isSafeName(name)]
        if unsafe:
            sys.exit(f"{package} holds the file {unsafe[0]}, which leads out of the game's folder.")
        return {name: archive.read(name) for name in names}


def withLoaderInPlace(files: dict[str, bytes]) -> dict[str, bytes]:
    """Adds what BSIPA's installer IPA.exe would copy, so that it doesn't have to run."""
    copies = {}
    for name, content in files.items():
        if name.startswith("IPA/Data/"):
            copies["Beat Saber_Data/" + name.removeprefix("IPA/Data/")] = content
        elif name.startswith("IPA/Libs/"):
            copies["Libs/" + name.removeprefix("IPA/Libs/")] = content
        elif name == "IPA/winhttp.dll":
            copies["winhttp.dll"] = content
    return {**files, **copies}


def collectFiles(package: Path, libraryDirectory: Path | None) -> dict[str, bytes]:
    files: dict[str, bytes] = {}
    if libraryDirectory is not None:
        for name in libraryPackages:
            files.update(filesIn(libraryDirectory / name))
    files.update(filesIn(package))
    return withLoaderInPlace(files)


def requireGame(game: Path) -> None:
    if not (game / "Beat Saber.exe").is_file():
        sys.exit(f"There is no Beat Saber in {game}.")


def installedVersion(game: Path) -> str:
    if not (game / versionFile).is_file():
        return "unknown"
    found = versionPattern.search((game / versionFile).read_bytes())
    if found is None:
        return "unknown"
    return found.group().decode("ascii")


def recordFile(game: Path) -> Path:
    return game / backupName / recordName


def makePlan(game: Path, files: dict[str, bytes]) -> Plan:
    plan = Plan(files=files)
    for name in sorted(files):
        target = game / name
        if not target.exists():
            plan.added.append(name)
        elif target.read_bytes() != files[name]:
            plan.replaced.append(name)
    return plan


def showNames(title: str, names: list[str]) -> None:
    print(f"{title}: {len(names)}")
    for name in names:
        print(f"  {name}")


def digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def backUp(game: Path, names: list[str]) -> None:
    for name in names:
        copy = game / backupName / "files" / name
        copy.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(game / name, copy)


def writeFiles(game: Path, plan: Plan) -> None:
    for name in [*plan.added, *plan.replaced]:
        target = game / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(plan.files[name])


def install(arguments: argparse.Namespace) -> None:
    game = arguments.game
    if recordFile(game).exists():
        sys.exit("AutoChart was installed with this script before. Undo that first.")
    files = collectFiles(arguments.package, arguments.libraries)
    plan = makePlan(game, files)
    version = installedVersion(game)
    print(f"The game is version {version}, AutoChart is made for {gameVersion}.")
    showNames("New files", plan.added)
    showNames("Replaced files, kept in the backup", plan.replaced)
    bringsLoader = "winhttp.dll" in files
    if bringsLoader:
        print(f"Kept in the backup because BSIPA changes it at the first start:\n  {patchedFile}")
    if not arguments.yes:
        print("Nothing was changed. Add --yes to do this.")
        return

    kept = list(plan.replaced)
    if bringsLoader:
        kept.append(patchedFile)
    # Written first, so that an installation that breaks off can be undone.
    recordFile(game).parent.mkdir()
    record = {"gameVersion": version, "added": plan.added, "kept": kept, "keptDigests": {name: digest(game / name) for name in kept}}
    recordFile(game).write_text(json.dumps(record, indent=2), encoding="utf-8")
    backUp(game, kept)
    writeFiles(game, plan)
    print(f"Installed. The backup is in {game / backupName}.")


def namesToRestore(game: Path, record: dict) -> list[str]:
    if installedVersion(game) == record["gameVersion"]:
        return record["kept"]
    print("The game was updated since. Its own files are left alone: let Steam check the game's files afterwards.")
    return [name for name in record["kept"] if not name.startswith("Beat Saber_Data/")]


def isAsItWas(game: Path, name: str, record: dict) -> bool:
    path = game / name
    return path.is_file() and digest(path) == record["keptDigests"][name]


def removeEmptyFolders(game: Path, names: list[str]) -> None:
    folders = {parent for name in names for parent in PurePosixPath(name).parents if parent.name}
    for folder in sorted(folders, key=lambda folder: len(folder.parts), reverse=True):
        path = game / folder
        if path.is_dir() and not any(path.iterdir()):
            path.rmdir()


def undo(arguments: argparse.Namespace) -> None:
    game = arguments.game
    if not recordFile(game).is_file():
        sys.exit(f"There is no backup of this script in {game}.")
    record = json.loads(recordFile(game).read_text(encoding="utf-8"))
    removed = [name for name in record["added"] if (game / name).is_file()]
    restored = [name for name in namesToRestore(game, record) if not isAsItWas(game, name, record)]
    showNames("Removed files", removed)
    showNames("Files put back from the backup", restored)
    print("Songs and settings below UserData and the levels below CustomLevels stay.")
    if not arguments.yes:
        print("Nothing was changed. Add --yes to do this.")
        return

    # The game's own files come first, as it would not start with a changed one that misses BSIPA.
    for name in restored:
        shutil.copy2(game / backupName / "files" / name, game / name)
    for name in removed:
        (game / name).unlink()
    removeEmptyFolders(game, record["added"])
    shutil.rmtree(game / backupName)
    if (game / patchedFile).is_file() and patchMark in (game / patchedFile).read_bytes():
        print("BSIPA's change is still in the game. Let Steam check the game's files before you start it.")
    print("Everything was taken back.")


def readArguments() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(required=True)
    installing = commands.add_parser("install")
    installing.add_argument("--package", type=Path, required=True)
    installing.add_argument("--libraries", type=Path, help="folder with the zips of BSIPA, SongCore, BSML and SiraUtil")
    installing.set_defaults(run=install)
    undoing = commands.add_parser("undo")
    undoing.set_defaults(run=undo)
    for command in (installing, undoing):
        command.add_argument("--game", type=Path, required=True)
        command.add_argument("--yes", action="store_true")
    return parser.parse_args()


def main() -> None:
    arguments = readArguments()
    requireGame(arguments.game)
    arguments.run(arguments)


if __name__ == "__main__":
    main()
