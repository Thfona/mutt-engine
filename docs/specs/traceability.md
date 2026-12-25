# Requirements Traceability

Every active requirement in the [SRS](../2D_Game_Engine_SRS.md) is owned by one module. The link leads to its spec, where the last section says how the requirement is met. Requirements marked * are Should; the rest are Must.

## Summary

| Module | M0 | M1 | M2 | M3 | M4 | Total |
|---|---|---|---|---|---|---|
| [Mutt (architecture)](mutt.md) | 14 | 0 | 1 | 1 | 2 | 18 |
| [Basenji](basenji.md) | 1 | 0 | 2 | 0 | 0 | 3 |
| [Beagle](beagle.md) | 2 | 1 | 2 | 0 | 0 | 5 |
| [Newfoundland](newfoundland.md) | 1 | 0 | 0 | 0 | 0 | 1 |
| [Collie](collie.md) | 5 | 2 | 1 | 0 | 0 | 8 |
| [Labrador](labrador.md) | 7 | 4 | 4 | 0 | 0 | 15 |
| [Corgi](corgi.md) | 31 | 3 | 7 | 2 | 0 | 43 |
| [Vizsla](vizsla.md) | 5 | 0 | 4 | 0 | 1 | 10 |
| [Dalmatian](dalmatian.md) | 11 | 1 | 5 | 5 | 0 | 22 |
| [Boxer](boxer.md) | 17 | 1 | 3 | 0 | 0 | 21 |
| [Husky](husky.md) | 13 | 3 | 1 | 0 | 0 | 17 |
| [Dachshund](dachshund.md) | 4 | 1 | 2 | 1 | 0 | 8 |
| [Poodle](poodle.md) | 3 | 0 | 2 | 0 | 0 | 5 |
| [Greyhound](greyhound.md) | 7 | 0 | 2 | 2 | 2 | 13 |
| [Basset](basset.md) | 0 | 0 | 9 | 1 | 0 | 10 |
| [Papillon](papillon.md) | 0 | 0 | 8 | 2 | 0 | 10 |
| [Bloodhound](bloodhound.md) | 0 | 0 | 0 | 2 | 0 | 2 |
| [Bernard](bernard.md) | 0 | 0 | 6 | 0 | 0 | 6 |
| [Whippet](whippet.md) | 1 | 0 | 0 | 0 | 0 | 1 |
| [Shepherd](shepherd.md) | 0 | 23 | 3 | 1 | 0 | 27 |
| [Terrier](terrier.md) | 6 | 0 | 0 | 0 | 0 | 6 |
| [Kelpie](kelpie.md) | 0 | 0 | 0 | 0 | 10 | 10 |
| **Total** | 128 | 39 | 62 | 17 | 15 | 261 |

## M0

