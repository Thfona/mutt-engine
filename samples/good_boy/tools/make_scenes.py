"""Writes the scenes and prefabs of the game from the pictures below. Only needed to change a level, not to build or
run the game.

Run it from anywhere: python samples/good_boy/tools/make_scenes.py
"""

import json
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "platformer/tools"))
from make_level import Scene, asset, script, tilemap  # noqa: E402

GAME = pathlib.Path(__file__).resolve().parent.parent
GRASS, EARTH, STONES, BRICKS, RISING, FALLING, PLANKS, SPIKES, FLOWER, TUFT, CLOUD = range(11)
SKY = "#7EC8E3FF"
INK = "#3B261EFF"

# '#' earth, '/' and '\' slopes, '=' bricks, '-' planks to jump through, '^' spikes, 'P' player, 'o' bone,
# 'H' doghouse, 'f' flower, 't' grass, 'c' cloud (two tiles wide). The last row is y = 0. Everything else is empty.
# Each platform has the cell of its middle, how far it travels, and its speed.
LEVELS = [
    (
        "The garden",
        r"""
....c..............c................c...............c............c..........
............c................c..............c................c..............
............................................................................
.......................................o.o..................................
......................................-----.................................
.......................o...........o..........................o.............
...................../###\.........===....................../##\............
..P..f...o..o..t..../#####\..t........o..^^..f....o......../####\.f...H..t..
#############################...############################################
#############################...############################################
#############################...############################################
""",
        [],
    ),
    (
        "The river",
        r"""
......c.............c..................c...............c..............c......
..c............c..............c................c..................c..........
.............................................................................
.............................................................................
............................o...................o...............o............
..............o...........................o..................................
........................./###\................-----............/#\...........
..P.f.................../#####\..t.^.f...---................t./###\...f.H.t..
#########............##################...................###################
#########............##################...................###################
#########............##################...................###################
""",
        [((10, 2), (8, 0), 3), ((52, 2), (4, 0), 2)],
    ),
    (
        "The hills",
        r"""
..........c..............c..............c.................c..........c..........
...c.............c..............c.................c.........................c...
...............................................................o................
.........................................o........o.............................
............................................................./###\..............
.....................o...............t..^^..o.............../#####\...f..H.t....
.................................../#########...........--######################
..................../##\........../##########.............######################
..P..t...o........./####\.f....../###########.............######################
##############...############..##############.............######################
##############...############..##############.............######################
##############...############..##############.............######################
""",
        [((46, 5), (8, 0), 2.5)],
    ),
]


class Builder(Scene):
    """Adds UI elements and instances of prefabs to the scenes of the first sample."""

    def element(self, name, parent, rect, components=(), **more):
        place = {"parent": parent} if parent else {}
        return self.add(name, [0, 0], [("UIRect", rect), *components], **place, **more)

    def label(self, name, parent, text, rect, **text_properties):
        properties = {"text": text, "color": INK, **text_properties}
        return self.element(name, parent, rect, [("UIText", properties)])

    def button(self, name, parent, text, size=(320, 52), **more):
        image = {"sprite": asset("art/rounded.png"), "border": [10, 10, 10, 10], "tint": "#FFF0D6FF"}
        colors = {"hoverTint": "#FACE4AFF", "focusTint": "#FACE4AFF", "pressedTint": "#CE8A22FF", "disabledTint": "#00000040"}
        found = self.element(name, parent, {"size": list(size)}, [("UIImage", image), ("UIButton", {**colors, **more})])
        self.label("Label", found, text, {"horizontal": "stretch", "vertical": "stretch"}, size=26)
        return found

    def panel(self, parent, size, spacing=14):
        """A box in the middle of the screen that puts its contents in a column."""
        image = {"sprite": asset("art/rounded.png"), "border": [10, 10, 10, 10], "tint": "#7EC8E3FF"}
        stack = {"spacing": spacing, "padding": [28, 24, 28, 24], "fit": True}
        return self.element("Panel", parent, {"size": list(size)}, [("UIImage", image), ("UIStack", stack)])

    def instance(self, prefab, position, name=None, values=None):
        """`values` are properties of the script on the root."""
        root = PREFABS[prefab][0]
        changes = []
        if values:
            component = next(c["id"] for c in root["components"] if c["type"] == "Script")
            for key, value in values.items():
                changes.append({"target": [], "component": component, "property": f"properties.{key}", "value": value})
        found = self.id()
        self.objects.append(
            {
                "id": found,
                "name": name or root["name"],
                "transform": {"position": position},
                "prefab": {"asset": asset(f"prefabs/{prefab}.prefab"), "overrides": changes, "added": [], "removed": []},
            }
        )
        return found

    def refer(self, component, **properties):
        """Fills in references to objects that were added later."""
        component.setdefault("properties", {}).setdefault("properties", {}).update(
            {name: {"$object": found} for name, found in properties.items()}
        )


