"""Draws every image of the game. Only needed to change the art, not to build or run the game.

Run it from anywhere: python samples/night_watch/tools/make_art.py
"""

import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "platformer/tools"))
import make_art as first  # noqa: E402  The dog and the doghouse are those of the first sample.

ART = pathlib.Path(__file__).resolve().parent.parent / "art"

first.PALETTE.update(
    {
        "z": (255, 255, 255, 255),  # for shapes that are tinted
        "x": (255, 0, 255, 255),  # tiles that are never seen
        "h": (44, 46, 58, 255),  # dark fur of the sheepdog
        "H": (74, 78, 96, 255),
        "u": (96, 98, 112, 255),  # fur of the wolf
        "U": (132, 134, 148, 255),
        "l": (58, 132, 66, 255),  # leaves
        "L": (86, 164, 78, 255),
        "k": (36, 94, 58, 255),
        "t": (178, 142, 98, 255),  # path
        "T": (156, 120, 82, 255),
        "m": (106, 78, 58, 255),  # mud
        "M": (88, 64, 50, 255),
        "a": (62, 116, 188, 255),  # water
        "A": (98, 152, 214, 255),
        "i": (188, 176, 160, 255),  # plaster
        "I": (164, 150, 136, 255),
        "f": (234, 178, 134, 255),  # skin
        "j": (62, 92, 150, 255),  # trousers
        "J": (92, 126, 186, 255),
        "w": (250, 246, 236, 255),  # wool
        "v": (212, 206, 204, 255),
    }
)
EMPTY = first.EMPTY


def recolor(rows, **colors):
    table = str.maketrans(colors)
    return [row.translate(table) for row in rows]


def picture(width, height, color):
    """Calls color(x, y) for each pixel, from the top left."""
    return ["".join(color(x, y) for x in range(width)) for y in range(height)]


def ground(seed, base, spot, rare=9):
    noise = first.Noise(seed)
    return [["%s" % (spot if noise.next(rare) == 0 else base) for _ in range(16)] for _ in range(16)]


def joined(rows):
    return ["".join(row) for row in rows]


def grass(seed):
    rows = ground(seed, "g", "g")
    noise = first.Noise(seed + 50)
    for _ in range(7):
        x, y = noise.next(15), 1 + noise.next(15)
        rows[y][x], rows[y - 1][x + 1] = "G", "G"
    return joined(rows)


def edge(rows, kind, rim):
    """Grass on some sides: "top", the "corner" at the top and the left, or only a "point" at the top left."""
    noise = first.Noise(len(kind) * 7)
    deep = [3 + noise.next(2) for _ in range(16)]

    def pixel(x, y):
        top, left = y - deep[x], x - deep[y]
        away = top if kind == "top" else min(top, left) if kind == "corner" else max(top, left)
        if kind == "point":
            away = (x * x + y * y) ** 0.5 - 4.5
        return "g" if away < 0 else rim if away < 1 else rows[y][x]

    return picture(16, 16, pixel)


