"""Writes the prefabs and the scenes of the game. Only needed to change them, not to build or run the game.

Run it from anywhere: python samples/night_watch/tools/make_scenes.py
The farm and the forest need the prefabs of their maps, which make_maps.py explains.
"""

import importlib.util
import json
import pathlib

GAME = pathlib.Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("good_boy", GAME.parent / "good_boy/tools/make_scenes.py")
good_boy = importlib.util.module_from_spec(spec)
spec.loader.exec_module(good_boy)
from make_level import asset, script, tilemap  # noqa: E402  Found by the line above.
from make_maps import Noise  # noqa: E402

good_boy.GAME = GAME
PREFABS = good_boy.PREFABS
canvas, write = good_boy.canvas, good_boy.write

NIGHT = "#1B2340FF"
LIGHT = "#FFF0D6FF"
GOLD = "#FACE4AFF"
BOX = {"sprite": asset("art/rounded.png"), "border": [10, 10, 10, 10]}
FILL = {"horizontal": "stretch", "vertical": "stretch"}


def rounded(color):
    return ("UIImage", {**BOX, "tint": color})


def sprite(name, foot=0, **more):
    """`foot` is where the picture stands on the ground, below the position of the object."""
    properties = {"sprite": asset(f"art/{name}.png"), "layer": "world", **more}
    if foot:
        properties["sortOffset"] = [0, -foot]
    return ("SpriteRenderer", properties)


def light(color, radius, **more):
    return ("PointLight", {"color": color, "radius": radius, **more})


class Builder(good_boy.Builder):
    def text(self, name, parent, key, rect, **look):
        """A text that follows the language."""
        found = self.label(name, parent, "", rect, **{"color": LIGHT, **look})
        self.objects[-1]["components"].append({"id": self.id(), "type": "LocalizedText", "properties": {"key": key}})
        return found

    def button(self, name, parent, key, size=(340, 52)):
        colors = {"hoverTint": GOLD, "focusTint": GOLD, "pressedTint": "#CE8A22FF", "disabledTint": "#00000040"}
        found = self.element(name, parent, {"size": list(size)}, [rounded("#C8D4F0FF"), ("UIButton", colors)])
        self.text("Label", found, key, FILL, size=26, color=NIGHT)
        return found

    def nested(self, prefab, position=(0, 0), parent=None, name=None, overrides=(), added=(), values=None):
        found = self.instance(prefab, list(position), name=name, values=values)
        entry = self.objects[-1]
        if prefab in ("farm", "forest"):
            entry["prefab"]["asset"] = asset(f"maps/{prefab}.prefab")
        entry["prefab"]["overrides"] += overrides
        entry["prefab"]["added"] += added
        if parent:
            entry["parent"] = parent
        return found


def change(prefab, name, kind, **properties):
    """Overrides for a component of an object inside a prefab."""
    entry = next(item for item in PREFABS[prefab] if item["name"] == name)
    component = next(item["id"] for item in entry["components"] if item["type"] == kind)
    target = [] if entry is PREFABS[prefab][0] else [entry["id"]]
    return [{"target": target, "component": component, "property": key, "value": value} for key, value in properties.items()]


# --- Things of the world ---


def tree():
    scene = Builder()
    scene.add("Tree", [0, 0], [sprite("tree", pivot=[0.5, 0.05])])
    return scene.objects


def pine():
    scene = Builder()
    scene.add("Pine", [0, 0], [sprite("pine", pivot=[0.5, 0.05])])
    return scene.objects


def grove():
    """Two trees that stand close together, and are prefabs of their own."""
    scene = Builder()
    root = scene.add("Grove", [0, 0], [])
    scene.nested("pine", (-1, 0.15), root)
    scene.nested("tree", (1, -0.1), root, overrides=change("tree", "Tree", "SpriteRenderer", flipX=True))
    return scene.objects


def house():
    scene = Builder()
    root = scene.add("House", [0, 0], [sprite("house", pivot=[0.5, 0])])
    for name, x in (("Left window", -1.72), ("Right window", 1.72)):
        scene.add(name, [x, 1.1], [light("#FFC46BFF", 3.2, intensity=1.3)], parent=root)
    scene.add("Smoke", [1.1, 4.9], [("ParticleEmitter", {
        "sprite": asset("art/dot.png"), "rate": 2.5, "lifetime": [2.5, 4], "speed": [0.4, 0.7], "size": [0.3, 0.5],
        "direction": 80, "spread": 20, "sizeOverLife": [0.6, 2], "colors": ["#B8BCCC00", "#B8BCCC70", "#B8BCCC00"], "layer": "glow",
    })], parent=root)  # fmt: skip
    return scene.objects


