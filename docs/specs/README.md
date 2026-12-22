# Mutt Engine Specifications

These specs describe how the engine will meet the requirements in the [SRS](../2D_Game_Engine_SRS_v1.0.md). Each module is named after a dog breed. Put them together and you get a mutt.

| Read this | For |
|---|---|
| [mutt.md](mutt.md) | Architecture: dependencies, frame order, threading, conventions, build |
| The module specs below | What each module does and how it behaves |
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

**Where the names appear.** Breed names are used for folders, CMake targets, C++ namespaces, and log categories: `modules/boxer`, `mutt_boxer`, `mutt::boxer`, `[boxer]`. Classes keep plain names, such as `Rigidbody`. The Lua API, file formats, and editor labels never use breed names, so making a game does not require learning them.

## How firm each spec is

The SRS approves M0 and leaves later milestones in draft. The specs follow that:

- **M0 behaviour** is specified in enough detail to implement.
- **M1 to M3 behaviour** appears under "Later milestones" as direction. It should be detailed when its requirements are confirmed.

## Decisions to review

The SRS leaves these points open or does not mention them. The specs assume the choice shown. Accepted choices are added to the SRS Decisions Register with a DEC number. So far that is only the Y direction in P-01.

| ID | Question | Choice in these specs | Reason |
|---|---|---|---|
| P-01 | Which way does Y point? | **Up (confirmed as DEC-024).** Still to review: one world unit is one metre, and angles are in degrees, counterclockwise. | Matches Box2D and ordinary maths. Godot and Tiled use Y-down, so Tiled maps are flipped on import. |
| P-02 | What decodes images? | SDL's own PNG loader, which requires SDL 3.4.0 or later | M0 needs PNG and the SRS names no library. This adds no dependency. |
| P-03 | What compiles HLSL? | SDL_shadercross, pinned to a commit | It outputs SPIR-V, DXIL, and MSL. It has no tagged releases, so a commit is the only exact pin TEC-008 allows. |
| P-04 | What does "loads a font" mean in M0? | The font file is loaded and checked, but not drawn | SER-005 needs a font in M0, while text rendering (REN-013) is M2. |
| P-05 | What renders text in M2? | SDL_ttf | It supports font fallback and SDL_GPU. ARC-004 should then list it too. |
| P-06 | When does OnCreate run for objects created during play? | In step 6 of the frame. The handle works immediately. | Follows RUN-004 literally. Unlike Unity, a new object's OnCreate has not run when the creating call returns. |
| P-07 | What position does a following camera use? | The interpolated position that will be drawn | RUN-004 updates cameras before interpolation. Following the raw physics position would make the player jitter on screen. |
| P-08 | How do triggers and crates detect characters? | Each character controller also moves a hidden kinematic body | Box2D's character mover is not in the physics world, so nothing else could detect it. |
| P-09 | Do characters block each other? | No | Follows from P-08. Box2D's mover cast cannot skip a single shape, so characters ignore every hidden body, including their own. |
| P-10 | How are errors handled in C++? | Result values between modules, with no exceptions crossing a module boundary. Lua is compiled as C++. | Lua errors then unwind C++ code safely instead of jumping over destructors. |
| P-11 | Can scripts create global variables? | No, assigning one is an error | Catches misspelled variable names. Scripts share code through `require`. |
| P-12 | How are C++ game modules added? | Linked at build time, not loaded as plugins | Avoids a stable binary interface. Lua-only games need no C++ compiler. |

## Changing a spec

Each requirement is owned by exactly one module, listed at the end of that module's spec. If ownership moves, update both specs and [traceability.md](traceability.md). If a spec and the SRS disagree, the SRS wins.
