"""Writes a made-up song with drums, bass, chords and a melody: make_song.py <wav>. It is the same every time."""

import array
import math
import random
import sys
import wave

sampleRate = 22050
beatsPerMinute = 126
barCount = 32
stepsPerBar = 16
stepLength = int(sampleRate * 60 / beatsPerMinute / 4)
# Semitones above A.
chordRoots = [0, 5, 3, 7]
melodyNotes = [0, 3, 5, 7, 10, 12]

Sound = list[float]


def tone(semitones: float, seconds: float, loudness: float, overtones: int) -> Sound:
    pitch = 110 * 2 ** (semitones / 12) * math.tau / sampleRate
    length = int(sampleRate * seconds)
    fading = 4 / length
    return [
        loudness * math.exp(-fading * index) * sum(math.sin(pitch * number * index) / number for number in range(1, overtones + 1))
        for index in range(length)
    ]


def kick() -> Sound:
    return [0.9 * math.exp(-index / 1800) * math.sin(28 * (1 - math.exp(-index / 700)) + index * 0.013) for index in range(5000)]


def noise(chance: random.Random, length: int, loudness: float) -> Sound:
    return [loudness * math.exp(-5 * index / length) * chance.uniform(-1, 1) for index in range(length)]


def mix(song: Sound, sound: Sound, step: int) -> None:
    start = step * stepLength
    for index, value in enumerate(sound[: len(song) - start]):
        song[start + index] += value


def addDrums(song: Sound, chance: random.Random) -> None:
    bassDrum, snare, hat = kick(), noise(chance, 3500, 0.5), noise(chance, 900, 0.2)
    for step in range(4 * stepsPerBar, barCount * stepsPerBar):
        if step % 4 == 0:
            mix(song, bassDrum, step)
        if step % 8 == 4:
            mix(song, snare, step)
        if step % 2 == 0 or chance.random() < 0.3:
            mix(song, hat, step)


def addHarmony(song: Sound) -> None:
    for bar in range(barCount):
        root = chordRoots[bar % len(chordRoots)]
        for interval in (12, 15, 19):
            mix(song, tone(root + interval, 1.8, 0.1, 3), bar * stepsPerBar)
        for step in (0, 3, 6, 10, 12, 14):
            mix(song, tone(root - 12, 0.25, 0.3, 4), bar * stepsPerBar + step)


def addMelody(song: Sound, chance: random.Random) -> None:
    phrase = [(step, chance.choice(melodyNotes)) for step in range(0, 4 * stepsPerBar, 2) if chance.random() < 0.6]
    for start in range(8 * stepsPerBar, barCount * stepsPerBar, 4 * stepsPerBar):
        for step, note in phrase:
            mix(song, tone(note + 24, 0.3, 0.2, 5), start + step)


def main() -> None:
    chance = random.Random(5)
    song = [0.0] * (barCount * stepsPerBar * stepLength)
    addDrums(song, chance)
    addHarmony(song)
    addMelody(song, chance)
    loudest = max(abs(value) for value in song)
    samples = array.array("h", (int(30000 * value / loudest) for value in song))
    with wave.open(sys.argv[1], "wb") as file:
        file.setnchannels(1)
        file.setsampwidth(2)
        file.setframerate(sampleRate)
        file.writeframes(samples.tobytes())


main()
