# Contributing

Bug reports, ideas and pull requests are very welcome. For anything larger than a fix, open an issue first.

## Building

Needs Linux x86-64, cmake, ninja, clang 19 or gcc 15, [Task](https://taskfile.dev), python3, uv, deno, curl,
unzip, git, ffmpeg and zlib's headers, plus Android NDK 29.0.14206865 (set `ANDROID_NDK_HOME` if it is not in
`~/Android/Sdk/ndk`). Everything else is downloaded into `.tools/` and `extern/`, inside the project. On Arch Linux the
command is called `go-task`.

```sh
task deps       # third-party sources, model, QPM packages
task test       # PC tests and validation of a generated level
task lint       # formatting and style; task format repairs the formatting
task package    # arm64 build, AutoChart.qmod, package checks
task install SERIAL=<serial>          # push to a modded Quest; the mod manager does not list it then
task logs SERIAL=<serial>             # follow the mod's log lines and crashes
task logs SERIAL=<serial> -- --pull   # copy log files and logcat into logs/
```

The device scripts require the serial (see `adb devices`) and refuse anything that is not a Quest. The mod's own log is
`/sdcard/ModData/com.beatgames.beatsaber/logs2/AutoChart.log`.

The generator also runs on the PC, which is the quickest way to try a change:

```sh
build/host/autochart_cli generate --song "Artist - Title.mp3" --difficulty Hard --stage "Big Mirror" --out build/level
```

Without `--stage` the song picks it; `--cover <picture>` replaces the song's own cover.

| Path               | Content                                                                                                                         |
| ------------------ | ------------------------------------------------------------------------------------------------------------------------------- |
| `core/`            | Plain C++ without the game: audio, model pipeline, note rules, light show, stages, level writer, import queue, community levels |
| `decoration/`      | Plain C++ without the game: light elements, sabers and their files                                                              |
| `src/`, `include/` | Game side: menu, importer, downloads, media decoder, covers, starting levels, drawing light elements and sabers                 |
| `tests/`, `tools/` | PC tests, command line tool                                                                                                     |
| `scripts/`         | Dependencies, lint, packaging, package checks, install, logs                                                                    |

### The model

The ONNX files and `manifest.json`, which holds every constant of the model, are part of the release, not of the
repository. `task deps` downloads them. To try other files, run `MODEL_EXPORT_DIR=<folder> task model`. The mod
ships the int8 weights; the tests also use the float ones. Note times are written at a fixed 120 BPM without beat
snapping.

How songs are lit is described in [docs/light-show.md](docs/light-show.md).

### Light elements and sabers

The website's 3D view and editor show the same elements and sabers, and its `docs/elements.md` describes the format of
light shows. A show lies next to the beatmap file it belongs to: `ExpertPlusStandard.elements.dat` next to
`ExpertPlusStandard.dat`.

- `decoration/assets/` is exported from the website. Do not edit it by hand: run `bun tools/decoration/export.ts <mod>/decoration` in the website's project.
- `tests/element_cases.json` is a copy of the website's `tests/cases/elements.json`. The tests compare what the mod makes of each show in it with what the website makes of it.
- `decoration/` reads shows, works out every moment, limits flashes and builds what is drawn. `src/` hands that to the game and changes the game's stage.

### Scores

`src/play_recorder.cpp` records plays of the site's levels, only for players who agreed on the site. `core/src/play_recording.cpp`
packs them and `core/src/play_sync.cpp` sends them; a play waits as a file until the site has it. The format and the site's
answers are described in the website's `docs/rankings.md`. The site works the score out again from the recording, so a
change to what is recorded needs a check on both sides.

## Pull requests

1. Run `task test` and `task lint`. For changes in `src/` or `include/`, also run `task package` and `task lint:game`.
2. Behaviour changes and fixes need a test in `tests/`. Everything that does not need the game belongs in `core/` or `decoration/`, where it can be tested on a PC.
3. Say in the pull request whether you tried it on a headset, and on which.

Do not add songs, game files or generated levels to the repository.

## Style

`task format` settles the layout (clang-format, Ruff, Prettier), and `task lint` checks part of the rest.

- Names are descriptive and written in camelCase. Types are written in PascalCase.
- Control flow is explicit: no conditional operator (`a ? b : c`) and no other compact conditionals.
- At most two levels of nesting inside a function body. Return early or extract a helper with a meaningful name.
- Functions are short and do one thing.
- Comments are short and technical, and only where the code does not speak for itself. They do not repeat the code or tell its history.
- Downloads are pinned to a version and a checksum, and GitHub actions to a commit.

## Reused code and licences

No code from other mods is included.

| Component                        | Version        | Use                                        | Licence             |
| -------------------------------- | -------------- | ------------------------------------------ | ------------------- |
| ONNX Runtime                     | 1.32.0         | `libonnxruntime.so` shipped in the package | MIT                 |
| libogg, libvorbis                | 1.3.6, 1.3.7   | linked statically                          | BSD-3-Clause        |
| nlohmann/json                    | 3.12.0         | compiled in                                | MIT                 |
| QPM packages (`qpm.shared.json`) | pinned         | headers and core mod libraries             | see each repository |
| BeatSaber-JSMap, beatmap-schemas | pinned commits | tests only                                 | MIT                 |

AutoChart itself is under the MIT licence, see `LICENSE`. The package holds the licence texts of everything it ships
as `LICENSES.txt`, put together by `scripts/package.py`.

The ONNX Runtime Android library contains Microsoft telemetry code. The mod disables it through the
`ORT_DISABLE_TELEMETRY` environment variable and `DisableTelemetryEvents`.
