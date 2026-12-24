"""Draws every image of the game. Only needed to change the art, not to build or run the game.

Run it from anywhere: python samples/good_boy/tools/make_art.py
"""

import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "platformer/tools"))
import make_art as first  # noqa: E402  The dog, the doghouse, and most tiles are those of the first sample.

ART = pathlib.Path(__file__).resolve().parent.parent / "art"

first.PALETTE.update(
    {
        "w": (255, 250, 235, 255),  # bone
        "v": (214, 200, 176, 255),
        "m": (150, 156, 170, 255),  # metal
        "M": (206, 212, 224, 255),
        "z": (255, 255, 255, 255),  # for shapes that are tinted
        "S": (92, 158, 206, 255),  # sky of the icon
    }
)

BONE = [
    "................",
    "................",
    "..........KKK...",
    ".........KwwwK..",
    ".........KwwwKK.",
    ".........KwwwwwK",
    "........KwwwwwwK",
    ".......KwwwKwwwK",
    "......KwwwK.KKK.",
    "..KKKKwwwK......",
    ".KwwwwwwK.......",
    ".KvwwwwK........",
    ".KKvwwwK........",
    "...KvwwK........",
    "....KKK.........",
    "................",
]
SPIKES = [first.EMPTY] * 8 + [
    "...M.......M....",
    "...M.......M....",
    "..MMm.....MMm...",
    "..MMm.....MMm...",
    ".MMMmm...MMMmm..",
    ".MMMmm...MMMmm..",
    "MMMMmmm.MMMMmmm.",
    "MMMMmmm.MMMMmmm.",
]


def slope(rising):
    rows = []
    noise = first.Noise(5)
    for y in range(16):
        row = ""
        for x in range(16):
            depth = y - (15 - x if rising else x)
            soil = "E" if noise.next(6) == 0 else "e"
            row += "." if depth < 0 else "G" if depth < 2 else "g" if depth < 5 else soil
        rows.append(row)
    return rows


def planks():
    rows = []
    for y in range(16):
        if y < 4:
            rows.append("".join("K" if x % 8 == 7 else "q" if y == 0 else "b" for x in range(16)))
        elif y < 8:
            rows.append("..Kb........bK.." if y < 6 else "...K........K...")
        else:
            rows.append(first.EMPTY)
    return rows


def platform():
    rows = []
    for y in range(8):
        edge = y in (0, 7)
        rows.append("".join("K" if edge or x in (0, 47) else "M" if y < 3 else "m" for x in range(48)))
    return rows


def rounded(size, corner):
    rows = []
    for y in range(size):
        row = ""
        for x in range(size):
            dx = max(corner - 0.5 - x, x - (size - corner - 0.5), 0)
            dy = max(corner - 0.5 - y, y - (size - corner - 0.5), 0)
            row += "z" if dx * dx + dy * dy <= corner * corner else "."
        rows.append(row)
    return rows


def icon():
    dog = [row + "." for row in first.dog(first.STAND)]
    rows = []
    for y in range(20):
        row = ""
        for x in range(20):
            inside = (x - 9.5) ** 2 + (y - 9.5) ** 2 < 100
            pixel = dog[y - 1][x - 2] if 0 <= y - 1 < 16 and 0 <= x - 2 < 16 else "."
            row += "." if not inside else pixel if pixel != "." else "S" if y < 17 else "G"
        rows.append(row)
    return rows


def main():
    ART.mkdir(exist_ok=True)
    legs = first
    first.save(
        "dog.png",
        first.beside(
            [
                first.dog(legs.STAND),
                first.dog(legs.STAND, 1),
                first.dog(legs.SPREAD),
                first.dog(legs.MIDDLE, -1),
                first.dog(legs.CLOSED, -1),
                first.dog(legs.MIDDLE),
                first.dog(legs.LEAP),
            ]
        ),
        folder=ART,
    )
    first.save("house.png", first.house(), folder=ART)
    first.save("bone.png", BONE, folder=ART)
    first.save("platform.png", platform(), folder=ART)
    first.save("rounded.png", rounded(16, 5), folder=ART)
    first.save("icon.png", icon(), scale=26, folder=ART)
    top = first.beside(
        [
            first.earth(1, True),
            first.earth(2, False),
            first.earth(7, False),
            first.bricks(),
            slope(True),
            slope(False),
            planks(),
            SPIKES,
        ]
    )
    blank = [first.EMPTY] * 16
    bottom = first.beside([first.FLOWER, first.TUFT, first.CLOUD, blank, blank, blank, blank])
    first.save("tiles.png", top + bottom, folder=ART)


if __name__ == "__main__":
    main()