def doghouse():
    scene = Builder()
    scene.add("Doghouse", [0, 0], [sprite("doghouse", pivot=[0.5, 0])])
    return scene.objects


def fireflies():
    scene = Builder()
    root = scene.add("Fireflies", [0, 0], [("ParticleEmitter", {
        "sprite": asset("art/dot.png"), "rate": 5, "lifetime": [2, 4], "speed": [0.2, 0.7], "size": [0.08, 0.13],
        "shape": "circle", "shapeSize": [6, 5], "spread": 360, "gravity": [0, 0.08], "blend": "add",
        "colors": ["#D8FF6A00", "#D8FF6AFF", "#D8FF6A20", "#D8FF6AFF", "#D8FF6A00"], "layer": "glow",
    })])  # fmt: skip
    scene.add("Light", [0, 0], [light("#B8E05AFF", 3.5, intensity=0.45)], parent=root)
    return scene.objects


def owl():
    scene = Builder()
    sound = {"clip": asset("sounds/owl.wav"), "positional": True, "playOnStart": False, "minDistance": 2, "maxDistance": 14}
    scene.add("Owl", [0, 0], [("AudioSource", sound), script("owl")])
    return scene.objects


def stream():
    scene = Builder()
    sound = {"clip": asset("sounds/stream.wav"), "positional": True, "loop": True, "volume": 0.6, "minDistance": 2}
    scene.add("Stream", [0, 0], [("AudioSource", {**sound, "playOnStart": True, "maxDistance": 11})])
    return scene.objects


def bark():
    """The ring that is seen when the dog barks. It removes itself."""
    scene = Builder()
    ring = {"burst": 24, "rate": 0, "loop": False, "duration": 0.1, "lifetime": [0.35, 0.45], "speed": [9, 9.5], "spread": 360}
    ring.update({"drag": 0.6, "size": [0.12, 0.2], "colors": ["#FFF0D6C0", "#FFF0D600"], "layer": "glow"})
    scene.add("Bark", [0, 0], [("ParticleEmitter", {"sprite": asset("art/dot.png"), **ring}), script("effect")])
    return scene.objects


def sheep():
    scene = Builder()
    voice = {"clip": asset("sounds/bleat.wav"), "positional": True, "playOnStart": False, "minDistance": 3, "maxDistance": 16}
    scene.add(
        "Sheep",
        [0, 0],
        [
            sprite("sheep", 0.4, region=[0, 0, 32, 32]),
            ("Animator", {"clip": asset("animations/sheep_idle.anim")}),
            ("AudioSource", voice),
            script("sheep"),
        ],
    )
    return scene.objects


def wolf():
    scene = Builder()
    voice = {"clip": asset("sounds/howl.wav"), "positional": True, "playOnStart": False, "minDistance": 3, "maxDistance": 18}
    root = scene.add(
        "Wolf",
        [0, 0],
        [
            sprite("wolf", 0.45, region=[0, 0, 32, 32]),
            ("Animator", {"clip": asset("animations/wolf_idle.anim")}),
            ("AudioSource", voice),
            script("wolf"),
        ],
    )
    # In a layer without light, so that they are seen before the wolf is.
    scene.add("Eyes", [0, 0], [("SpriteRenderer", {"sprite": asset("art/eyes.png"), "layer": "glow"})], parent=root)
    return scene.objects


def dog():
    scene = Builder()
    root = scene.add(
        "Dog",
        [0, 0],
        [
            sprite("dog", 0.45, region=[0, 0, 32, 32], material=asset("shaders/flash.material")),
            ("Animator", {"clip": asset("animations/dog_idle.anim")}),
            ("CharacterController", {"size": [0.6, 0.6], "offset": [0, -0.2], "hasGround": False}),
            ("AudioListener", {}),
            script("dog"),
        ],
    )
    dust = {"sprite": asset("art/dot.png"), "rate": 14, "lifetime": [0.3, 0.6], "speed": [0.2, 0.6], "size": [0.1, 0.2]}
    dust.update({"spread": 160, "sizeOverLife": [1, 2], "colors": ["#C0A88090", "#C0A88000"], "layer": "default", "order": 20})
    scene.add("Dust", [0, -0.42], [("ParticleEmitter", {**dust, "playOnStart": False})], parent=root)
    scene.add("Glow", [0, 0], [light("#A8B8E8FF", 3, intensity=0.5)], parent=root)
    scene.add("Lantern", [0, 0], [light("#FFC870FF", 6.5, intensity=1.25)], parent=root, active=False)
    return scene.objects