| Requirement | Title | Module |
|---|---|---|
| SER-001 | Desktop Platform Support | [Mutt (architecture)](mutt.md) |
| SER-005 | External Asset Support | [Labrador](labrador.md) |
| SER-006 | Runtime and Editor Separation | [Whippet](whippet.md) |
| TEC-001 | Programming Language | [Mutt (architecture)](mutt.md) |
| TEC-002 | Platform Abstraction | [Newfoundland](newfoundland.md) |
| TEC-003 | Physics Library | [Boxer](boxer.md) |
| TEC-004 | Scripting Language | [Husky](husky.md) |
| TEC-005 | Build System | [Mutt (architecture)](mutt.md) |
| TEC-006 | C++ Standard | [Mutt (architecture)](mutt.md) |
| TEC-008 | Dependency Version Pinning | [Mutt (architecture)](mutt.md) |
| ARC-001 | Modular Architecture | [Mutt (architecture)](mutt.md) |
| ARC-002 | Composition-Based Architecture | [Corgi](corgi.md) |
| ARC-003 | Separation of Responsibilities | [Mutt (architecture)](mutt.md) |
| ARC-004 | Engine-Owned Abstractions | [Mutt (architecture)](mutt.md) |
| ARC-005 | Predictable Execution | [Greyhound](greyhound.md) |
| ARC-007 | Main Thread Ownership | [Basenji](basenji.md) |
| ARC-009 | Safe Structural Changes | [Corgi](corgi.md) |
| OBJ-001 | GameObject Abstraction | [Corgi](corgi.md) |
| OBJ-002 | GameObject Identity | [Corgi](corgi.md) |
| OBJ-003 | GameObject Name | [Corgi](corgi.md) |
| OBJ-004 | GameObject Active State | [Corgi](corgi.md) |
| OBJ-005 | Component Collection | [Corgi](corgi.md) |
| OBJ-006 | Component Retrieval | [Corgi](corgi.md) |
| OBJ-007* | Component Existence Checks | [Corgi](corgi.md) |
| OBJ-008 | Component Abstraction | [Corgi](corgi.md) |
| OBJ-009 | Component Lifecycle | [Corgi](corgi.md) |
| OBJ-010 | Component Reusability | [Corgi](corgi.md) |
| OBJ-011 | Component Properties | [Collie](collie.md) |
| OBJ-013 | Direct Component References | [Corgi](corgi.md) |
| OBJ-014 | Cross-GameObject References | [Corgi](corgi.md) |
| OBJ-015 | Typed Event System | [Corgi](corgi.md) |
| OBJ-016 | Event Subscription Lifecycle | [Corgi](corgi.md) |
| OBJ-017 | Event Execution Semantics | [Corgi](corgi.md) |
| OBJ-019 | Lifecycle Callback Definitions | [Corgi](corgi.md) |
| SCN-001 | Scene Abstraction | [Corgi](corgi.md) |
| SCN-002 | Hierarchical Scene Tree | [Corgi](corgi.md) |
| SCN-003 | Multiple Children | [Corgi](corgi.md) |
| SCN-004 | Single Parent | [Corgi](corgi.md) |
| SCN-005 | Hierarchy Cycle Prevention | [Corgi](corgi.md) |
| SCN-006 | Transform Hierarchy | [Corgi](corgi.md) |
| SCN-009 | Scene Creation and Destruction | [Corgi](corgi.md) |
| SCN-010 | Scene Loading and Unloading | [Corgi](corgi.md) |
| SCN-011 | Scene Transitions | [Corgi](corgi.md) |
| EDT-015 | Component Property Discovery | [Collie](collie.md) |
| SCR-001 | Lua Runtime | [Husky](husky.md) |
| SCR-002 | Script Components | [Husky](husky.md) |
| SCR-003 | Script Lifecycle | [Husky](husky.md) |
| SCR-004 | GameObject Access | [Husky](husky.md) |
| SCR-005 | Component Access | [Husky](husky.md) |
| SCR-006 | Cross-Object Access | [Husky](husky.md) |
| SCR-007 | Engine API Bindings | [Husky](husky.md) |
| SCR-009 | Script Error Reporting | [Husky](husky.md) |
| SCR-011 | Threading Model | [Husky](husky.md) |
| SCR-012 | Script Sandboxing | [Husky](husky.md) |
| SCR-013 | Lua Version | [Husky](husky.md) |
| REN-001 | 2D Rendering System | [Dalmatian](dalmatian.md) |
| REN-002 | Texture Management | [Dalmatian](dalmatian.md) |
| REN-003 | Sprite Rendering | [Dalmatian](dalmatian.md) |
| REN-004 | Transform Integration | [Dalmatian](dalmatian.md) |
| REN-030 | Sprite Batching | [Dalmatian](dalmatian.md) |
| REN-005 | Rendering Layers | [Dalmatian](dalmatian.md) |
| REN-006 | 2D Cameras | [Dalmatian](dalmatian.md) |
| REN-007* | Camera Following | [Dalmatian](dalmatian.md) |
| REN-014 | Tilemap Support | [Dachshund](dachshund.md) |
| REN-016 | Tilesets | [Dachshund](dachshund.md) |
| REN-019 | Tile Collision | [Dachshund](dachshund.md) |
| REN-027 | Rendering Backend | [Dalmatian](dalmatian.md) |
| REN-028 | Shader Compilation | [Dalmatian](dalmatian.md) |
| PHY-002 | Physics Abstraction | [Boxer](boxer.md) |
| PHY-003 | Rigidbody Component | [Boxer](boxer.md) |
| PHY-004 | Collider Component | [Boxer](boxer.md) |
| PHY-005 | Body Types | [Boxer](boxer.md) |
| PHY-006 | Collision Detection | [Boxer](boxer.md) |
| PHY-007 | Trigger Detection | [Boxer](boxer.md) |
| PHY-008 | Physics Events | [Boxer](boxer.md) |
| PHY-010 | Forces and Impulses | [Boxer](boxer.md) |
| PHY-011 | Physics Queries | [Boxer](boxer.md) |
| PHY-012 | Fixed Timestep | [Boxer](boxer.md) |
| PHY-013 | Transform Synchronization | [Boxer](boxer.md) |
| PHY-014* | Render Interpolation | [Boxer](boxer.md) |
| PHY-015 | Character Controllers | [Boxer](boxer.md) |
| PHY-016 | Ground Detection | [Boxer](boxer.md) |
| PHY-017* | Physics Debug Visualization | [Boxer](boxer.md) |
| PHY-018 | Collision Layers and Masks | [Boxer](boxer.md) |
| PHY-021 | Continuous Tile Collision | [Dachshund](dachshund.md) |
| INP-001 | Keyboard Input | [Vizsla](vizsla.md) |
| INP-002 | Mouse Input | [Vizsla](vizsla.md) |
| INP-003 | Gamepad Input | [Vizsla](vizsla.md) |
| INP-004 | Analog Input | [Vizsla](vizsla.md) |
| INP-006 | Logical Actions | [Vizsla](vizsla.md) |
| ANI-001 | Animation Component | [Poodle](poodle.md) |
| ANI-002 | Frame-Based Animation | [Poodle](poodle.md) |
| ANI-003 | Animation Playback | [Poodle](poodle.md) |
| RES-001 | External Assets | [Labrador](labrador.md) |
| RES-003 | Resource Handles | [Labrador](labrador.md) |
| RES-004* | Resource Caching | [Labrador](labrador.md) |
| RES-005 | Resource Lifecycle | [Labrador](labrador.md) |
| RES-007 | Stable Asset References | [Labrador](labrador.md) |
| RES-008 | Logical Asset Paths | [Labrador](labrador.md) |
| DAT-001 | Scene Serialization | [Corgi](corgi.md) |
| DAT-002 | GameObject Serialization | [Corgi](corgi.md) |
| DAT-003 | Component Serialization | [Collie](collie.md) |
| DAT-005 | Reference Serialization | [Corgi](corgi.md) |
| DAT-006 | Versioned Serialization | [Collie](collie.md) |
| DAT-010 | Serialization Format Selection | [Collie](collie.md) |
| RUN-001 | Centralized Game Loop | [Greyhound](greyhound.md) |
| RUN-002 | Variable Update | [Greyhound](greyhound.md) |
| RUN-003 | Fixed Update | [Greyhound](greyhound.md) |
| RUN-004 | Execution Ordering | [Greyhound](greyhound.md) |
| RUN-005 | Pause and Resume | [Greyhound](greyhound.md) |
| RUN-007* | Deferred Object Operations | [Corgi](corgi.md) |
| DBG-001 | Centralized Logging | [Beagle](beagle.md) |
| DBG-002 | Error Reporting | [Beagle](beagle.md) |
| DBG-008 | Automated Testing Support | [Terrier](terrier.md) |
| BLD-001 | Development Builds | [Mutt (architecture)](mutt.md) |
| BLD-002 | Release Builds | [Mutt (architecture)](mutt.md) |
| BLD-006* | Automated Builds | [Mutt (architecture)](mutt.md) |
| TST-001 | Unit Testing | [Terrier](terrier.md) |
| TST-002 | Integration Testing | [Terrier](terrier.md) |
| TST-003 | Cross-Platform Testing | [Mutt (architecture)](mutt.md) |
| TST-004 | Serialization Testing | [Terrier](terrier.md) |
| TST-005 | Runtime Testing | [Terrier](terrier.md) |
| TST-006 | Test Framework Selection | [Terrier](terrier.md) |
| NFR-001 | Modular Maintainability | [Mutt (architecture)](mutt.md) |
| NFR-002 | Extensibility | [Mutt (architecture)](mutt.md) |
| NFR-003 | Rendering Performance | [Dalmatian](dalmatian.md) |
| NFR-004 | Runtime Performance | [Greyhound](greyhound.md) |
| NFR-006 | Error Containment | [Husky](husky.md) |

