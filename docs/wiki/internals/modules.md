# Modules

A mutt is a dog of many breeds, and this engine is made of many modules. Each has one job, and is called after a breed that suits it. You meet these names in the source code, in the log, and in the names of the programs. The editor and Lua do not use them.

| Module | Job | Why this breed |
|---|---|---|
| [Basenji](https://github.com/Thfona/mutt-engine/tree/main/modules/basenji) | Base types, math, handles, jobs | One of the oldest breeds, and barkless: this module never logs |
| [Beagle](https://github.com/Thfona/mutt-engine/tree/main/modules/beagle) | Logging, statistics, profiling, debug drawing | Loud, with a nose for trouble |
| [Newfoundland](https://github.com/Thfona/mutt-engine/tree/main/modules/newfoundland) | Platform layer over SDL3 | At home on land and in water |
| [Collie](https://github.com/Thfona/mutt-engine/tree/main/modules/collie) | Reflection and serialization | A border collie named Chaser learned over 1,000 object names |
| [Labrador](https://github.com/Thfona/mutt-engine/tree/main/modules/labrador) | Assets, virtual paths, save files | A retriever: it fetches things and brings them back intact |
| [Corgi](https://github.com/Thfona/mutt-engine/tree/main/modules/corgi) | GameObjects, components, scenes, events, prefabs | A herding dog that keeps the objects together |
| [Vizsla](https://github.com/Thfona/mutt-engine/tree/main/modules/vizsla) | Input | A pointing breed (a C++ module called `pointer` would be a headache) |
| [Dalmatian](https://github.com/Thfona/mutt-engine/tree/main/modules/dalmatian) | Rendering, cameras, text | Covered in spots, like a screen in pixels |
| [Boxer](https://github.com/Thfona/mutt-engine/tree/main/modules/boxer) | Physics | It wraps Box2D |
| [Husky](https://github.com/Thfona/mutt-engine/tree/main/modules/husky) | Lua scripting | It howls at the moon, and *lua* is Portuguese for moon |
| [Dachshund](https://github.com/Thfona/mutt-engine/tree/main/modules/dachshund) | Tilemaps | Long, low, and bred for tunnels |
| [Poodle](https://github.com/Thfona/mutt-engine/tree/main/modules/poodle) | Animation | A circus performer that knows its poses |
| [Greyhound](https://github.com/Thfona/mutt-engine/tree/main/modules/greyhound) | Game loop, time, pausing | It runs laps |
| [Whippet](https://github.com/Thfona/mutt-engine/tree/main/modules/whippet) | Standalone game runner | A smaller, lighter greyhound |
| [Terrier](https://github.com/Thfona/mutt-engine/tree/main/modules/terrier) | Test harness and benchmarks | Bred to dig out vermin, bugs included |
| [Shepherd](https://github.com/Thfona/mutt-engine/tree/main/modules/shepherd) | Visual editor | The working dog that takes direction from a handler |
| [Basset](https://github.com/Thfona/mutt-engine/tree/main/modules/basset) | Audio | Huge ears, deep voice |
| [Papillon](https://github.com/Thfona/mutt-engine/tree/main/modules/papillon) | In-game UI and localization | Small, decorative, and always on top of something |
| [Bernard](https://github.com/Thfona/mutt-engine/tree/main/modules/bernard) | Game export and packaging | The Saint Bernard, famous for deliveries |
| [Bloodhound](https://github.com/Thfona/mutt-engine/tree/main/modules/bloodhound) | Pathfinding | It follows a trail to its target |
| [Kelpie](https://github.com/Thfona/mutt-engine/tree/main/modules/kelpie) | Access for AI assistants | A sheepdog that works on command but thinks for itself |

Each name leads to the folder of the module. Its README says what it does and how to use it in C++.

## How they fit together

```mermaid
graph BT
  Labrador --> Newfoundland & Collie
  Corgi --> Labrador
  Vizsla --> Corgi
  Dalmatian --> Corgi
  Boxer --> Corgi
  Husky --> Corgi
  Greyhound --> Corgi
  Basset --> Corgi
  Dachshund --> Dalmatian & Boxer
  Poodle --> Dalmatian
  Papillon --> Dalmatian & Vizsla
  Bloodhound --> Dachshund
  Engine[The engine] --> Dachshund & Poodle & Papillon & Bloodhound & Husky & Greyhound & Basset
  Whippet --> Engine
  Shepherd --> Engine & Bernard
  Kelpie --> Shepherd
  Bernard --> Labrador
```

An arrow means "uses", together with everything that the other one uses. Basenji and Beagle are missing in the picture, because everyone uses them.

- A module can only use those that its arrows lead to. The checks of each pull request fail otherwise, so the parts cannot grow together over time.
- **Husky does not know the other modules.** It gives scripts whatever is described to Collie. A new module can therefore be used from Lua without changing Husky.
- **Your own module** is the same as one of these. It derives from the same class, describes its components the same way, and can have settings in the project file. The [manual](../manual/cpp.md) shows how to begin.
