"""Tests the install script on a made-up game folder."""

import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

installScript = Path(__file__).resolve().parent.parent / "scripts" / "install.py"
engineFile = "Beat Saber_Data/Managed/UnityEngine.CoreModule.dll"
versionFile = "Beat Saber_Data/globalgamemanagers"


def writeFile(path: Path, content: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(content)


def writeZip(path: Path, files: dict[str, str]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(path, "w") as archive:
        for name, content in files.items():
            archive.writestr(name, content)


class InstallTests(unittest.TestCase):
    def setUp(self) -> None:
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)
        self.game = self.folder / "Beat Saber"
        self.package = self.folder / "AutoChart.zip"
        self.libraries = self.folder / "libraries"
        writeFile(self.game / "Beat Saber.exe", "game")
        writeFile(self.game / versionFile, "6000.3.19f1\0\0Beat Saber\0001.47.0_38915\0")
        writeFile(self.game / engineFile, "engine")
        writeFile(self.game / "Plugins/Other.dll", "other")
        writeZip(self.package, {"Plugins/AutoChart.dll": "mod", "Libs/Native/autochart-engine.dll": "native"})
        writeZip(
            self.libraries / "BSIPA-4.3.8.zip",
            {
                "IPA.exe": "installer",
                "IPA/winhttp.dll": "proxy",
                "IPA/Libs/0Harmony.dll": "harmony",
                "IPA/Data/Managed/IPA.Loader.dll": "loader",
            },
        )
        writeZip(self.libraries / "SongCore-3.17.0.zip", {"Plugins/SongCore.dll": "songs"})
        writeZip(self.libraries / "BSML-1.14.4.zip", {"Plugins/BSML.dll": "new markup"})
        writeZip(self.libraries / "SiraUtil-3.5.2.zip", {"Plugins/SiraUtil.dll": "sira"})

    def content(self) -> dict[str, str]:
        files = [path for path in self.game.rglob("*") if path.is_file()]
        return {path.relative_to(self.game).as_posix(): path.read_text() for path in files}

    def folders(self) -> set[str]:
        return {path.relative_to(self.game).as_posix() for path in self.game.rglob("*") if path.is_dir()}

    def run_script(self, *arguments: str) -> subprocess.CompletedProcess[str]:
        command = [sys.executable, "-I", str(installScript), *arguments, "--game", str(self.game)]
        return subprocess.run(command, capture_output=True, text=True, check=False)

    def install(self, *arguments: str) -> subprocess.CompletedProcess[str]:
        return self.run_script("install", "--package", str(self.package), "--libraries", str(self.libraries), *arguments)

    def testShowsThePlanWithoutChangingAnything(self) -> None:
        before = self.content()
        result = self.install()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("Plugins/AutoChart.dll", result.stdout)
        self.assertIn("The game is version 1.47.0_38915", result.stdout)
        self.assertIn("Nothing was changed", result.stdout)
        self.assertEqual(self.content(), before)

    def testPutsTheLoaderWhereItsInstallerWould(self) -> None:
        self.assertEqual(self.install("--yes").returncode, 0)
        content = self.content()
        self.assertEqual(content["winhttp.dll"], "proxy")
        self.assertEqual(content["Libs/0Harmony.dll"], "harmony")
        self.assertEqual(content["Beat Saber_Data/Managed/IPA.Loader.dll"], "loader")
        self.assertEqual(content["Plugins/AutoChart.dll"], "mod")

    def testTakesEverythingBack(self) -> None:
        writeFile(self.game / "Plugins/BSML.dll", "old markup")
        before = self.content()
        foldersBefore = self.folders()
        self.assertEqual(self.install("--yes").returncode, 0)
        self.assertEqual(self.content()["Plugins/BSML.dll"], "new markup")
        writeFile(self.game / engineFile, "engine changed by IPA.Injector")

        installed = self.content()
        shown = self.run_script("undo")
        self.assertIn("Plugins/BSML.dll", shown.stdout)
        self.assertEqual(self.content(), installed)
        self.assertEqual(self.run_script("undo", "--yes").returncode, 0)
        self.assertEqual(self.content(), before)
        self.assertEqual(self.folders(), foldersBefore)

    def testKeepsSongsAndSettings(self) -> None:
        self.install("--yes")
        writeFile(self.game / "UserData/AutoChart/settings.json", "{}")
        self.run_script("undo", "--yes")
        self.assertIn("UserData/AutoChart/settings.json", self.content())

    def testLeavesAnUpdatedGameAlone(self) -> None:
        self.install("--yes")
        writeFile(self.game / versionFile, "6000.3.20f1\0\0Beat Saber\0001.48.0_40000\0")
        writeFile(self.game / engineFile, "newer engine")
        result = self.run_script("undo", "--yes")
        self.assertIn("The game was updated since", result.stdout)
        self.assertEqual(self.content()[engineFile], "newer engine")
        self.assertNotIn("Plugins/AutoChart.dll", self.content())

    def testDoesNotLoseTheFirstBackup(self) -> None:
        self.install("--yes")
        installed = self.content()
        self.assertNotEqual(self.install("--yes").returncode, 0)
        self.assertEqual(self.content(), installed)

    def testRefusesOtherFolders(self) -> None:
        (self.game / "Beat Saber.exe").unlink()
        self.assertNotEqual(self.install("--yes").returncode, 0)

    def testRefusesPackagesThatLeadOutOfTheGame(self) -> None:
        writeZip(self.package, {"../outside.dll": "bad"})
        self.assertNotEqual(self.install("--yes").returncode, 0)
        self.assertFalse((self.folder / "outside.dll").exists())


if __name__ == "__main__":
    unittest.main()