## M1

| Requirement | Title | Module |
|---|---|---|
| SER-004 | Visual Development Workflow | [Shepherd](shepherd.md) |
| TEC-010 | Editor UI Framework | [Shepherd](shepherd.md) |
| OBJ-012* | Component Dependencies | [Corgi](corgi.md) |
| SCN-007* | Reparenting | [Corgi](corgi.md) |
| SCN-008* | Reparenting Transform Behavior | [Corgi](corgi.md) |
| EDT-001 | Dedicated Visual Editor | [Shepherd](shepherd.md) |
| EDT-002 | Shared Engine APIs | [Shepherd](shepherd.md) |
| EDT-003 | Scene Viewport | [Shepherd](shepherd.md) |
| EDT-004 | Scene Hierarchy Panel | [Shepherd](shepherd.md) |
| EDT-005 | Inspector Panel | [Shepherd](shepherd.md) |
| EDT-006 | Asset Browser | [Shepherd](shepherd.md) |
| EDT-007 | GameObject Editing | [Shepherd](shepherd.md) |
| EDT-008 | Component Editing | [Shepherd](shepherd.md) |
| EDT-009 | Transform Manipulation | [Shepherd](shepherd.md) |
| EDT-010 | Play Mode | [Shepherd](shepherd.md) |
| EDT-011 | Pause and Resume | [Shepherd](shepherd.md) |
| EDT-012 | Stop Execution | [Shepherd](shepherd.md) |
| EDT-013* | Runtime Inspection | [Shepherd](shepherd.md) |
| EDT-014 | Runtime State Isolation | [Shepherd](shepherd.md) |
| EDT-016 | Property Editing | [Shepherd](shepherd.md) |
| EDT-017 | Property Validation | [Collie](collie.md) |
| EDT-019 | Undo and Redo | [Shepherd](shepherd.md) |
| EDT-020 | Project Management | [Shepherd](shepherd.md) |
| EDT-021 | Selection and Duplication | [Shepherd](shepherd.md) |
| EDT-022* | Snapping | [Shepherd](shepherd.md) |
| EDT-024 | Tilemap Painting | [Shepherd](shepherd.md) |
| SCR-008 | Script Properties | [Husky](husky.md) |
| SCR-010* | Script Hot Reloading | [Husky](husky.md) |
| SCR-015* | Script Reload State | [Husky](husky.md) |
| REN-035* | Automatic Texture Packing | [Dalmatian](dalmatian.md) |
| REN-015* | Multiple Tilemap Layers | [Dachshund](dachshund.md) |
| PHY-009* | Physics Materials | [Boxer](boxer.md) |
| RES-011* | Asset Validation | [Labrador](labrador.md) |
| RES-012 | Asset Import Settings | [Labrador](labrador.md) |
| RES-013* | Reimport on Change | [Labrador](labrador.md) |
| DAT-009* | Format Independence | [Collie](collie.md) |
| DBG-004* | Runtime Statistics | [Beagle](beagle.md) |
| NFR-007 | Data Integrity | [Labrador](labrador.md) |
| NFR-008 | Editor Usability | [Shepherd](shepherd.md) |

