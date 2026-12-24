"""Packs models/beat-saber into build/autochart-model.zip, which scripts/fetch-model.sh downloads from the release."""

import hashlib
import zipfile
from pathlib import Path

projectRoot = Path(__file__).resolve().parent.parent
# A fixed time keeps the archive, and with it the checksum, the same for the same model.
fileTime = (2026, 1, 1, 0, 0, 0)


def main() -> None:
    output = projectRoot / "build" / "autochart-model.zip"
    output.parent.mkdir(exist_ok=True)
    modelDirectory = projectRoot / "models" / "beat-saber"
    files = [modelDirectory / "manifest.json", *sorted(modelDirectory.glob("*.onnx"))]
    with zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED) as archive:
        for path in files:
            entry = zipfile.ZipInfo(path.name, fileTime)
            entry.compress_type = zipfile.ZIP_DEFLATED
            archive.writestr(entry, path.read_bytes())
    print(f"{hashlib.sha256(output.read_bytes()).hexdigest()}  {output}")


main()
