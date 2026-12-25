# Mutt Engine Specifications

These specs describe how the engine will meet the requirements in the [SRS](../2D_Game_Engine_SRS.md). Each module is named after a dog breed. Put them together and you get a mutt.

| Read this | For |
|---|---|
| [mutt.md](mutt.md) | Architecture: dependencies, frame order, threading, conventions, build |
| The module specs below | What each module does and how it behaves |
| [lua-api.md](lua-api.md) | What scripts can use in M0, and what M1 and M2 add. The [Lua reference](../wiki/reference/lua.md) has everything |
| [traceability.md](traceability.md) | Which module owns each requirement |

## The pack

| Module | Responsibility | Why this breed | First needed |
|---|---|---|---|
| [Basenji](basenji.md) | Base types, math, handles, jobs | One of the oldest breeds, and barkless: this module never logs | M0 |
| [Beagle](beagle.md) | Logging, statistics, profiling, debug drawing | Loud, with a nose for trouble | M0 |
| [Newfoundland](newfoundland.md) | Platform layer over SDL3 | At home on land and in water | M0 |
| [Collie](collie.md) | Reflection and serialization | A border collie named Chaser learned over 1,000 object names | M0 |
| [Labrador](labrador.md) | Assets, virtual paths, save files | A retriever: it fetches things and brings them back intact | M0 |
| [Corgi](corgi.md) | GameObjects, components, scenes, events, prefabs | A herding dog that keeps the objects together | M0 |
| [Vizsla](vizsla.md) | Input | A pointing breed (a C++ module called `pointer` would be a headache) | M0 |
| [Dalmatian](dalmatian.md) | Rendering, cameras, text | Covered in spots, like a screen in pixels | M0 |
| [Boxer](boxer.md) | Physics | It wraps Box2D | M0 |
| [Husky](husky.md) | Lua scripting | It howls at the moon, and *lua* is Portuguese for moon | M0 |
| [Dachshund](dachshund.md) | Tilemaps | Long, low, and bred for tunnels | M0 |
| [Poodle](poodle.md) | Animation | A circus performer that knows its poses | M0 |
| [Greyhound](greyhound.md) | Game loop, time, pausing | It runs laps | M0 |
| [Whippet](whippet.md) | Standalone game runner | A smaller, lighter greyhound | M0 |
| [Terrier](terrier.md) | Test harness and benchmarks | Bred to dig out vermin, bugs included | M0 |
| [Shepherd](shepherd.md) | Visual editor | The working dog that takes direction from a handler | M1 |
| [Basset](basset.md) | Audio | Huge ears, deep voice | M2 |
| [Papillon](papillon.md) | In-game UI and localization | Small, decorative, and always on top of something | M2 |
| [Bernard](bernard.md) | Game export and packaging | The Saint Bernard, famous for deliveries | M2 |
| [Bloodhound](bloodhound.md) | Pathfinding | It follows a trail to its target | M3 |
| [Kelpie](kelpie.md) | Access for AI assistants | A sheepdog that works on command but thinks for itself | M4 |

**Where the names appear.** Breed names are used for folders, CMake targets, C++ namespaces, and log categories: `modules/boxer`, `mutt_boxer`, `mutt::boxer`, `[boxer]`. Classes keep plain names, such as `Rigidbody`. The Lua API, file formats, and editor labels never use breed names, so making a game does not require learning them.

## How firm each spec is

The SRS approves M0 to M4. The specs are detailed for all of them:

- **M0 behaviour** is specified in enough detail to implement.
- **M1 behaviour** is specified in the same detail, under "Later milestones" in each module and throughout [shepherd.md](shepherd.md).
- **M2 behaviour** is specified in the same detail.
- **M3 behaviour** is specified in the same detail. Its requirements were checked against the M0 specs, and [mutt.md §8.1](mutt.md#81-m0) lists the rules that came from this.
- **M4 behaviour** is specified in [kelpie.md](kelpie.md). The names and arguments of tools may still change while they are tried with real assistants.

## Decisions behind these specs

These points were open when the specs for each milestone were first written. All are now confirmed in the SRS Decisions Register, which holds the official wording. This table explains the reasons.

| Decision | Question | Answer | Reason |
|---|---|---|---|
| DEC-024 | Which way does Y point? | Up | Matches Box2D and ordinary maths. Godot and Tiled use Y-down, so Tiled maps are flipped on import. |
| DEC-025 | What units are used? | One world unit is one metre. Angles are in degrees, counterclockwise. | Box2D is tuned for metres, and degrees are easier to read in files and the Inspector. |
| DEC-026 | What decodes images? | SDL's own PNG loader, which requires SDL 3.4.0 or later | M0 needs PNG, and this adds no dependency. |
| DEC-027 | What compiles HLSL? | SDL_shadercross, pinned to a commit | It outputs both formats the engine needs, SPIR-V and DXIL. It has no tagged releases, so a commit is the only exact pin TEC-008 allows. |
| DEC-028 | What does "loads a font" mean in M0? | The font file is loaded and checked, but not drawn | SER-005 needs a font in M0, while text rendering (REN-013) is M2. |
| DEC-029 | What renders text in M2? | SDL_ttf | It supports font fallback and SDL_GPU. ARC-004 now lists it too. |
| DEC-030 | When does OnCreate run for objects created during play? | In step 6 of the frame. The handle works immediately. | Follows RUN-004 literally. Unlike Unity, a new object's OnCreate has not run when the creating call returns. |
| DEC-031 | What position does a following camera use? | The interpolated position that will be drawn | RUN-004 updates cameras before interpolation. Following the raw physics position would make the player jitter on screen. |
| DEC-032 | How do triggers and crates detect characters? | Each character controller also moves a hidden kinematic body | Box2D's character mover is not in the physics world, so nothing else could detect it. |
| DEC-033 | Do characters block each other? | No | Follows from DEC-032. Box2D's mover cast cannot skip a single shape, so characters ignore every hidden body, including their own. |
| DEC-034 | How are errors handled in C++? | Result values between modules, with no exceptions crossing a module boundary. Lua is compiled as C++. | Lua errors then unwind C++ code safely instead of jumping over destructors. |
| DEC-035 | Can scripts create global variables? | No, assigning one is an error | Catches misspelled variable names. Scripts share code through `require`. |
| DEC-036 | How are C++ game modules added? | Linked at build time, not loaded as plugins | Avoids a stable binary interface. Lua-only games need no C++ compiler. |
| DEC-037 | How many scenes can be open at once? | One | Tabs add complexity to undo, play mode, and selection. They can be added later. |
| DEC-038 | How are projects with C++ modules edited? | Each such game builds its own copy of the editor | Follows from DEC-036. One CMake function creates it. Lua-only games use the standard editor. |
| DEC-039 | What opens scripts? | The system's default program, or a command set in preferences | Works with any text editor. SCP-003 rules out a built-in one. |
| DEC-040 | When are textures packed? | When loaded, not when imported | Only images in use take memory, and changing one does not rebuild files. REN-035 was reworded to match. |
| DEC-041 | How do scripts declare properties? | As an ordered list | Lua does not keep the order of named keys, so the Inspector's order would change at random. |
| DEC-042 | Does the editor run game code while editing? | No. Only while playing | Prevents scripts from changing or breaking the scene being edited. It also sets [rules for built-in components in M0](mutt.md#23-edit-mode). |
| DEC-043 | How are changed files noticed? | By checking once a second | SDL cannot watch folders. This works the same on every platform. |
| DEC-044 | What happens to deleted assets? | They move to a trash folder in the project for 30 days | Makes deletion undoable. |
| DEC-045 | Does M1 include tileset and animation editing? | Yes, in simple form | No requirement names them, but SER-004 needs a level built using only the editor and scripts, which is impossible without them. |
| DEC-046 | How is undo history organized? | One history, cleared when another scene opens | Undo always reverses the last thing done. |
| DEC-047 | Can panels move to separate windows? | Not in M1 | Docking inside one window meets TEC-010. Extra windows need testing on each platform. |
| DEC-048 | What happens when a layer is renamed? | The old name is kept as an alias | Avoids rewriting every scene file, and can be undone. |
| DEC-049 | Which audio formats are supported? | WAV and Ogg Vorbis | WAV suits short sounds and Ogg suits music. Neither adds a library to ship. MP3 adds silence at the ends, so it does not loop cleanly. |
| DEC-050 | Does a game pause stop audio? | Yes, except for groups that opt out. Music and UI do by default | Music usually continues in a pause menu, while effects should not. |
| DEC-051 | How are UI elements positioned? | By distance inwards from the edge they are anchored to | Avoids choosing between Y-up and Y-down for UI, and no negative numbers are needed. |
| DEC-052 | Can UI be placed in the world? | Not in M2 | Text and sprites already cover labels and health bars. |
| DEC-053 | How does a game fit other window shapes by default? | `expand`: it shows more of the world | No bars, and nothing important is cut off. |
| DEC-054 | How does the camera work in pixel art mode? | Its height follows from the resolution, and zoom uses whole numbers | Any other value would make pixels differ in size. |
| DEC-055 | Can prefab instances add or remove objects and components? | Yes | The file format reserved space for it. Without it, a small difference would need a whole new prefab. |
| DEC-056 | What prevents duplicates of persistent objects? | The loader skips one that still exists | Otherwise each return to the first scene adds another copy, a common mistake in other engines. |
| DEC-057 | How are saves stored? | Readable JSON with a backup, not encrypted | Easy to debug and recover. Players can edit them, which encryption would only slow down. |
| DEC-058 | What does the archive format look like? | One file, without compression or encryption | Images and audio are already compressed. A key would have to ship with the game. |
| DEC-059 | Which systems are supported? | Windows 10 22H2, and Linux with glibc 2.39 (Ubuntu 24.04) | Current, testable systems. |
| DEC-060 | How are libraries shipped? | Linked into one program file | Nothing to install, and nothing can be missing. |
| DEC-061 | How are large tilemaps stored? | As text that groups repeated tiles. The scene format becomes version 2 | Smaller files that are still easy to compare. It also gives migrations a real case to handle. |
| DEC-062 | How do characters use one-way platforms? | A second collision bit and a separate query | Box2D's movement cast cannot skip single shapes. A prototype confirmed it. |
| DEC-063 | Is there a diagram editor for animation states? | No, lists of states and transitions | Much less work, and enough for small state machines. |
| DEC-064 | Where is the user manual published? | As Markdown in the repository. Since DEC-090, also as a website | No website to build or host yet. |
| DEC-065 | What is the M2 sample game? | A new three-level platformer about a dog collecting bones, with original art and sound | The exit test needs a complete game. No outside licences apart from fonts. |
| DEC-066 | Are exported Windows games signed? | Not by Mutt in M2 | No requirement asks for it, and it needs a paid certificate. Developers can sign the file themselves. |
| DEC-067 | Are colours blended as stored, or converted to linear light first? | As stored, in sRGB | Transparency looks as it does in most image editors, and colours in files appear unchanged. Linear light mixes coloured lights more realistically, but makes ordinary transparency look different from the artist's image. It applies from M0, because changing it later would alter every transparent sprite. |
| DEC-068 | How does `CharacterController` work in top-down games? | A `hasGround` setting turns off ground, slopes, snapping, and one-way platforms | Otherwise the slope handling added in M2 makes top-down characters stick to walls. |
| DEC-069 | Is macOS supported? | No. Windows and Linux only | Removes the need for a Mac, an Apple Developer membership, a third shader format, and signing. SDL3 runs on macOS, so support could be added later. |
| DEC-070 | How are flipped and rotated tiles stored? | As a mark on each cell, [added to the M2 text format](dachshund.md#56-m3-flipped-tiles-and-several-tilesets) | Covers everything Tiled can store, stays readable, and needs no third file version. |
| DEC-071 | How can one layer use several tilesets? | A tileset can combine other tilesets | A `Tilemap` keeps exactly one tileset. Splitting a layer into one `Tilemap` per tileset would create collision seams where they meet. |
| DEC-072 | Does pathfinding support units larger than one tile? | Yes, square units of any whole size | One extra number per cell makes it cheap. Adding it later would mean rebuilding the grid. |
| DEC-073 | Do paths update when tiles change? | No. The grid updates, and scripts are told | Updating every path by itself could start hundreds of searches at once, and a path would change while a script is following it. |
| DEC-074 | How is vertical sorting switched on? | For each layer, in the project file | Ground and roofs should not take part, and a setting on every sprite would be forgotten somewhere. |
| DEC-075 | Where are particles calculated? | On the processor, with settings on the component | Works on every GPU, can be tested without one, and obeys pauses. 10,000 particles are enough for most 2D games. |
| DEC-076 | What can a custom shader be? | A pixel shader in HLSL, used through a material file | HLSL is what the engine compiles already. Replacing vertex shaders would break batching and selecting in the editor. |
| DEC-077 | Do lights cast shadows? | No. No normal maps either | REN-024 asks for point and ambient lights. Shadows need outlines for every object, and can be added later. |
| DEC-078 | Which Tiled files are read? | Only its JSON format, `.tmj` and `.tsj` | Needs no XML library. Tiled can save maps this way, but its usual format is `.tmx`, so users have to choose it. |
| DEC-079 | What does an import from Tiled produce? | A prefab and tilesets, which importing again updates | The map can be used like anything else, and changes made in Mutt survive. |
| DEC-080 | How far do language tables go? | One file for each language with values to insert. No rules for plurals | Rules for plurals differ in every language and need a large table. |
| DEC-081 | What is the M3 sample game? | Night Watch, a small role-playing game about a sheepdog at night | It uses every M3 feature and is of another kind than Good Boy, as SER-003 asks. |
| DEC-082 | What does an object rest on when it is dropped to the ground? | Its character controller or colliders, or else its picture, on what it would collide with in the game | The object then stands where it will stand while playing, without testing it by eye. |
| DEC-083 | What may a game do to the window and the cursor in the editor? | Hide the cursor over the Game view until it stops. It cannot fill the screen | The window belongs to the editor, and the user must always be able to reach its controls. |
| DEC-084 | Where do AI assistants connect? | To a separate program, not to the open editor | It needs no connection between programs that would have to be protected. The same tools can be offered by the editor later. |
| DEC-085 | How do assistants talk to it? | Through the Model Context Protocol, in its two latest versions | Many AI programs support it. The latest version begins differently from all earlier ones, and programs change over at different times. |
| DEC-086 | When are edits of an assistant saved? | At once, one undo step each | An unsaved edit could be forgotten, and nobody would see it. |
| DEC-087 | What may an assistant change? | Files of the project only | A mistake then stays inside something that can be restored. |
| DEC-088 | How does a game run for an assistant? | Without window and sound, with supplied time and its own saves | It does not disturb the user, and results can be repeated. |
| DEC-089 | How do vertical sync and the frame rate limit work together? | Both can be on, and the lower rate wins | Neither has to know about the other. Without a limit, a game without vertical sync uses all of the computer. |
| DEC-090 | Where is the documentation for people who make games? | On a website built from Markdown in `docs/wiki` | It can be searched and has a menu, and the same files can still be read on GitHub. |
| DEC-091 | How are versions numbered? | By Semantic Versioning, beginning with 0.1.0 | The number says whether an update can break a game. |
| DEC-092 | How are releases made? | A workflow builds them. One download for making games, and one with the engine for C++ | The second is much larger, and few people need it. |
| DEC-093 | How do several players share one computer? | The game gives devices to up to 8 players. Until then, all devices count together | Games for one player need no change, and a gamepad can be picked up at any time. Split screen would need several cameras at once, which no requirement asks for. |

A later choice that the SRS does not cover should be raised here first, then added to the register once it is accepted.

## Changing a spec

Each requirement is owned by exactly one module, listed at the end of that module's spec. If ownership moves, update both specs and [traceability.md](traceability.md). If a spec and the SRS disagree, the SRS wins.