## M2

| Requirement | Title | Module |
|---|---|---|
| SER-002 | Native Executables | [Bernard](bernard.md) |
| TEC-009 | Audio Library | [Basset](basset.md) |
| ARC-006* | Selective Multithreading | [Basenji](basenji.md) |
| ARC-008* | Background Tasks | [Basenji](basenji.md) |
| SCN-012* | Persistent GameObjects | [Corgi](corgi.md) |
| SCN-013* | Asynchronous Scene Loading | [Corgi](corgi.md) |
| SCN-014 | Prefab Assets | [Corgi](corgi.md) |
| SCN-015 | Prefab Instantiation | [Corgi](corgi.md) |
| SCN-017* | Prefab Overrides | [Corgi](corgi.md) |
| SCN-018* | Prefab Updates | [Corgi](corgi.md) |
| EDT-018* | Custom Property Editors | [Shepherd](shepherd.md) |
| EDT-023* | Crash Recovery | [Shepherd](shepherd.md) |
| EDT-025 | Game Export | [Bernard](bernard.md) |
| EDT-026 | Prefab Editing | [Shepherd](shepherd.md) |
| SCR-014* | Coroutines and Timers | [Husky](husky.md) |
| REN-008* | Camera Smoothing | [Dalmatian](dalmatian.md) |
| REN-033 | Camera View Controls | [Dalmatian](dalmatian.md) |
| REN-031 | Game Resolution and Scaling | [Dalmatian](dalmatian.md) |
| REN-013 | Text Rendering | [Dalmatian](dalmatian.md) |
| REN-034 | Unicode Text | [Dalmatian](dalmatian.md) |
| REN-017* | Tile Metadata | [Dachshund](dachshund.md) |
| REN-020* | Large Tilemap Optimization | [Dachshund](dachshund.md) |
| PHY-019 | One-Way Platforms | [Boxer](boxer.md) |
| PHY-020 | Slope Handling | [Boxer](boxer.md) |
| PHY-022 | Moving Platforms | [Boxer](boxer.md) |
| INP-005* | Gamepad Hotplugging | [Vizsla](vizsla.md) |
| INP-007 | Configurable Bindings | [Vizsla](vizsla.md) |
| INP-008* | Input Contexts | [Vizsla](vizsla.md) |
| INP-009* | Input Prioritization | [Vizsla](vizsla.md) |
| AUD-001 | Audio Playback | [Basset](basset.md) |
| AUD-002 | Multiple Audio Sources | [Basset](basset.md) |
| AUD-003 | Playback Control | [Basset](basset.md) |
| AUD-004 | Looping | [Basset](basset.md) |
| AUD-005 | Volume Control | [Basset](basset.md) |
| AUD-006* | Audio Groups | [Basset](basset.md) |
| AUD-007* | Fading | [Basset](basset.md) |
| AUD-009* | Audio Streaming | [Basset](basset.md) |
| ANI-004* | Animation States | [Poodle](poodle.md) |
| ANI-005* | Animation Events | [Poodle](poodle.md) |
| UI-001 | In-Game UI System | [Papillon](papillon.md) |
| UI-002 | Text and Image Elements | [Papillon](papillon.md) |
| UI-003 | Interactive Elements | [Papillon](papillon.md) |
| UI-004 | Mouse Interaction | [Papillon](papillon.md) |
| UI-005* | Controller Navigation | [Papillon](papillon.md) |
| UI-006 | Layout and Anchoring | [Papillon](papillon.md) |
| UI-007 | Resolution Independence | [Papillon](papillon.md) |
| UI-008 | Input Separation | [Papillon](papillon.md) |
| RES-002 | Asset Types | [Labrador](labrador.md) |
| RES-006* | Asynchronous Resource Loading | [Labrador](labrador.md) |
| RES-009* | Virtual Filesystem | [Labrador](labrador.md) |
| RES-010* | Asset Packaging | [Bernard](bernard.md) |
| DAT-004 | Prefab Serialization | [Corgi](corgi.md) |
| DAT-007* | Data Migration | [Collie](collie.md) |
| DAT-008 | Save Data | [Labrador](labrador.md) |
| RUN-006* | Application Focus | [Greyhound](greyhound.md) |
| DBG-005* | Profiling | [Beagle](beagle.md) |
| DBG-006* | Resource Diagnostics | [Beagle](beagle.md) |
| BLD-003 | Native Distribution | [Bernard](bernard.md) |
| BLD-004 | Runtime Dependencies | [Bernard](bernard.md) |
| BLD-005 | Asset Distribution | [Bernard](bernard.md) |
| NFR-005* | Resource Efficiency | [Greyhound](greyhound.md) |
| NFR-009 | Documentation | [Mutt (architecture)](mutt.md) |

