"""Tells how close two generated levels of the same song and seed are: compare_levels.py <level> <level>."""

import json
import sys
from pathlib import Path

ticksPerBeat = 1000


def loadCharts(folder: Path) -> dict[str, dict]:
    return {file.name: json.loads(file.read_text()) for file in sorted(folder.glob("*Standard.dat"))}


def described(entry: dict) -> tuple:
    return tuple(sorted((key, rounded(value)) for key, value in entry.items()))


def rounded(value: object) -> object:
    if isinstance(value, float):
        return round(value * ticksPerBeat)
    return json.dumps(value)


def compareKind(kind: str, first: list, second: list) -> None:
    ofFirst, ofSecond = [{described(entry) for entry in entries} for entries in (first, second)]
    if ofFirst or ofSecond:
        share = len(ofFirst & ofSecond) / len(ofFirst | ofSecond)
        print(f"  {kind}: {len(first)} and {len(second)}, {share:.2%} the same")


def compareNotes(first: list, second: list) -> None:
    """A note that is drawn differently changes all that follow, so this tells how far both go together."""
    pairs = zip(first, second, strict=False)
    together = next((index for index, (one, other) in enumerate(pairs) if described(one) != described(other)), len(first))
    beatsOfFirst, beatsOfSecond = [{round(note["b"], 2) for note in notes} for notes in (first, second)]
    share = len(beatsOfFirst & beatsOfSecond) / max(1, len(beatsOfFirst | beatsOfSecond))
    print(f"  the first {together} of {len(first)} notes are the same, and {share:.2%} of the beats that have notes")


def compareCharts(name: str, first: dict, second: dict) -> None:
    print(f"{name}: identical {first == second}")
    compareNotes(first["colorNotes"], second["colorNotes"])
    for kind, entries in first.items():
        if isinstance(entries, list):
            compareKind(kind, entries, second[kind])


def main() -> None:
    first, second = [loadCharts(Path(folder)) for folder in sys.argv[1:3]]
    if first.keys() != second.keys():
        sys.exit(f"different charts: {[*first]} and {[*second]}")
    for name, chart in first.items():
        compareCharts(name, chart, second[name])


main()