# --- Menus and what is shown during the game ---


def choices():
    """The buttons that the menu and the pause have in common."""
    scene = Builder()
    stack = {"spacing": 14}
    root = scene.add("Choices", [0, 0], [("UIRect", {"size": [340, 118]}), ("UIStack", stack), script("choices")])
    scene.button("Language", root, "language")
    scene.button("Sound", root, "sound")
    return scene.objects


def pause():
    scene = Builder()
    shade = ("UIImage", {"tint": "#00000090"})
    root = scene.add("Pause menu", [0, 0], [("UIRect", {}), canvas(10), shade, script("pause")], active=False, runWhilePaused=True)
    stack = {"spacing": 14, "padding": [28, 24, 28, 24], "fit": True}
    panel = scene.element("Panel", root, {"size": [400, 380]}, [rounded(NIGHT), ("UIStack", stack)])
    scene.text("Title", panel, "pause", {"size": [340, 48]}, size=40)
    first = scene.button("Resume", panel, "resume")
    scene.nested("choices", parent=panel)
    scene.button("Menu", panel, "menu")
    scene.objects[0]["components"][1]["properties"]["firstFocus"] = {"$object": first}
    return scene.objects


def talk():
    """What somebody says. The game waits until all of it was read."""
    scene = Builder()
    root = scene.add("Talk", [0, 0], [("UIRect", {}), canvas(5), script("talk")], active=False, runWhilePaused=True)
    place = {"vertical": "bottom", "offset": [0, 28], "size": [1000, 190]}
    panel = scene.element("Panel", root, place, [rounded(NIGHT)])
    top = {"horizontal": "stretch", "vertical": "top", "margins": [32, 0, 32, 0], "offset": [0, 18], "size": [0, 34]}
    scene.text("Speaker", panel, "farmer", top, size=28, align="left", color=GOLD)
    words = {**FILL, "margins": [32, 58, 190, 18]}
    scene.text("Words", panel, "farmer.1", words, size=26, align="left", verticalAlign="top", wrap=True)
    corner = scene.button("Next", panel, "next", (140, 46))
    scene.objects[-2]["components"][0]["properties"].update({"horizontal": "right", "vertical": "bottom", "offset": [22, 20]})
    scene.objects[0]["components"][1]["properties"]["firstFocus"] = {"$object": corner}
    return scene.objects


def display():
    """What the player sees during the game."""
    scene = Builder()
    root = scene.add("Display", [0, 0], [canvas(0, False), script("display")])
    corner = {"horizontal": "left", "vertical": "top", "offset": [24, 18], "size": [300, 34]}
    scene.label("Name", root, "", corner, size=28, align="left", color=LIGHT)
    for i in range(3):
        rect = {"horizontal": "left", "vertical": "top", "offset": [24 + 40 * i, 56], "size": [32, 32]}
        scene.element(f"Heart {i + 1}", root, rect, [("UIImage", {"sprite": asset("art/heart.png"), "tint": "#E0484AFF"})])
    corner = {"horizontal": "right", "vertical": "top", "offset": [24, 18], "size": [420, 34]}
    scene.text("Home", root, "home", corner, size=28, align="right")
    scene.text("Behind", root, "behind", {**corner, "offset": [24, 56]}, size=24, align="right", color=GOLD)
    line = {"horizontal": "stretch", "vertical": "bottom", "margins": [80, 0, 80, 0], "offset": [0, 40], "size": [0, 60]}
    scene.text("Message", root, "hint.house", line, size=28)
    scene.element("Shade", root, FILL, [("UIImage", {"tint": "#000000FF"})])
    return scene.objects


# --- Scenes ---


