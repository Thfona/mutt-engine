"""Makes the sounds and the music of the game. Only needed to change them, not to build or run the game.

Run it from anywhere: python samples/good_boy/tools/make_sounds.py
The effects are always the same. The music needs ffmpeg with libvorbis, and other versions write slightly different files.
"""

import array
import math
import pathlib
import subprocess
import tempfile
import wave

GAME = pathlib.Path(__file__).resolve().parent.parent
RATE = 22050


def note(name):
    """The frequency of a name such as "A4" or "F#3"."""
    steps = {"C": -9, "D": -7, "E": -5, "F": -4, "G": -2, "A": 0, "B": 2}
    return 440 * 2 ** ((steps[name[0]] + ("#" in name) + 12 * (int(name[-1]) - 4)) / 12)


def square(phase):
    return 1.0 if phase % 1 < 0.5 else -1.0


def triangle(phase):
    return 4 * abs(phase % 1 - 0.5) - 1


def tone(shape, start, end, seconds, volume):
    """A sound that slides from one frequency to another and fades out."""
    count = int(RATE * seconds)
    samples, phase = [], 0.0
    for i in range(count):
        done = i / count
        phase += (start * (1 - done) + end * done) / RATE
        attack = min(1.0, i / 60)
        samples.append(shape(phase) * volume * attack * (1 - done) ** 1.5)
    return samples


def write(path, samples):
    path.parent.mkdir(exist_ok=True)
    data = array.array("h", (int(max(-1.0, min(1.0, sample)) * 32000) for sample in samples))
    with wave.open(str(path), "wb") as file:
        file.setnchannels(1)
        file.setsampwidth(2)
        file.setframerate(RATE)
        file.writeframes(data.tobytes())


def tune(melody, bass, beat):
    """Mixes two voices. Each entry is a note, or "-" for silence, with its length in beats."""
    length = round(sum(beats for _, beats in melody) * beat * RATE)
    mix = [0.0] * length
    for voice, shape, volume in ((melody, square, 0.12), (bass, triangle, 0.3)):
        at = 0.0
        for name, beats in voice:
            if name != "-":
                start = round(at * RATE)
                for i, sample in enumerate(tone(shape, note(name), note(name), beats * beat * 0.95, volume)):
                    if start + i < length:
                        mix[start + i] += sample
            at += beats * beat
        assert abs(at * RATE - length) < 2, "both voices must have the same length"
    return mix


def music(name, samples):
    (GAME / "music").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory() as folder:
        source = pathlib.Path(folder) / "music.wav"
        write(source, samples)
        command = ["ffmpeg", "-y", "-loglevel", "error", "-i", str(source), "-map_metadata", "-1", "-fflags", "+bitexact"]
        command += ["-flags:a", "+bitexact", "-c:a", "libvorbis", "-q:a", "2", str(GAME / "music" / name)]
        subprocess.run(command, check=True)


def line(text):
    """Reads "C4 E4:2 -": a note is one beat long, unless a length follows it."""
    entries = []
    for word in text.split():
        name, _, beats = word.partition(":")
        entries.append((name, float(beats or 1)))
    return entries


# Slow and calm.
MENU_MELODY = """
E4:2 G4 A4 B4:3 -  A4:2 G4 E4 D4:3 -  E4:2 G4 A4 B4:2 D5:2  C5:2 B4 A4 G4:3 -
C5:2 B4 A4 B4:3 -  A4:2 G4 E4 G4:3 -  E4:2 D4 E4 G4:2 A4:2  G4:2 E4 D4 C4:3 -
"""
MENU_BASS = """
C3:4 G3:4  A2:4 G2:4  C3:4 G3:4  F2:4 G2:4
F2:4 G2:4  A2:4 E3:4  C3:4 A2:4  G2:4 C3:4
"""
# Quick and cheerful.
WALK_MELODY = """
G4 B4 D5 B4 E5 D5 B4 -  C5 E5 D5 C5 B4 G4 A4 -  G4 B4 D5 B4 E5 D5 G5 -  F#5 E5 D5 C5 B4 A4 G4 -
E5 E5 D5 B4 C5 C5 B4 G4  A4 B4 C5 A4 D5:3 -  E5 E5 D5 B4 G5 F#5 E5 D5  C5 B4 A4 F#4 G4:3 -
"""
WALK_BASS = """
G2:2 D3:2 G2:2 D3:2  C3:2 G2:2 G2:2 D3:2  G2:2 D3:2 C3:2 G2:2  D3:2 D3:2 D3:2 G2:2
C3:2 G2:2 A2:2 E3:2  F2:2 A2:2 D3:2 D3:2  C3:2 G2:2 E3:2 C3:2  A2:2 D3:2 G2:2 G2:2
"""


def main():
    sounds = GAME / "sounds"
    write(sounds / "jump.wav", tone(square, 260, 620, 0.16, 0.25))
    write(sounds / "bone.wav", tone(square, 880, 880, 0.07, 0.25) + tone(square, 1320, 1320, 0.2, 0.25))
    write(sounds / "hurt.wav", tone(square, 420, 110, 0.3, 0.35))
    write(sounds / "focus.wav", tone(triangle, 520, 560, 0.05, 0.4))
    write(sounds / "click.wav", tone(triangle, 660, 880, 0.09, 0.5))
    home = [tone(square, note(name), note(name), seconds, 0.25) for name, seconds in (("G4", 0.12), ("B4", 0.12), ("D5", 0.12), ("G5", 0.5))]
    write(sounds / "home.wav", [sample for part in home for sample in part])
    music("menu.ogg", tune(line(MENU_MELODY), line(MENU_BASS), 0.42))
    music("walk.ogg", tune(line(WALK_MELODY), line(WALK_BASS), 0.24))


if __name__ == "__main__":
    main()
