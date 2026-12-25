"""Draws every image of the sample. Only needed to change the art, not to build or run the game.

Run it from anywhere: python samples/platformer/tools/make_art.py
"""

import pathlib
import struct
import zlib

ART = pathlib.Path(__file__).resolve().parent.parent / "art"
TUTORIAL = pathlib.Path(__file__).resolve().parents[3] / "docs/wiki/tutorial/images"

PALETTE = {
    ".": (0, 0, 0, 0),
    "K": (59, 38, 30, 255),  # outline
    "D": (122, 72, 42, 255),  # dark fur
    "B": (184, 118, 66, 255),  # fur
    "W": (255, 240, 214, 255),  # light fur
    "R": (214, 64, 58, 255),  # collar
    "g": (74, 158, 74, 255),  # grass
    "G": (112, 196, 92, 255),
    "e": (138, 92, 60, 255),  # earth
    "E": (116, 74, 48, 255),
    "s": (164, 122, 88, 255),  # stone
    "y": (250, 206, 74, 255),  # gold
    "Y": (255, 238, 150, 255),
    "o": (206, 138, 34, 255),
    "c": (255, 255, 255, 255),  # cloud
    "C": (214, 236, 246, 255),
    "p": (240, 120, 160, 255),  # petal
    "b": (120, 64, 44, 255),  # planks
    "q": (150, 84, 56, 255),
    "r": (190, 60, 56, 255),  # roof
    "n": (40, 26, 24, 255),  # inside
}

HEAD = [
    ".........KKKKK..",
    "........KDDBBBK.",
    ".K......KDDBKBKK",
    "KBK.....KDDBBWWK",
    "KBK.....KDDBWWWK",
    ".KBK....KKDBBWK.",
]
BODY = [
    ".KBKKKKKKRRRRK..",
    "..KBBBBBBRRRRK..",
    "..KBBBBBBBBBBK..",
    "..KBBBBBBBBWWK..",
    "..KBBWWWWWWWWK..",
]
STAND = ["..KBKKKKKKKBBK..", "..KBK.....KBBK..", "..KWK.....KWWK.."]
SPREAD = ["..KBKKKKKKKBBK..", ".KBK.......KBBK.", ".KWK.......KWWK."]
MIDDLE = ["..KBKKKKKKKBBK..", "...KBK...KBBK...", "...KWK...KWWK..."]
CLOSED = ["..KKBKKKKKBBKK..", "....KBK.KBBK....", "....KWK.KWWK...."]
LEAP = [".KBKKKKKKKKKBBK.", "KWK.........KWWK", "................"]
EMPTY = "................"


def dog(legs, bob=0):
    rows = [EMPTY, EMPTY] + HEAD + BODY + legs
    if bob > 0:  # the head goes down
        rows = [EMPTY, EMPTY, EMPTY] + HEAD[:-1] + ["." + HEAD[-1][1:]] + BODY[1:] + legs
    if bob < 0:  # everything goes up
        rows = rows[1:] + [EMPTY]
    return rows


def coin(half_width):
    rows = []
    for y in range(16):
        row = ""
        for x in range(16):
            dx, dy = (x - 7.5) / half_width, (y - 7.5) / 5.5
            distance = dx * dx + dy * dy
            if distance > 1:
                row += "."
            elif distance > 0.62:
                row += "o"
            else:
                row += "Y" if dx + dy < -0.45 else "y"
        rows.append(row)
    return rows


class Noise:
    """The same numbers on every machine and version of Python."""

    def __init__(self, seed):
        self.state = seed

    def next(self, limit):
        self.state = (self.state * 1103515245 + 12345) % (1 << 31)
        return (self.state >> 12) % limit