def planks(x, y):
    if y in (0, 15):
        return "K"
    if y in (1, 14):
        return "q"
    return "K" if x % 5 == 4 else "b" if (x // 5 + y // 6) % 2 else "q"


def ground_tiles():
    path, mud = ground(3, "t", "T", 7), ground(4, "m", "M", 4)
    water = [["A" if y % 8 == 3 and 2 < (x + y // 8 * 7) % 16 < 8 else "a" for x in range(16)] for y in range(16)]
    flower = [[a if a != "." else b for a, b in zip(*rows)] for rows in zip(first.FLOWER, grass(9))]
    tiles = [grass(1), grass(2), joined(flower), joined(path)]
    tiles += [edge(path, kind, "T") for kind in ("top", "corner", "point")]
    tiles += [joined(mud)]
    tiles += [joined(water)] + [edge(water, kind, "M") for kind in ("top", "corner", "point")]
    tiles += [picture(16, 16, planks)]
    tiles += [edge(mud, kind, "M") for kind in ("top", "corner", "point")]
    return first.beside(tiles[:8]) + first.beside(tiles[8:])


def fence(left, right):
    """A rail that goes on to the left, to the right, or both, with a post in the middle."""

    def pixel(x, y):
        post = 6 <= x <= 9 and y >= 2
        if post:
            return "K" if x in (6, 9) or y in (2, 15) else "s" if x == 7 else "e"
        rail = (left if x < 6 else right) and (5 <= y <= 7 or 10 <= y <= 12)
        return "." if not rail else "K" if y in (7, 12) else "s" if y in (5, 10) else "e"

    return picture(16, 16, pixel)


def thing_tiles():
    solid = picture(16, 16, lambda x, y: "x" if x == y or x == 15 - y else ".")
    side = picture(16, 16, lambda x, y: "." if not 6 <= x <= 9 else "K" if x in (6, 9) else "s" if y % 8 < 2 else "e")
    floor = picture(16, 16, lambda x, y: "K" if y % 8 == 7 else "b" if x == (y // 8 * 8 + 3) % 16 else "q")
    wall = picture(16, 16, lambda x, y: "K" if y == 0 else "I" if (x * 5 + y * 3) % 23 == 0 else "i")
    low = picture(16, 16, lambda x, y: "b" if y > 10 else "K" if y == 10 else "I" if (x * 7 + y * 5) % 19 == 0 else "i")
    dark = picture(16, 16, lambda x, y: "n")
    rug = picture(16, 16, lambda x, y: "o" if y in (2, 13) else "K" if y in (0, 15) else "R" if (x + y) % 8 == 0 else "r")
    upper = [solid, fence(True, True), fence(False, True), fence(True, False), side, floor, wall, low]
    lower = [dark, rug] + [[EMPTY] * 16] * 6
    return first.beside(upper) + first.beside(lower)


def tree():
    noise = first.Noise(21)

    def pixel(x, y):
        dx, dy = (x - 15.5) / 14.5, (y - 16) / 15.5
        distance = dx * dx + dy * dy + noise.next(10) / 90
        if distance < 1:
            light = dx + dy * 1.4 + noise.next(10) / 14 - 0.35
            return "K" if distance > 0.93 else "L" if light < -0.7 else "l" if light < 0.45 else "k"
        if y > 28 and abs(x - 15.5) < 3.5 + max(0, y - 43):
            return "K" if abs(x - 15.5) > 2.5 + max(0, y - 43) or y == 47 else "e" if x < 16 else "E"
        return "."

    return picture(32, 48, pixel)


def pine():
    noise = first.Noise(22)

    def pixel(x, y):
        side = abs(x - 15.5)
        for top, bottom, width in ((0, 17, 8), (9, 28, 11), (19, 41, 14.5)):
            if top <= y < bottom and side <= (y - top + 1) / (bottom - top) * width:
                rim = side > (y - top + 1) / (bottom - top) * width - 1 or y == bottom - 1
                return "K" if rim else "l" if x < 14 and noise.next(3) else "k"
        if y >= 41 and side < 3:
            return "K" if side > 2 or y == 47 else "E"
        return "."

    return picture(32, 48, pixel)


def house():
    """Seen from the front. The windows are open, so that light can come out."""

    def pixel(x, y):
        side = abs(x - 47.5)
        if y < 40:
            if side > 30 + y * 0.45:
                return "." if not (60 < x < 70 and y < 22) else "K" if x in (61, 69) or y == 0 else "s"
            edge_ = side > 29 + y * 0.45 or y in (0, 39)
            return "K" if edge_ else "o" if y % 8 == 7 or (x + y // 8 * 5) % 10 == 0 and y % 8 > 3 else "r"
        if side > 43:
            return "."
        if side > 42 or y == 79:
            return "K"
        if side < 8.5 and y > 50:
            return "K" if side > 7 or y == 51 else "o" if (x, y) == (53, 66) else "q" if x % 4 else "b"
        for middle in (20, 75):
            wide, high = abs(x - middle), abs(y - 57)
            if wide <= 8 and high <= 7:
                return "K" if wide == 8 or high == 7 or wide == 0 or high == 0 else "Y"
        return "b" if y > 74 else "I" if (x * 7 + y * 5) % 31 == 0 else "i"

    return picture(96, 80, pixel)


SHEEP = [
    "................",
    "................",
    "................",
    "....KKKKKKK.....",
    "...KwwwwwwwKKK..",
    "..KwwwwwwwwwKKK.",
    ".KwwvwwwwwwwKHKK",
    ".KwwwwwwvwwwKHHK",
    ".KwwwwwwwwwwwKK.",
    ".KvwwwvwwwwwwK..",
    ".KvvwwwwwwvwvK..",
    "..KvvvvvvvvvK...",
    "...KKKKKKKKK....",
]
SHEEP_STAND = ["...KhK...KhK....", "...KhK...KhK....", "...KKK...KKK...."]
SHEEP_WALK = ["....KhK.KhK.....", "....KhK.KhK.....", "....KKK.KKK....."]

FARMER = [
    "................",
    ".....oooooo.....",
    "....oyyyyyyo....",
    "..oooooooooooo..",
    "....KffffffK....",
    "....KfKffKfK....",
    "....KffffffK....",
    "....KwwffwwK....",
    ".....KwwwwK.....",
    "....KrrrrrrK....",
    "...KrrJrrJrrK...",
    "..KrrKJrrJKrrK..",
    "..KrrKJJJJKrrK..",
    "..KrrKJJJJKrrK..",
    "..KffKJJJJKffK..",
    "...KKKJJJJKKK...",
    "....KjJJJJjK....",
    "....KjJKKJjK....",
    "....KjJKKJjK....",
    "....KjJKKJjK....",
    "....KjJKKJjK....",
    "...KbbbKKbbbK...",
    "...KbbbKKbbbK...",
    "...KKKKKKKKKK...",
]
HEART = [
    "................",
    "................",
    "..KKKK....KKKK..",
    ".KzzzzK..KzzzzK.",
    "KzzzzzzKKzzzzzzK",
    "KzzzzzzzzzzzzzzK",
    "KzzzzzzzzzzzzzzK",
    "KzzzzzzzzzzzzzzK",
    ".KzzzzzzzzzzzzK.",
    "..KzzzzzzzzzzK..",
    "...KzzzzzzzzK...",
    "....KzzzzzzK....",
    ".....KzzzzK.....",
    "......KzzK......",
    ".......KK.......",
    "................",
]


def fireplace():
    def pixel(x, y):
        side = abs(x - 15.5)
        if side < 9 and y > 12:
            if y > 26 and side < 7:
                return "e" if y % 3 else "K"
            return "n"
        return "K" if y in (0, 31) or side > 14.5 else "E" if y % 6 == 5 or (x + y // 6 * 5) % 10 == 0 else "s"

    return picture(32, 32, pixel)


def bed():
    def pixel(x, y):
        if x in (0, 23) or y in (0, 31):
            return "K"
        if y < 4 or x in (1, 22):
            return "b"
        if y < 12:
            return "v" if y == 11 else "w"
        return "J" if (x + y) % 8 == 0 or (x - y) % 8 == 0 else "j"

    return picture(24, 32, pixel)


def soft(size):
    """A white disc whose rim is cut into steps."""
    return picture(size, size, lambda x, y: "z" if (x - size / 2 + 0.5) ** 2 + (y - size / 2 + 0.5) ** 2 < size * size / 4 else ".")


def rounded(size, corner):
    def pixel(x, y):
        dx = max(corner - 0.5 - x, x - (size - corner - 0.5), 0)
        dy = max(corner - 0.5 - y, y - (size - corner - 0.5), 0)
        return "z" if dx * dx + dy * dy <= corner * corner else "."

    return picture(size, size, pixel)


def sheepdog(legs, bob=0):
    return recolor(first.dog(legs, bob), D="h", B="H")


def wolf(legs, bob=0):
    return recolor(first.dog(legs, bob), D="u", B="U", W="v", R="U")


def eyes():
    """Lies over the wolf, in a layer that is never dark."""
    rows = [list(EMPTY) for _ in range(16)]
    place = [(x, y) for y, row in enumerate(first.dog(first.STAND)) for x, c in enumerate(row) if c == "K" and row[x - 1] == "B" and 9 < x < 14 and y < 6]
    for x, y in place:
        rows[y][x] = "y"
    assert place
    return joined(rows)


def icon():
    dog = [row + "...." for row in sheepdog(first.STAND)]

    def pixel(x, y):
        if (x - 9.5) ** 2 + (y - 9.5) ** 2 >= 100:
            return "."
        found = dog[y - 2][x - 2] if 0 <= y - 2 < 16 and 0 <= x - 2 < 16 else "."
        moon = (x - 6) ** 2 + (y - 5) ** 2 < 8 and (x - 7.5) ** 2 + (y - 4) ** 2 >= 6
        return found if found != "." else "Y" if moon else "j" if y < 17 else "l"

    return picture(20, 20, pixel)


def main():
    ART.mkdir(exist_ok=True)
    legs = first

    def frames(draw):
        steps = [(legs.STAND, 0), (legs.STAND, 1), (legs.SPREAD, 0), (legs.MIDDLE, -1), (legs.CLOSED, -1), (legs.MIDDLE, 0)]
        return first.beside([draw(*step) for step in steps])

    pictures = {
        "ground": ground_tiles(),
        "things": thing_tiles(),
        "dog": frames(sheepdog),
        "wolf": frames(wolf),
        "eyes": eyes(),
        "sheep": first.beside([SHEEP + SHEEP_STAND, SHEEP[1:] + SHEEP_WALK + [EMPTY]]),
        "farmer": FARMER,
        "tree": tree(),
        "pine": pine(),
        "house": house(),
        "doghouse": first.house(),
        "fireplace": fireplace(),
        "bed": bed(),
        "heart": HEART,
        "dot": soft(8),
        "rounded": rounded(16, 5),
    }
    for name, rows in pictures.items():
        first.save(f"{name}.png", rows, folder=ART)
    first.save("icon.png", icon(), scale=26, folder=ART)


if __name__ == "__main__":
    main()
