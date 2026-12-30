"""Assembles AutoChart.qmod from the built library, ONNX Runtime, the model files, the cover and the licence texts."""

import json
import sys
import zipfile
from pathlib import Path

projectRoot = Path(__file__).resolve().parent.parent
dataDirectory = "/sdcard/ModData/com.beatgames.beatsaber/Mods/AutoChart"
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


thirdPartyDirectory = projectRoot / ".tools" / "third_party"
licenceFiles = {
    "AutoChart": projectRoot / "LICENSE",
    "ONNX Runtime": thirdPartyDirectory / "ort-linux" / "LICENSE",
    "libogg": thirdPartyDirectory / "libogg" / "COPYING",
    "libvorbis": thirdPartyDirectory / "libvorbis" / "COPYING",
    "Monocypher": thirdPartyDirectory / "monocypher" / "LICENCE.md",
    "Third-party components of ONNX Runtime": thirdPartyDirectory / "ort-linux" / "ThirdPartyNotices.txt",
}


def licenceTexts() -> str:
    texts = {name: path.read_text(encoding="utf-8-sig") for name, path in licenceFiles.items()}
    # The library is a single header that names its licence without the text.
    copyrightLine = "Copyright (c) 2013 - 2025 Niels Lohmann <https://nlohmann.me>"
    permission = texts["AutoChart"].split("Permission is hereby granted", 1)[1]
    texts["nlohmann/json"] = f"MIT License\n\n{copyrightLine}\n\nPermission is hereby granted{permission}"
    ruler = "=" * 80
    return "\n".join(f"{ruler}\n{name}\n{ruler}\n\n{text.strip()}\n" for name, text in texts.items())


def version() -> str:
    return json.loads((projectRoot / "qpm.json").read_text())["info"]["version"]


def packagedFiles() -> dict[str, Path]:
    files = {
        "libautochart.so": projectRoot / "build" / "android" / "libautochart.so",
        "libonnxruntime.so": projectRoot / ".tools/third_party/ort-android/jni/arm64-v8a/libonnxruntime.so",
        "cover.png": projectRoot / "assets" / "cover.png",
    }
    for name in modelFiles:
        files[name] = projectRoot / "models" / "beat-saber" / name
    return files


def manifest() -> dict:
    content = json.loads((projectRoot / "mod.template.json").read_text().replace("${version}", version()))
    content["fileCopies"] = [{"name": name, "destination": f"{dataDirectory}/{name}"} for name in ("cover.png", "LICENSES.txt")]
    for name in modelFiles:
        content["fileCopies"].append({"name": name, "destination": f"{dataDirectory}/model/beat-saber/{name}"})
    return content


def main() -> None:
    files = packagedFiles()
    missing = [str(path) for path in [*files.values(), *licenceFiles.values()] if not path.is_file()]
    if missing:
        sys.exit("missing files:\n" + "\n".join(missing))

    content = json.dumps(manifest(), indent=2)
    (projectRoot / "mod.json").write_text(content + "\n")
    output = projectRoot / "AutoChart.qmod"
    with zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED) as archive:
        archive.writestr("mod.json", content)
        archive.writestr("LICENSES.txt", licenceTexts())
        for name, path in files.items():
            archive.write(path, name)
    print(f"wrote {output} ({output.stat().st_size / 1e6:.1f} MB)")


main()