def canvas(order, modal=True):
    return ("Canvas", {"order": order, **({"modal": True} if modal else {})})


def bone():
    scene = Builder()
    scene.add(
        "Bone",
        [0, 0],
        [
            ("SpriteRenderer", {"sprite": asset("art/bone.png")}),
            ("CircleCollider", {"layer": "pickup", "radius": 0.45, "isTrigger": True}),
            script("bone"),
        ],
    )
    return scene.objects


def platform():
    scene = Builder()
    scene.add(
        "Platform",
        [0, 0],
        [
            ("SpriteRenderer", {"sprite": asset("art/platform.png")}),
            ("Rigidbody", {"bodyType": "kinematic"}),
            ("BoxCollider", {"size": [3, 0.5], "oneWay": True}),
            script("platform"),
        ],
    )
    return scene.objects


def display():
    """What the player sees during a level."""
    scene = Builder()
    root = scene.add("Display", [0, 0], [canvas(0, False), script("display")])
    bar = {"horizontal": "left", "vertical": "top", "offset": [24, 20], "size": [240, 32]}
    box = {"sprite": asset("art/rounded.png"), "border": [10, 10, 10, 10]}
    back = scene.element("Health", root, bar, [("UIImage", {**box, "tint": "#3B261EFF"})])
    inside = {"horizontal": "stretch", "vertical": "stretch", "margins": [5, 5, 5, 5]}
    scene.element("Bar", back, inside, [("UIImage", {"tint": "#D6403AFF"})])
    corner = {"horizontal": "right", "vertical": "top", "offset": [24, 20], "size": [220, 36]}
    row = scene.element("Bones", root, corner)
    scene.element("Picture", row, {"horizontal": "left", "size": [36, 36]}, [("UIImage", {"sprite": asset("art/bone.png")})])
    count = {"horizontal": "stretch", "vertical": "stretch", "margins": [44, 0, 0, 0]}
    scene.label("Count", row, "0 / 0", count, size=30, align="left")
    scene.label("Title", root, "", {"vertical": "top", "offset": [0, 20], "size": [600, 36]}, size=30)
    return scene.objects


def pause():
    scene = Builder()
    shade = ("UIImage", {"tint": "#00000080"})
    root = scene.add("Pause menu", [0, 0], [("UIRect", {}), canvas(10), shade, script("pause")], active=False, runWhilePaused=True)
    panel = scene.panel(root, [380, 300])
    scene.label("Title", panel, "Paused", {"size": [320, 48]}, size=40)
    first = scene.button("Resume", panel, "Go on")
    scene.button("Restart", panel, "Start again")
    scene.button("Options", panel, "Options")
    scene.button("Menu", panel, "Main menu")
    scene.objects[0]["components"][1]["properties"]["firstFocus"] = {"$object": first}
    return scene.objects


