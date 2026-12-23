"""Writes the scenes of the sample from the pictures below. Only needed to change a level, not to build or run the game.

Run it from anywhere: python samples/platformer/tools/make_level.py
"""

import itertools
import json
import pathlib
import re

SCENES = pathlib.Path(__file__).resolve().parent.parent / "scenes"
CHUNK = 32

# '#' earth, '=' bricks, 'P' player, 'o' coin, 'H' doghouse, 'f' flower, 't' grass, 'c' cloud (two tiles wide).
# The last row is y = 0. Everything else is empty.
LEVEL = """
.............c.................c....................c...................c..............
....c.....................c...............c....................c.................c.....
...........................................................o............................
.......................................o.................=====..........................
.....................o................===.........o.................o.o..................
...................=====........o................===..............=======...............
...............o..................==.........o............o..............................
..............................o.........o.................................##.............
.....P...f....##..........t..###...........###........===...o..........o####...f....H..t.
##################..##########################...####......############################.
##################..##########################...####......############################.
##################..##########################...####......############################.
"""

HOME = """
......c...................c..........
...............c....................c
.....................................
.....................................
.....................................
.....................................
.....................................
.....................................
##..P...f....t........f.....H....t.##
#####################################
#####################################
#####################################
"""

GRASS, EARTH, STONES, BRICKS, FLOWER, TUFT, CLOUD = 0, 1, 2, 3, 4, 5, 6


class Scene:
    def __init__(self):
        self.objects = []
        self.next_id = 1

    def id(self):
        self.next_id += 1
        return f"{self.next_id - 1:016x}"

    def add(self, name, position, components, **more):
        entry = {"id": self.id(), "name": name, **more, "transform": {"position": position}, "components": []}
        for kind, properties in components:
            component = {"id": self.id(), "type": kind}
            if properties:
                component["properties"] = properties
            entry["components"].append(component)
        self.objects.append(entry)
        return entry["id"]


def asset(path):
    return {"path": "res://" + path}


def script(name):
    return ("Script", {"script": asset(f"scripts/{name}.lua")})


def as_text(chunk):
    """Groups repeated tiles, such as "31x3 -1 992x7"."""
    groups = [(tile, len(list(same))) for tile, same in itertools.groupby(chunk)]
    return " ".join(f"{count}x{tile}" if count > 1 else str(tile) for tile, count in groups)


def tilemap(cells, **properties):
    chunks = {}
    for (x, y), tile in cells.items():
        chunk = chunks.setdefault((x // CHUNK, y // CHUNK), [-1] * CHUNK * CHUNK)
        chunk[y % CHUNK * CHUNK + x % CHUNK] = tile
    named = {f"{x},{y}": as_text(chunk) for (x, y), chunk in sorted(chunks.items())}
    return ("Tilemap", {"tileset": asset("tiles.tileset"), **properties, "cells": named})


def build(picture, manager):
    rows = picture.strip().split("\n")
    at = {(x, len(rows) - 1 - y): c for y, row in enumerate(rows) for x, c in enumerate(row)}
    solid, scenery, coins = {}, {}, []
    for (x, y), c in at.items():
        if c == "#":
            stones = (x * 7 + y * 13) % 5 == 0
            solid[x, y] = GRASS if at.get((x, y + 1)) != "#" else STONES if stones else EARTH
        elif c == "=":
            solid[x, y] = BRICKS
        elif c == "f":
            scenery[x, y] = FLOWER
        elif c == "t":
            scenery[x, y] = TUFT
        elif c == "c":
            scenery[x, y], scenery[x + 1, y] = CLOUD, CLOUD + 1
        elif c == "o":
            coins.append((x, y))
        elif c == "P":
            player = (x, y)
        elif c == "H":
            house = (x, y)

    scene = Scene()
    scene.add(*manager)
    scene.add("Scenery", [0, 0], [tilemap(scenery, renderLayer="background")])
    scene.add("Ground", [0, 0], [tilemap(solid)])
    scene.add(
        "Doghouse",
        [house[0] + 0.5, house[1] + 1],
        [
            ("SpriteRenderer", {"sprite": asset("art/house.png"), "layer": "background"}),
            ("BoxCollider", {"layer": "pickup", "size": [0.6, 1], "offset": [0, -0.5], "isTrigger": True}),
            script("goal"),
        ],
    )
    for x, y in sorted(coins):
        scene.add(
            "Coin",
            [x + 0.5, y + 0.5],
            [
                ("SpriteRenderer", {}),
                ("Animator", {"clip": asset("animations/coin.anim")}),
                ("CircleCollider", {"layer": "pickup", "radius": 0.35, "isTrigger": True}),
                script("coin"),
            ],
        )
    player_id = scene.add(
        "Player",
        [player[0] + 0.5, player[1] + 0.5],
        [
            ("SpriteRenderer", {"order": 1}),
            ("Animator", {"clip": asset("animations/idle.anim")}),
            ("CharacterController", {"layer": "player", "size": [0.7, 0.9], "offset": [0, -0.05]}),
            script("player"),
        ],
    )
    scene.add(
        "Camera",
        [player[0], player[1]],
        [("Camera", {"height": 11, "background": "#7EC8E3FF", "follow": {"$object": player_id}, "followOffset": [0, 2]})],
    )
    return scene.objects


def write(name, objects):
    text = json.dumps({"format": "mutt.scene", "version": 2, "objects": objects}, indent=2)
    # One line for each list of numbers.
    text = re.sub(
        r"\[\s+([-\d.,\s]+?)\s+\]", lambda found: f"[{', '.join(part.strip() for part in found[1].split(','))}]", text
    )
    (SCENES / name).write_text(text + "\n", encoding="utf-8", newline="\n")


def main():
    SCENES.mkdir(exist_ok=True)
    write("level1.scene", build(LEVEL, ("Level", [0, 0], [script("level")])))
    write("home.scene", build(HOME, ("Trophies", [14, 9], [script("home")])))


if __name__ == "__main__":
    main()