def earth(seed, grass):
    noise = Noise(seed)
    rows = [["E" if noise.next(6) == 0 else "e" for _ in range(16)] for _ in range(16)]
    for _ in range(3):
        x, y = noise.next(14), 6 + noise.next(9)
        rows[y][x] = rows[y][x + 1] = "s"
    if grass:
        for x in range(16):
            depth = 3 + noise.next(3)
            for y in range(depth):
                rows[y][x] = "G" if y < 2 else "g"
    return ["".join(row) for row in rows]


def bricks():
    rows = []
    for y in range(16):
        row = ""
        for x in range(16):
            shift = 0 if (y // 5) % 2 == 0 else 4
            line = y % 5 == 4 or (x + shift) % 8 == 7
            row += "E" if line or y == 15 else ("s" if y % 5 == 0 else "e")
        rows.append(row)
    return rows


FLOWER = [EMPTY] * 8 + [
    ".......pp.......",
    "......pyyp......",
    "......pyyp......",
    ".......pp.......",
    ".......g........",
    ".....G.g.G......",
    "......GgG.......",
    ".......g........",
]
TUFT = [EMPTY] * 11 + [
    "...G......G.....",
    "...G.G...G...G..",
    "..gG.G..gG..G...",
    "...ggGg..ggGg...",
    "...gggg..gggg...",
]
CLOUD = [
    "................................",
    "................................",
    "................................",
    "............ccccc...............",
    "..........ccccccccc.............",
    ".........ccccccccccc............",
    ".....cccccccccccccccc..cccc.....",
    "....ccccccccccccccccccccccccc...",
    "...cccccccccccccccccccccccccccc.",
    "..ccccccccccccccccccccccccccccc.",
    "..cccccccccccccccccccccccccccccc",
    "..CccccccccccccccccccccccccccccC",
    "...CCCCCCCCCCCCCCCCCCCCCCCCCCCC.",
    "................................",
    "................................",
    "................................",
]


def house():
    rows = []
    for y in range(32):
        row = ""
        for x in range(32):
            side = abs(x - 15.5)
            roof = 2 + side * 0.85
            door = side < 6 and y > 20 or side * side + (y - 20) ** 2 < 36
            if y < roof - 0.5:
                row += "."
            elif y < roof + 3.5:
                row += "r"
            elif side > 12.5:
                row += "."
            elif door:
                row += "n"
            else:
                row += "K" if side > 11.5 else ("b" if y % 5 == 0 else "q")
        rows.append(row)
    return rows


def beside(pictures):
    return ["".join(parts) for parts in zip(*pictures)]


def save(name, rows, scale=2, folder=ART):
    width = len(rows[0])
    assert all(len(row) == width for row in rows), name
    data = b""
    for row in rows:
        line = b"\0" + b"".join(bytes(PALETTE[c]) * scale for c in row)
        data += line * scale

    def chunk(kind, content):
        return struct.pack(">I", len(content)) + kind + content + struct.pack(">I", zlib.crc32(kind + content))

    header = struct.pack(">IIBBBBB", width * scale, len(rows) * scale, 8, 6, 0, 0, 0)
    (folder / name).write_bytes(
        b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(data, 9)) + chunk(b"IEND", b"")
    )


def main():
    ART.mkdir(exist_ok=True)
    # Two frames standing, four running, and one jumping.
    save(
        "dog.png",
        beside([dog(STAND), dog(STAND, 1), dog(SPREAD), dog(MIDDLE, -1), dog(CLOSED, -1), dog(MIDDLE), dog(LEAP)]),
    )
    save("coin.png", beside([coin(5.5), coin(4), coin(1.5), coin(4)]))
    save("house.png", house())
    top = beside([earth(1, True), earth(2, False), earth(7, False), bricks()])
    bottom = beside([FLOWER, TUFT, CLOUD])
    save("tiles.png", top + bottom)
    # The tutorial begins with a dog that does not move its legs.
    save("dog.png", dog(STAND), folder=TUTORIAL)
    save("tiles.png", top + bottom, folder=TUTORIAL)


if __name__ == "__main__":
    main()
