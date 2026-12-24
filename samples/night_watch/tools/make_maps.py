"""Writes the two maps and their tilesets in the format of the Tiled editor. Only needed to change a map, not to build or
run the game. The maps can also be opened and changed in Tiled itself.

Run it from anywhere: python samples/night_watch/tools/make_maps.py
Afterwards, choose Import again in the menu of maps/farm.prefab and maps/forest.prefab in the editor, or build the target
mutt_update_samples.
"""

import json
import math
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "platformer/tools"))
from make_art import Noise  # noqa: E402

MAPS = pathlib.Path(__file__).resolve().parent.parent / "maps"
TILE = 32

GRASS, GRASS_2, FLOWER, PATH, PATH_EDGE, PATH_CORNER, PATH_POINT, MUD = range(8)
WATER, WATER_EDGE, WATER_CORNER, WATER_POINT, BRIDGE, MUD_EDGE, MUD_CORNER, MUD_POINT = range(8, 16)
THINGS = 16  # the first tile of the second tileset
SOLID, FENCE, FENCE_LEFT, FENCE_RIGHT, FENCE_SIDE = range(THINGS, THINGS + 5)

MIRROR, UPSIDE_DOWN, SWAP = 0x80000000, 0x40000000, 0x20000000


def properties(values):
    kinds = {bool: "bool", int: "int", float: "float", str: "string"}
    return [{"name": name, "type": kinds[type(value)], "value": value} for name, value in values.items()]


def tileset(name, tiles):
    return {
        "columns": 8,
        "image": f"../art/{name}.png",
        "imageheight": 64,
        "imagewidth": 256,
        "margin": 0,
        "name": name,
        "spacing": 0,
        "tilecount": 16,
        "tiledversion": "1.11.0",
        "tileheight": TILE,
        "tiles": [{"id": tile, "properties": properties(values)} for tile, values in sorted(tiles.items())],
        "tilewidth": TILE,
        "type": "tileset",
        "version": "1.10",
    }


class Map:
    """Cells count from the bottom left, as in the engine. Tiled counts from the top left."""

    def __init__(self, width, height):
        self.width, self.height = width, height
        self.layers, self.objects = [], []

    def cells(self):
        return ((x, y) for y in range(self.height) for x in range(self.width))

    def layer(self, name, cells, **more):
        data = [0] * (self.width * self.height)
        for (x, y), tile in cells.items():
            number, flags = tile if isinstance(tile, tuple) else (tile, 0)
            data[(self.height - 1 - y) * self.width + x] = number + 1 + flags
        entry = {"data": data, "height": self.height, "id": len(self.layers) + 1, "name": name, "opacity": 1}
        entry.update({"type": "tilelayer", "visible": True, "width": self.width, "x": 0, "y": 0, **more})
        self.layers.append(entry)

    def object(self, name, x, y, kind="", size=None, **values):
        """The place is the middle. Without a size, it is a point."""
        width, height = size or (0, 0)
        entry = {"height": height * TILE, "id": len(self.objects) + 1, "name": name, "rotation": 0, "type": kind}
        entry.update({"visible": True, "width": width * TILE, "x": (x - width / 2) * TILE})
        entry["y"] = (self.height - y - height / 2) * TILE
        if not size:
            entry["point"] = True
        if values:
            entry["properties"] = properties(values)
        self.objects.append(entry)

    def write(self, name):
        places = {"draworder": "topdown", "id": len(self.layers) + 1, "name": "Places", "objects": self.objects}
        places.update({"opacity": 1, "type": "objectgroup", "visible": True, "x": 0, "y": 0})
        layers = [*self.layers, places]
        sets = [{"firstgid": 1, "source": "ground.tsj"}, {"firstgid": THINGS + 1, "source": "things.tsj"}]
        write(
            f"{name}.tmj",
            {
                "compressionlevel": -1,
                "height": self.height,
                "infinite": False,
                "layers": layers,
                "nextlayerid": len(layers) + 1,
                "nextobjectid": len(self.objects) + 1,
                "orientation": "orthogonal",
                "renderorder": "right-down",
                "tiledversion": "1.11.0",
                "tileheight": TILE,
                "tilesets": sets,
                "tilewidth": TILE,
                "type": "map",
                "version": "1.10",
                "width": self.width,
            },
        )