## M3

| Requirement | Title | Module |
|---|---|---|
| SER-003 | General-Purpose 2D Engine | [Mutt (architecture)](mutt.md) |
| SCN-019* | Multiple Loaded Scenes | [Corgi](corgi.md) |
| SCN-016* | Nested Prefabs | [Corgi](corgi.md) |
| REN-032* | Y-Sorting | [Dalmatian](dalmatian.md) |
| REN-012* | Particle Systems | [Dalmatian](dalmatian.md) |
| REN-021* | Tiled Compatibility | [Dachshund](dachshund.md) |
| REN-023* | Custom Shaders | [Dalmatian](dalmatian.md) |
| REN-024* | 2D Lighting | [Dalmatian](dalmatian.md) |
| REN-029* | Custom Shader Import | [Dalmatian](dalmatian.md) |
| AUD-008* | Spatial Audio | [Basset](basset.md) |
| UI-009* | Localization | [Papillon](papillon.md) |
| UI-010* | Text Input | [Papillon](papillon.md) |
| NAV-001* | Grid Pathfinding | [Bloodhound](bloodhound.md) |
| NAV-002* | Pathfinding from Scripts | [Bloodhound](bloodhound.md) |
| EDT-027* | Drop to Ground | [Shepherd](shepherd.md) |
| RUN-008* | Fullscreen Switching | [Greyhound](greyhound.md) |
| RUN-009* | Cursor Visibility | [Greyhound](greyhound.md) |

