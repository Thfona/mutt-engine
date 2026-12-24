"""Makes the sounds and the music of the game. Only needed to change them, not to build or run the game.

Run it from anywhere: python samples/night_watch/tools/make_sounds.py
The effects are always the same. The music needs ffmpeg with libvorbis, and other versions write slightly different files.
"""

import importlib.util
import math
import pathlib
import sys

GAME = pathlib.Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("good_boy_sounds", GAME.parent / "good_boy/tools/make_sounds.py")
good_boy = importlib.util.module_from_spec(spec)
spec.loader.exec_module(good_boy)
sys.path.insert(0, str(GAME.parent / "platformer/tools"))
from make_art import Noise  # noqa: E402

good_boy.GAME = GAME
RATE, line, note, tone, square, triangle = (
    getattr(good_boy, name) for name in ("RATE", "line", "note", "tone", "square", "triangle")
)


def sine(phase):
    return math.sin(phase * 2 * math.pi)


def silence(seconds):
    return [0.0] * int(RATE * seconds)


def hiss(seconds, seed, smooth):
    """Noise. A higher `smooth` makes it deeper."""
    noise, value, samples = Noise(seed), 0.0, []
    for _ in range(int(RATE * seconds)):
        value += (noise.next(2001) / 1000 - 1 - value) / smooth
        samples.append(value * smooth**0.5)
    return samples


def call(shape, pitch, seconds, volume, swell=0.15):
    """A voice. `pitch(done)` is its frequency while `done` goes from 0 to 1."""
    count, phase, samples = int(RATE * seconds), 0.0, []
    for i in range(count):
        done = i / count
        phase += pitch(done) / RATE
        samples.append(shape(phase) * volume * min(1, done / swell, (1 - done) / swell))
    return samples


def mixed(*parts):
    return [sum(values) for values in zip(*parts)]


def bark():
    bursts = []
    for start in (520, 460):
        voice = tone(square, start, start * 0.45, 0.11, 0.3)
        breath = [s * 0.12 * (1 - i / len(voice)) for i, s in enumerate(hiss(0.11, 3, 2))]
        bursts += mixed(voice, breath) + silence(0.05)
    return bursts


def stream():
    """Goes on without a gap when it repeats, because its end is blended into its beginning."""
    seconds, blend = 4, int(RATE * 0.5)
    low, high = hiss(seconds + 0.5, 11, 14), hiss(seconds + 0.5, 12, 3)
    samples = [
        a * 0.12 + b * 0.05 * (1 + 0.7 * sine(i / RATE * 0.75) * sine(i / RATE * 1.25)) for i, (a, b) in enumerate(zip(low, high))
    ]
    for i in range(blend):
        samples[i] = samples[i] * i / blend + samples[len(samples) - blend + i] * (1 - i / blend)
    return samples[: len(samples) - blend]


# Slow, for the farm and the menu.
NIGHT_MELODY = """
A4:3 C5 E5:4  D5:2 C5 B4 A4:4  G4:3 A4 B4:4  E4:4 -:4
A4:3 C5 E5:4  F5:2 E5 D5 C5:4  B4:2 D5 C5 B4:2 G#4:2  A4:4 -:4
"""
NIGHT_BASS = """
A2:4 E3:4  F2:4 C3:4  G2:4 D3:4  C3:4 E2:4
A2:4 E3:4  D3:4 F2:4  E2:4 E3:4  A2:4 A2:4
"""
# Mostly silence and low notes, so that the voices of the forest are heard.
FOREST_MELODY = """
-:4 E4:3 F4  E4:4 -:4  -:4 D4:2 C4:2  B3:4 -:4
-:4 A4:3 G#4  E4:4 -:4  F4:3 E4 D4:4  E4:4 -:4
"""
FOREST_BASS = """
A2:8  F2:8  D3:8  E2:8
A2:8  C3:8  F2:4 D3:4  E2:8
"""


def main():
    sounds = GAME / "sounds"
    write = good_boy.write
    write(sounds / "bark.wav", bark())
    write(sounds / "bleat.wav", call(square, lambda done: 430 - 60 * done + 28 * sine(done * 6), 0.7, 0.16))
    write(sounds / "howl.wav", call(triangle, lambda done: 260 + 210 * math.sin(done**0.6 * math.pi), 1.8, 0.3, 0.2))
    write(sounds / "growl.wav", mixed(call(square, lambda done: 72 + 9 * sine(done * 9), 0.5, 0.25), [s * 0.1 for s in hiss(0.5, 5, 6)]))
    hoot = [call(sine, lambda done: 350 - 25 * done, seconds, 0.4) for seconds in (0.45, 0.16, 0.6)]
    write(sounds / "owl.wav", hoot[0] + silence(0.35) + hoot[1] + silence(0.08) + hoot[2])
    write(sounds / "stream.wav", stream())
    write(sounds / "hurt.wav", tone(square, 420, 110, 0.3, 0.35))
    crash = [s * 0.35 * (1 - i / (RATE * 0.9)) ** 2 for i, s in enumerate(hiss(0.9, 8, 5))]
    write(sounds / "bridge.wav", crash)
    write(sounds / "focus.wav", tone(triangle, 520, 560, 0.05, 0.4))
    write(sounds / "click.wav", tone(triangle, 660, 880, 0.09, 0.5))
    write(sounds / "door.wav", tone(triangle, 180, 90, 0.14, 0.7))
    found = [tone(triangle, note(name), note(name), 0.14, 0.5) for name in ("E5", "A5")]
    write(sounds / "found.wav", found[0] + found[1])
    home = [tone(square, note(name), note(name), 0.13 if name != "A5" else 0.5, 0.2) for name in ("A4", "C#5", "E5", "A5")]
    write(sounds / "home.wav", sum(home, []))
    good_boy.music("night.ogg", good_boy.tune(line(NIGHT_MELODY), line(NIGHT_BASS), 0.5))
    good_boy.music("forest.ogg", good_boy.tune(line(FOREST_MELODY), line(FOREST_BASS), 0.55))


if __name__ == "__main__":
    main()