def write(name, content):
    MAPS.mkdir(exist_ok=True)
    text = json.dumps(content, indent=1)
    width = content.get("width")

    def rows(found):
        numbers = [part.strip() for part in found[1].split(",")]
        lines = [", ".join(numbers[i : i + width]) for i in range(0, len(numbers), width)]
        return "[" + ",\n    ".join(lines) + "]"

    text = re.sub(r"\[\s+([\d,\s]+?)\s+\]", rows, text)
    (MAPS / name).write_text(text + "\n", encoding="utf-8", newline="\n")


def outlined(cells, full, edge, corner, point):
    """Chooses the tile of each cell so that grass grows into it from the cells around it."""
    result = {}
    for x, y in cells:

        def open_(dx, dy):
            return (x + dx, y + dy) not in cells

        up, down, left, right = open_(0, 1), open_(0, -1), open_(-1, 0), open_(1, 0)
        if up + down + left + right == 1:
            flags = 0 if up else UPSIDE_DOWN if down else SWAP if left else SWAP | MIRROR
            result[x, y] = (edge, flags)
        elif (up or down) and (left or right) and up + down + left + right == 2:
            result[x, y] = (corner, (MIRROR if right else 0) | (UPSIDE_DOWN if down else 0))
        else:
            result[x, y] = full
            if not (up or down or left or right):
                for dx, dy in ((-1, 1), (1, 1), (-1, -1), (1, -1)):
                    if open_(dx, dy):
                        result[x, y] = (point, (MIRROR if dx > 0 else 0) | (UPSIDE_DOWN if dy < 0 else 0))
    return result


def grown(world, seed):
    noise = Noise(seed)
    return {cell: (GRASS, GRASS, GRASS, GRASS_2, GRASS_2, GRASS_2, GRASS_2, FLOWER)[noise.next(8)] for cell in world.cells()}


def distance(x, y, line):
    best = 1e9
    for (ax, ay), (bx, by) in zip(line, line[1:] or line):
        length = (bx - ax) ** 2 + (by - ay) ** 2
        along = max(0, min(1, ((x - ax) * (bx - ax) + (y - ay) * (by - ay)) / length)) if length else 0
        best = min(best, ((x - ax - along * (bx - ax)) ** 2 + (y - ay - along * (by - ay)) ** 2) ** 0.5)
    return best


def near(world, line, reach):
    return {(x, y) for x, y in world.cells() if distance(x + 0.5, y + 0.5, line) < reach}