## M4

| Requirement | Title | Module |
|---|---|---|
| BLD-008* | Downloads | [Mutt (architecture)](mutt.md) |
| BLD-009* | Semantic Versions | [Mutt (architecture)](mutt.md) |
| RUN-010* | Vertical Sync | [Greyhound](greyhound.md) |
| RUN-011* | Frame Rate Limit | [Greyhound](greyhound.md) |
| INP-010* | Several Players | [Vizsla](vizsla.md) |
| AST-001 | Assistant Access | [Kelpie](kelpie.md) |
| AST-002 | Reading a Project | [Kelpie](kelpie.md) |
| AST-003 | Editing a Project | [Kelpie](kelpie.md) |
| AST-004 | Undo | [Kelpie](kelpie.md) |
| AST-005 | Trying the Game | [Kelpie](kelpie.md) |
| AST-006 | Pictures | [Kelpie](kelpie.md) |
| AST-007 | Limits | [Kelpie](kelpie.md) |
| AST-008 | Reliability | [Kelpie](kelpie.md) |
| AST-009* | Documentation for Assistants | [Kelpie](kelpie.md) |
| AST-010* | Projects with C++ Modules | [Kelpie](kelpie.md) |

## Retired requirements

These IDs were merged into others or withdrawn, and have no owner: SER-007, TEC-007, OBJ-018, REN-009, REN-010, REN-011, REN-018, REN-022, REN-025, REN-026, PHY-001, ANI-006, DBG-003, DBG-007, BLD-007.