def options():
    scene = Builder()
    shade = ("UIImage", {"tint": "#00000080"})
    root = scene.add("Options", [0, 0], [("UIRect", {}), canvas(20), shade, script("options")], active=False, runWhilePaused=True)
    panel = scene.panel(root, [620, 660], spacing=9)
    scene.label("Title", panel, "Options", {"size": [560, 44]}, size=40)
    first = None

    def row(name, text):
        found = scene.element(name, panel, {"size": [560, 44]}, [("UIStack", {"direction": "row", "spacing": 10})])
        scene.label("Name", found, text, {"size": [250, 44]}, size=26, align="left")
        return found

    for name, text in (("Music", "Music"), ("Effects", "Sounds")):
        found = row(name, text)
        less = scene.button("Less", found, "-", (44, 44))
        first = first or less
        back = scene.element("Volume", found, {"size": [192, 28]}, [("UIImage", {"tint": INK})])
        inside = {"horizontal": "stretch", "vertical": "stretch", "margins": [4, 4, 4, 4]}
        scene.element("Bar", back, inside, [("UIImage", {"tint": "#70C45CFF"})])
        scene.button("More", found, "+", (44, 44))
    for name, text in (("Fullscreen", "Full screen"), ("Vertical sync", "Vertical sync"), ("Frame limit", "Frame limit")):
        scene.button("Switch", row(name, text), "", (300, 44))
    for name, text in (("Left", "Run left"), ("Right", "Run right"), ("Jump", "Jump"), ("Pad jump", "Jump (gamepad)")):
        scene.button("Key", row(name, text), "", (300, 44))
    scene.button("Reset", panel, "Use the usual keys", (560, 44))
    scene.button("Back", panel, "Back", (560, 44))
    scene.objects[0]["components"][1]["properties"]["firstFocus"] = {"$object": first}
    return scene.objects


PREFABS = {}


def cells(picture):
    rows = picture.strip("\n").split("\n")
    width = max(len(row) for row in rows)
    return {(x, len(rows) - 1 - y): c for y, row in enumerate(rows) for x, c in enumerate(row)}, width, len(rows)


def terrain(at):
    """Returns the tiles that can be touched, and those that are only seen."""
    solid, scenery = {}, {}
    for (x, y), c in at.items():
        if c == "#":
            stones = (x * 7 + y * 13) % 5 == 0
            covered = at.get((x, y + 1), ".") in "#/\\"
            solid[x, y] = GRASS if not covered else STONES if stones else EARTH
        elif c in "/\\":
            step = 1 if c == "/" else -1
            assert at[x, y - 1] in "#" and at[x + step, y] == "#" and at[x - step, y] not in "#=", (x, y)
            solid[x, y] = RISING if c == "/" else FALLING
        elif c in "=-^":
            solid[x, y] = {"=": BRICKS, "-": PLANKS, "^": SPIKES}[c]
        elif c in "ft":
            scenery[x, y] = FLOWER if c == "f" else TUFT
        elif c == "c":
            scenery[x, y], scenery[x + 1, y] = CLOUD, CLOUD + 1
    return solid, scenery


def level(title, picture, platforms):
    at, width, height = cells(picture)
    solid, scenery = terrain(at)
    scene = Builder()
    scene.add("Level", [0, 0], [script("level")])
    manager = scene.objects[0]["components"][0]
    manager["properties"]["properties"] = {"title": title}
    scene.add("Scenery", [0, 0], [tilemap(scenery, renderLayer="background")])
    scene.add("Ground", [0, 0], [tilemap(solid)])
    (house,) = (cell for cell, c in at.items() if c == "H")
    scene.add(
        "Doghouse",
        [house[0] + 0.5, house[1] + 1],
        [
            ("SpriteRenderer", {"sprite": asset("art/house.png"), "layer": "background"}),
            ("BoxCollider", {"layer": "pickup", "size": [0.6, 1], "offset": [0, -0.5], "isTrigger": True}),
            script("goal"),
        ],
    )
    for x, y in sorted(cell for cell, c in at.items() if c == "o"):
        scene.instance("bone", [x + 0.5, y + 0.5])
    for (x, y), travel, speed in platforms:
        scene.instance("platform", [x + 0.5, y + 0.75], values={"travel": list(travel), "speed": speed})
    (start,) = (cell for cell, c in at.items() if c == "P")
    player = scene.add(
        "Player",
        [start[0] + 0.5, start[1] + 0.5],
        [
            ("SpriteRenderer", {"order": 1}),
            ("Animator", {"clip": asset("animations/idle.anim")}),
            ("CharacterController", {"layer": "player", "size": [0.7, 0.9], "offset": [0, -0.05]}),
            script("player"),
        ],
    )
    camera = {"height": 11, "background": SKY, "follow": {"$object": player}, "followOffset": [0, 1.5]}
    camera.update({"smoothTime": 0.12, "bounds": [0, 0, width, height + 2]})
    scene.add("Camera", [start[0], start[1]], [("Camera", camera)])
    scene.instance("display", [0, 0])
    scene.refer(manager, pauseMenu=scene.instance("pause", [0, 0]))
    scene.refer(manager, options=scene.instance("options", [0, 0]))
    return scene.objects