def camera(scene, **more):
    # 64 screen pixels for each unit at 720 lines, so that all pixels of the pictures have the same size.
    return scene.add("Camera", [0, 0], [("Camera", {"height": 11.25, "background": "#10131FFF", "effects": [asset("shaders/night.material")], **more})])


def place(name, size, moon, music):
    """The farm or the forest."""
    scene = Builder()
    scene.add("Level", [0, 0], [script("level")])
    level = scene.objects[0]["components"][0]
    changes = change(name, "Water", "Tilemap", material=asset("shaders/water.material"))
    if name == "farm":
        changes += change(name, "Fences", "Tilemap", renderLayer="world", order=0)
    grid = {"target": [], "component": {"id": scene.id(), "type": "NavGrid"}}
    world = scene.nested(name, name="Map", overrides=changes, added=[grid])
    player = scene.nested("dog", (5, 5))
    scene.add("Moon", [0, 0], [("AmbientLight", {"color": "#8FA4E8FF", "intensity": moon})])
    camera(scene, follow={"$object": player}, smoothTime=0.12, bounds=[0, 0, *size])
    scene.nested("display")
    level["properties"]["properties"] = {"music": asset(f"music/{music}.ogg")}
    scene.refer(level, map=world, dog=player, pauseMenu=scene.nested("pause"))
    return scene.objects


ROOM = """
                    
                    
    ############    
    ############    
    ____________    
    ____________    
    ____________    
    ___rrrr_____    
    ___rrrr_____    
    ____________    
         __         
                    
"""


def indoors():
    """Is loaded in addition to the farm, far to the right of it."""
    scene = Builder()
    dark, rug, floor, wall, low = 8, 9, 5, 6, 7
    rows = ROOM.strip("\n").split("\n")
    seen, solid = {}, {}
    for y, row in enumerate(reversed(rows)):
        for x, c in enumerate(row):
            seen[x, y] = {" ": dark, "#": low if y == 8 else wall, "_": floor, "r": rug}[c]
            if c in " #":
                solid[x, y] = 0
    root = scene.add("House inside", [100, 0], [("AmbientLight", {"color": "#FFD9A8FF", "intensity": 0.55})])
    tiles = asset("maps/things.tileset")
    scene.add("Floor", [0, 0], [tilemap(seen, tileset=tiles)], parent=root)
    scene.add("Solid", [0, 0], [tilemap(solid, tileset=tiles, opacity=0)], parent=root)

    def box(width, height, y):
        return ("BoxCollider", {"size": [width, height], "offset": [0, y]})

    fire = scene.add("Fireplace", [13, 7.9], [sprite("fireplace", pivot=[0.5, 0]), box(2, 0.8, 0.4)], parent=root)
    flames = {"sprite": asset("art/dot.png"), "rate": 26, "lifetime": [0.4, 0.8], "speed": [0.7, 1.3], "size": [0.15, 0.3]}
    flames.update({"shape": "box", "shapeSize": [0.7, 0.05], "sizeOverLife": [1, 0.2], "blend": "add", "layer": "glow"})
    flames["colors"] = ["#FFD060FF", "#FF8030C0", "#C0302000"]
    glow = light("#FF9A48FF", 6, intensity=1.2)
    scene.add("Fire", [0, 0.35], [("ParticleEmitter", flames), glow, script("flicker")], parent=fire)
    scene.add("Bed", [5, 6.2], [sprite("bed", pivot=[0.5, 0]), box(1.5, 1.4, 0.7)], parent=root)
    farmer = [sprite("farmer", pivot=[0.5, 0]), box(0.7, 0.5, 0.25), script("farmer")]
    person = scene.add("Farmer", [11.5, 5.4], farmer, parent=root)
    scene.add("House entry", [10, 2.6], [("MapObject", {"kind": "entry"})], parent=root)
    out = {"kind": "exit", "size": [2, 0.8], "properties": [{"name": "entry", "text": "From the house"}]}
    scene.add("House exit", [10, 1.4], [("MapObject", out)], parent=root)
    component = next(item for item in scene.objects if item["id"] == person)["components"][-1]
    scene.refer(component, talk=scene.nested("talk"))
    return scene.objects


