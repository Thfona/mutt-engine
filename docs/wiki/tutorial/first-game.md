# Your first game

In this tutorial you make a small level with a dog that runs and jumps. It takes about 30 minutes, and you do not need to know Mutt or Lua.

You need the editor. If you do not have it yet, [install Mutt](../install.md), and start `shepherd`.

You also need these two pictures. Click each of them with the right mouse button, and save it as a file with the name below it:

| ![A brown dog](images/dog.png) | ![Eight tiles with grass, earth, bricks, flowers, and a cloud](images/tiles.png) |
|---|---|
| `dog.png` | `tiles.png` |

If something goes wrong on the way, press **Ctrl+Z**. Almost everything can be undone.

## 1. Create a project

1. Click **New project...**.
2. Type a name, such as `First Game`.
3. Click **Browse...** and choose a folder. If the folder is not empty, the project gets a new one inside it.
4. Click **Create**.

The editor opens with a scene that has only a camera. These are the panels that you will use:

| Panel | Where | Shows |
|---|---|---|
| Hierarchy | Left | The objects of the scene |
| Scene | Middle | The scene itself |
| Inspector | Right | What you can change about the selected object |
| Tiles | Right, behind the Inspector | Tools for painting levels |
| Assets | Bottom | The files of the project |

In the Scene view, turn the mouse wheel to zoom, and drag with the middle mouse button to move around. If you get lost, select an object and press **F**.

## 2. Import the pictures

Open the folder with the two pictures in your file manager, and drag `dog.png` and `tiles.png` onto the window of the editor. Both appear in the Assets panel.

If dragging does not work on your system, copy the two files into the folder of the project. The editor finds them after a moment.

## 3. Make a tileset

A level is painted with tiles. A tileset says how a picture is cut into tiles, and which of them are solid.

1. Click `tiles.png` in the Assets panel.
2. Click **+** at the top of the Assets panel, at the bottom of the window, and choose **Tileset**. The Hierarchy on the left has a **+** as well, but that one adds objects to the scene. The name `tiles`, the picture, and the size of 32 by 32 pixels are already right.
3. Click **Create**.
4. Double-click `tiles.tileset`. The Tiles panel opens on its **Tileset** page.
5. Under **Collision**, click each of the four tiles in the upper row. They are now marked as solid, so the dog can stand on them.

## 4. Paint a level

The level itself is a **tilemap**: an object in the scene that you paint with the tiles of a tileset.

1. In the Tiles panel, open the **Paint** page.
2. Choose `res://tiles.tileset` from the list, and click **Create tilemap**.
3. Click the first tile, which has grass on top.
4. In the Scene view, drag from left to right to paint the ground, a little below the middle.
5. Click the second tile, and paint some earth below the grass.
6. Click the fourth tile, and paint two or three short platforms. Leave two empty rows between them and the grass, so that the dog fits below and can jump onto them.

To remove a tile, press **D** and click it. Press **B** to go back to painting. When you are done, press **Escape**.

![The painted level in the editor](images/level.png)

## 5. Add the dog

1. Drag `dog.png` from the Assets panel into the Scene view, and drop it a little above the ground. The new object is called `dog`, and it is selected.
2. Bring the **Inspector** to the front by clicking its tab.
3. Click **Add component** at the bottom of the Inspector, type `character`, and choose **Character Controller**. It lets the dog walk on solid tiles.
4. In the new Character Controller, set **Size** to `0.7` and `1`, so that it fits the dog. Double-click a number to type a new one.

## 6. Choose the keys

The game asks for actions, such as "jump", and not for keys. You decide which keys belong to an action.

1. Open **Edit > Project settings...**, and choose **Input** on the left.
2. Click **Add action**. Click its name, type `move`, and press **Enter**.
3. Click the arrow in front of `move`. Change **Type** to `axis`, and click **Add pair**. The pair already has the left and right arrow keys.
4. Click **Add action** again, and name this one `jump`.
5. Click the arrow in front of `jump`, click **Press a key**, and press the space bar.
6. Close the window with the **x** in its corner.

![The two actions in the project settings](images/input.png)

## 7. Write the script

1. In the Assets panel, open the folder `scripts` in the list on the left.
2. Click **+** at the top of the Assets panel, choose **Script**, name it `player`, and click **Create**.
3. Double-click `player.lua`. It opens in the program that your system uses for `.lua` files. If there is none, open the file with any text editor. It is in the folder `scripts` of your project.
4. Replace everything in the file with this, and save it:

```lua
local Player = {}

-- These appear in the Inspector.
Player.properties = {
    { "speed", 5, min = 0 },
    { "jump", 14, min = 0 },
}

local GRAVITY = 30

function Player:OnCreate()
    self.body = self:getComponent("CharacterController")
    self.sprite = self:getComponent("SpriteRenderer")
    self.velocity = Vec2.zero
end

-- Runs 60 times per second. dt is the time of one step.
function Player:OnFixedUpdate(dt)
    -- -1 is left, 1 is right, and 0 is neither.
    local direction = Input.axis("move")
    if direction ~= 0 then
        self.sprite.flipX = direction < 0
    end

    local up = self.velocity.y - GRAVITY * dt
    if self.body.grounded and Input.wasPressed("jump") then
        up = self.jump
    end

    -- The tiles stop the dog. What is left of its speed is kept for the next step.
    self.velocity = self.body:move(Vec2(direction * self.speed, up), dt).velocity
end

return Player
```

5. Back in the editor, click `dog` in the Hierarchy.
6. Click **Add component**, type `player`, and choose `res://scripts/player.lua`.

## 8. Play

1. Press **Ctrl+S** to save the scene.
2. Press **F5**. The game starts in the Game view.
3. Run with the left and right arrow keys, and jump with the space bar.
4. Press **Shift+Escape** to stop. If the dog falls off the end of the ground, stop and play again.

If the dog does not move, look at the **Log** panel. It shows mistakes in scripts, with the number of the line. If the keys do nothing and there is no mistake, click into the Game view, because only the panel in use gets the keyboard.

![The running game](images/game.png)

## 9. Let the camera follow

1. Click `Camera` in the Hierarchy.
2. In the Inspector, click the list next to **Follow**, and choose `dog`.
3. Change **Background** to the colour of a sky.
4. Save, and press **F5** again.

While the game runs, click `dog` in the Hierarchy, scroll down in the Inspector, and drag the number next to **Speed**. The dog gets faster at once. When you stop, the old number comes back. To keep a new one, change it while the game is stopped.

## 10. Run it without the editor

The program `whippet` runs a game without the editor:

```text
whippet --project <folder of your project>
```

It is in the same folder as the editor. To give the game to somebody else, [export](../manual/exporting.md) it.

## What next

- **Animate the dog.** `samples/platformer_editor/art/dog.png` has pictures of it running and jumping. Create an **Animation clip** from it in the Assets panel, and add an **Animator** to the dog.
- **Look at a finished level.** Open the [sample](../samples.md) `platformer_editor` in the editor. Everything in it was made with the same tools, and its `player.lua` has a better feeling jump.
- **See a complete game.** `samples/good_boy` has menus, three levels, music, and saves.
- **Look things up.** The [manual](../manual/README.md) has a page for each topic, and the [Lua reference](../reference/lua.md) lists everything that scripts can use.
- **Use C++.** `samples/cpp_module` is a project that adds its own component and builds its own editor.