SMALL = r"""
.......c................c.......
..........c.........c...........
................................
................................
................................
................................
................................
......f..t.....f.....t.H..f.....
################################
################################
################################
################################
################################
"""


def small_world(scene, dog):
    """The picture behind the main menu and the ending."""
    at, _, _ = cells(SMALL)
    solid, scenery = terrain(at)
    scene.add("Scenery", [-16, -8], [tilemap(scenery, renderLayer="background")])
    scene.add("Ground", [-16, -8], [tilemap(solid)])
    scene.add("Doghouse", [7.5, -2], [("SpriteRenderer", {"sprite": asset("art/house.png"), "layer": "background"})])
    scene.add("Dog", dog, [("SpriteRenderer", {}), ("Animator", {"clip": asset("animations/idle.anim")})])
    # 64 screen pixels for each unit at 720 lines, so that all pixels of the pictures have the same size.
    scene.add("Camera", [0, 0], [("Camera", {"height": 11.25, "background": SKY})])


def menu():
    scene = Builder()
    small_world(scene, [-7.5, -2.5])
    root = scene.add("Menu", [0, 0], [canvas(0), script("menu")])
    component = scene.objects[-1]["components"]
    title = {"vertical": "top", "offset": [0, 60], "size": [900, 110]}
    scene.label("Title", root, "Good Boy", title, size=104)
    column = scene.element(
        "Buttons", root, {"offset": [0, -60], "size": [340, 300]}, [("UIStack", {"spacing": 14, "fit": True})]
    )
    first = scene.button("Continue", column, "Go on")
    scene.button("New game", column, "New game")
    scene.button("Options", column, "Options")
    scene.button("Quit", column, "Quit")
    component[0]["properties"]["firstFocus"] = {"$object": first}
    scene.refer(component[1], options=scene.instance("options", [0, 0], name="Options menu"))
    return scene.objects


def ending():
    scene = Builder()
    small_world(scene, [5.5, -2.5])
    root = scene.add("Ending", [0, 0], [canvas(0), script("ending")])
    component = scene.objects[-1]["components"]
    scene.label("Title", root, "What a good boy!", {"vertical": "top", "offset": [0, 90], "size": [1200, 80]}, size=68)
    scene.label("Bones", root, "", {"offset": [0, 60], "size": [900, 50]}, size=36)
    button = scene.button("Menu", root, "Main menu")
    component[0]["properties"]["firstFocus"] = {"$object": button}
    return scene.objects


def write(name, kind, objects):
    text = json.dumps({"format": f"mutt.{kind}", "version": 2, "objects": objects}, indent=2, ensure_ascii=False)
    # One line for each list of numbers.
    text = re.sub(
        r"\[\s+([-\d.,\s]+?)\s+\]", lambda found: f"[{', '.join(part.strip() for part in found[1].split(','))}]", text
    )
    path = GAME / name
    path.parent.mkdir(exist_ok=True)
    path.write_text(text + "\n", encoding="utf-8", newline="\n")


def main():
    for make in (bone, platform, display, pause, options):
        PREFABS[make.__name__] = make()
        write(f"prefabs/{make.__name__}.prefab", "prefab", PREFABS[make.__name__])
    for number, (title, picture, platforms) in enumerate(LEVELS, 1):
        write(f"scenes/level{number}.scene", "scene", level(title, picture, platforms))
    write("scenes/menu.scene", "scene", menu())
    write("scenes/ending.scene", "scene", ending())


if __name__ == "__main__":
    main()