def meadow(scene, sheep_at=()):
    """The picture behind the main menu and the ending."""
    noise = Noise(5)
    grass = {(x, y): (0, 1, 1, 0, 1, 0, 2)[noise.next(7)] for x in range(24) for y in range(14)}
    scene.add("Meadow", [-12, -7], [tilemap(grass, tileset=asset("maps/ground.tileset"))])
    if sheep_at:
        scene.nested("house", (-7.8, 0))
    else:
        scene.nested("grove", (-9.5, 1.5))
        scene.nested("grove", (-6.5, 3))
    scene.nested("pine", (7.5, 3.2))
    scene.nested("pine", (10, 1.2))
    scene.nested("doghouse", (6, -1.6))
    look = [sprite("dog", 0.45, region=[0, 0, 32, 32]), ("Animator", {"clip": asset("animations/dog_idle.anim")})]
    scene.add("Dog", [4.3, -2], look)
    for x, y in sheep_at:
        look = [sprite("sheep", 0.4, region=[0, 0, 32, 32], flipX=x > 2), ("Animator", {"clip": asset("animations/sheep_idle.anim")})]
        scene.add("Sheep", [x, y], look)
    scene.add("Lantern", [4.9, -1.8], [light("#FFC870FF", 5.5, intensity=1.2), script("flicker")])
    scene.nested("fireflies", (-6, -1))
    scene.nested("fireflies", (7, -3.5))
    scene.add("Moon", [0, 0], [("AmbientLight", {"color": "#8FA4E8FF", "intensity": 0.6})])
    camera(scene)


def menu():
    scene = Builder()
    meadow(scene)
    root = scene.add("Menu", [0, 0], [canvas(0), script("menu")])
    component = scene.objects[-1]["components"]
    scene.text("Title", root, "title", {"vertical": "top", "offset": [0, 40], "size": [1100, 110]}, size=96)
    column = {"offset": [0, -70], "size": [340, 420]}
    column = scene.element("Buttons", root, column, [("UIStack", {"spacing": 14, "fit": True})])
    scene.text("Question", column, "name.question", {"size": [340, 34]}, size=24)
    look = {"text": "", "color": NIGHT, "size": 26}
    field = ("UITextField", {"maxLength": 12, "caretColor": NIGHT})
    scene.element("Name", column, {"size": [340, 52]}, [rounded("#FFFFFFFF"), ("UIText", look), field])
    scene.objects[-1]["components"].append({"id": scene.id(), "type": "LocalizedText", "properties": {"key": "name.usual"}})
    new = scene.button("New game", column, "new")
    scene.button("Continue", column, "continue")
    scene.nested("choices", parent=column)
    scene.button("Quit", column, "quit")
    component[0]["properties"]["firstFocus"] = {"$object": new}
    return scene.objects


def ending():
    scene = Builder()
    meadow(scene, ((-3.5, -2.2), (-2.3, -3.1), (-1, -2.4), (0.4, -3.2), (2.2, -2.7)))
    root = scene.add("Ending", [0, 0], [canvas(0), script("ending")])
    component = scene.objects[-1]["components"]
    scene.text("Title", root, "ending.title", {"vertical": "top", "offset": [0, 40], "size": [1200, 80]}, size=60)
    scene.text("Words", root, "ending.words", {"vertical": "top", "offset": [0, 124], "size": [1100, 50]}, size=30)
    button = scene.button("Menu", root, "menu")
    scene.objects[-2]["components"][0]["properties"].update({"vertical": "bottom", "offset": [0, 36]})
    component[0]["properties"]["firstFocus"] = {"$object": button}
    return scene.objects


def main():
    for make in (tree, pine, grove, house, doghouse, fireflies, owl, stream, bark, sheep, wolf, dog, choices, pause, talk, display):
        PREFABS[make.__name__] = make()
        write(f"prefabs/{make.__name__}.prefab", "prefab", PREFABS[make.__name__])
    write("scenes/menu.scene", "scene", menu())
    write("scenes/house.scene", "scene", indoors())
    write("scenes/ending.scene", "scene", ending())
    for name, size, moon, music in (("farm", (40, 28), 0.55, "night"), ("forest", (64, 40), 0.32, "forest")):
        if not (GAME / f"maps/{name}.prefab").exists():
            print(f"maps/{name}.prefab does not exist yet, so its scene was not written")
            continue
        PREFABS[name] = json.loads((GAME / f"maps/{name}.prefab").read_text(encoding="utf-8"))["objects"]
        write(f"scenes/{name}.scene", "scene", place(name, size, moon, music))


if __name__ == "__main__":
    main()