def plant(world, places, noise):
    """A tree for each place, which covers two by two cells. Two side by side are a grove. Returns the solid cells."""
    solid = set()
    left = set(places)
    for x, y in sorted(places):
        if (x, y) not in left:
            continue
        left.discard((x, y))
        wide = 1
        if (x + 2, y) in left and noise.next(3) > 0:
            left.discard((x + 2, y))
            wide = 2
        name = "Grove" if wide == 2 else ("Tree", "Pine")[noise.next(2)]
        world.object(name, x + wide, y + 0.3, prefab=f"res://prefabs/{name.lower()}.prefab")
        for column in range(x, x + 2 * wide):
            solid.add((column, y))
            if (column // 2 * 2, y + 2) in places or y + 2 >= world.height:
                solid.add((column, y + 1))  # otherwise, one can walk behind the tree
    return solid


def farm():
    world = Map(40, 28)
    noise = Noise(12)
    path = near(world, [(9, 19), (9, 14), (40, 14)], 1.1) | near(world, [(27, 14), (27, 18)], 1.1)
    pond = {(x, y) for x, y in world.cells() if ((x - 6.5) / 4.2) ** 2 + ((y - 6.5) / 2.7) ** 2 < 1}
    pen = (22, 18, 31, 24)  # the cells of the fence: left, bottom, right, top
    fence = {}
    for x in range(pen[0] + 1, pen[2]):
        fence[x, pen[3]] = FENCE
        if x not in (26, 27):
            fence[x, pen[1]] = FENCE_RIGHT if x == 25 else FENCE_LEFT if x == 28 else FENCE
    for y in range(pen[1] + 1, pen[3]):
        fence[pen[0], y] = fence[pen[2], y] = FENCE_SIDE
    for y in (pen[1], pen[3]):
        fence[pen[0], y], fence[pen[2], y] = FENCE_LEFT, FENCE_RIGHT
    world.layer("Grass", grown(world, 3))
    world.layer("Path", outlined(path, PATH, PATH_EDGE, PATH_CORNER, PATH_POINT))
    world.layer("Water", outlined(pond, WATER, WATER_EDGE, WATER_CORNER, WATER_POINT))
    world.layer("Fences", fence)

    house = {(x, y) for x in range(6, 12) for y in range(20, 23)}
    kept = near(world, [(9, 19), (9, 14), (40, 14)], 2.5) | near(world, [(6.5, 6.5), (6.5, 6.5)], 5.5)
    kept |= near(world, [(27, 14), (27, 21)], 7) | near(world, [(6, 20), (15, 20)], 4) | near(world, [(33, 5), (28, 11)], 1.8)
    trees = set()
    for x in range(0, world.width, 2):
        for y in range(0, world.height, 2):
            rim = min(x, y, world.width - 2 - x, world.height - 2 - y) == 0
            corners = {(x + dx, y + dy) for dx in (0, 1) for dy in (0, 1)}
            if rim and not corners & path or not corners & kept and noise.next(5) == 0:
                trees.add((x, y))
    # The first sheep hides behind them.
    trees |= {(30, 2), (32, 2), (34, 2), (36, 4), (30, 6), (34, 6)}
    solid = plant(world, trees, noise) | house | {(13, 18), (14, 18)}
    solid |= {(39, y) for y in range(28)}  # the map changes just before it
    world.layer("Solid", {cell: SOLID for cell in solid}, visible=False)

    world.object("House", 9, 20, prefab="res://prefabs/house.prefab")
    world.object("Doghouse", 14, 18, prefab="res://prefabs/doghouse.prefab")
    world.object("Start", 14, 16.5, "entry")
    world.object("From the house", 9, 18.6, "entry")
    world.object("From the forest", 36.5, 14, "entry")
    world.object("House door", 9, 19.7, "door", (1, 0.8), scene="res://scenes/house.scene", entry="House entry")
    world.object("To the forest", 38.4, 14, "exit", (1.2, 4), scene="res://scenes/forest.scene", entry="From the farm")
    world.object("Pen", 27, 21.5, "pen", (7, 4))
    world.object("Sheep", 33.5, 5, prefab="res://prefabs/sheep.prefab", number=1)
    world.object("Fireflies", 7, 8, prefab="res://prefabs/fireflies.prefab")
    world.object("Owl", 18, 24, prefab="res://prefabs/owl.prefab")
    world.write("farm")


def forest():
    world = Map(64, 40)
    noise = Noise(7)

    def middle(y):
        return 27.5 + 1.6 * math.sin(y / 4)

    stream = {(x, y) for x, y in world.cells() if abs(x + 0.5 - middle(y)) < 2}
    ford = {(x, y) for x, y in world.cells() if 4 <= y <= 7 and abs(x + 0.5 - middle(y)) < 4}
    crossing = {(x, y) for x, y in stream if y in (20, 21)}
    ways = [
        [(0, 21), (14, 21), (36, 21), (45, 24), (57, 21)],
        [(14, 21), (15, 12), (22, 6), (38, 6), (41, 14), (42, 23)],
        [(12, 21), (10, 27), (12, 33)],
        [(45, 24), (42, 33)],
        [(38, 6), (50, 5), (57, 8)],
    ]
    path = set().union(*(near(world, way, 1.1) for way in ways)) - stream - ford
    path = {cell for cell in path if not (cell[0] in (24, 31) and cell[1] in (19, 22))}
    clearings = [((12, 33), 4), ((42, 33), 4), ((57, 21), 4), ((57, 8), 4), ((38, 7), 3), ((20, 9), 3), ((45, 24), 3)]
    kept = set().union(*(near(world, way, 2.2) for way in ways))
    kept |= set().union(*(near(world, [place, place], reach) for place, reach in clearings))
    puddles = near(world, [(20, 9), (20.5, 9)], 1.8) | near(world, [(42, 14), (42, 16)], 1.6)

    water = stream - ford
    world.layer("Grass", grown(world, 5))
    world.layer("Path", outlined(path - puddles, PATH, PATH_EDGE, PATH_CORNER, PATH_POINT))
    world.layer("Mud", outlined(ford | puddles, MUD, MUD_EDGE, MUD_CORNER, MUD_POINT))
    # The bridge has no water below it, because water is solid.
    shore = outlined(water, WATER, WATER_EDGE, WATER_CORNER, WATER_POINT)
    world.layer("Water", {cell: tile for cell, tile in shore.items() if cell not in crossing})
    world.layer("Bridge", {cell: BRIDGE for cell in crossing})

    trees = set()
    for x in range(0, world.width, 2):
        for y in range(0, world.height, 2):
            corners = {(x + dx, y + dy) for dx in (0, 1) for dy in (0, 1)}
            rim = min(x, y, world.width - 2 - x, world.height - 2 - y) == 0
            if corners & (stream | ford) or corners & kept and not (rim and not corners & path):
                continue
            if rim or noise.next(9) > 0:
                trees.add((x, y))
    solid = plant(world, trees, noise)
    solid |= {(x, y) for x, y in world.cells() if x in (0, 63) or y in (0, 39)}
    world.layer("Solid", {cell: SOLID for cell in solid}, visible=False)

    world.object("From the farm", 3, 21, "entry")
    world.object("To the farm", 1.6, 21, "exit", (1.2, 4), scene="res://scenes/farm.scene", entry="From the forest")
    left, right = min(x for x, _ in crossing), max(x for x, _ in crossing) + 1
    world.object("Bridge area", (left + right) / 2, 21, "bridge", (right - left, 2))
    for number, (x, y) in {2: (12, 34), 3: (42, 34), 4: (58, 21), 5: (58, 8)}.items():
        world.object("Sheep", x + 0.5, y + 0.5, prefab="res://prefabs/sheep.prefab", number=number)
    for x, y in ((36, 7), (47, 24), (50, 5), (41, 17)):
        world.object("Wolf", x + 0.5, y + 0.5, prefab="res://prefabs/wolf.prefab")
    for x, y in ((8, 26), (22, 14), (38, 29), (52, 15), (47, 9)):
        world.object("Owl", x, y, prefab="res://prefabs/owl.prefab")
    for y in (3, 13, 21, 29, 37):
        world.object("Stream", middle(y), y, prefab="res://prefabs/stream.prefab")
    for x, y in ((12, 31), (42, 31), (55, 22), (56, 10), (20, 10)):
        world.object("Fireflies", x, y, prefab="res://prefabs/fireflies.prefab")
    world.write("forest")


def main():
    water = {"solid": True}
    mud = {tile: {"cost": 3} for tile in (MUD, MUD_EDGE, MUD_CORNER, MUD_POINT)}
    write("ground.tsj", tileset("ground", {**mud, **{tile: water for tile in range(WATER, BRIDGE)}}))
    write("things.tsj", tileset("things", {tile - THINGS: {"solid": True} for tile in range(SOLID, FENCE_SIDE + 1)}))
    farm()
    forest()


if __name__ == "__main__":
    main()
