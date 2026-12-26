# Collie: Reflection and Serialization

| | |
|---|---|
| Target | `mutt_collie` |
| First needed | M0 |
| Depends on | Basenji, Beagle |
| Third-party | nlohmann/json (private) |

Collie knows the name of everything. Each type is registered once, and that registration serves the serializer, the Lua bindings, and later the Inspector.

## 1. Registration

```cpp
void registerTypes(collie::TypeRegistry& r) {
    r.component<Rigidbody>("Rigidbody")
        .property("mass", &Rigidbody::mass, &Rigidbody::setMass,
                  Attr::min(0.001f), Attr::tooltip("Mass in kilograms"))
        .property("bodyType", &Rigidbody::bodyType, &Rigidbody::setBodyType)
        .method("applyImpulse", &Rigidbody::applyImpulse, {"impulse", "point"}, "Changes the velocity at once");

    r.service<PhysicsService>("Physics")
        .method("raycast", &PhysicsService::raycast, {"from", "to", "options"}, "Finds the nearest hit");
}
```

The last argument of `method` is its description in the scripting reference. After every module has registered its types, `TypeRegistry::finish` checks them and reports duplicate names and types that are used but not registered.

| Registered as | Meaning |
|---|---|
| `component` | Can be attached to a GameObject, saved, and used from Lua |
| `struct_` | A value type, such as a raycast hit |
| `enum_` | Saved by name, not number |
| `event` | Can be sent through the event system |
| `service` | One object per world, available to Lua as a global such as `Physics` |

Methods and services go beyond the SRS, which asks for properties only. They let modules reach Lua without Husky depending on them.

Registration happens at startup, and the registry is read-only afterwards. Component and service names share one namespace, and a duplicate is an error.

Parameters may be optional if they come last. A registered struct can be passed from Lua as a plain table, where missing fields take their defaults and unknown fields are an error.

### 1.1 Property types

`bool`, `int32`, `int64`, `float`, `double`, `string`, `Vec2`, `Rect`, `Color`, registered enums and structs, object, component, and asset references, and arrays of any of these. From M2, a method can also take a script function. It arrives as a `Callback`, which cannot be saved or be a property. From M3, `waitMethod` registers a method whose last parameter is such a function, for a result that comes later. In Lua, it can only be called in a [task](husky.md#64-m2-coroutines-and-timers), and returns the result. A `PlainData` is a table of a script, copied with everything in it.

### 1.2 Attributes

| Attribute | Effect |
|---|---|
| `min`, `max` | Values are clamped on load and in the Inspector, with a warning |
| `tooltip` | Inspector help and scripting reference text |
| `readOnly` | Visible but not editable, and not saved |
| `transient` | Not saved |
| `renamedFrom` | An old name still accepted when loading. Only for properties of components, not for fields of structs |

Loading and editing both use the registered setter, so validation is written once.

A property refuses a number that is infinite or undefined, such as the result of dividing zero by zero, because one such number would spread to everything that is calculated from it. Properties that a script declares itself may be infinite, but not undefined if they have limits.

## 2. Values and formats

`Value` is an engine-owned tree of null, booleans, integers, floats, strings, arrays, and objects. Object keys keep their order. Serialization code works with `Value` and never sees JSON.

```cpp
Result<Value> parse(std::string_view text, Format = Format::Json);
Result<std::string> write(const Value&, Format = Format::Json);
```

This boundary meets DAT-009, planned for M1, from the start.

**Stable output.** Saving the same data always gives the same bytes. Keys follow registration order, indentation is two spaces, a list of plain values stays on one line, line endings are `\n`, and numbers use the shortest text that reads back exactly. NaN and infinity cannot be saved and are reported as errors.

**Defaults are omitted.** A property equal to its default is not written. This keeps files short, but changing a default in code also changes existing scenes. Changing one therefore requires a new format version and a migration.

## 3. References

| Reference | JSON |
|---|---|
| GameObject in the same file | `{"$object": "9f2c41d07ab3e815"}` |
| Component in the same file | `{"$object": "9f2c41d07ab3e815", "component": "03bd6612f08a7c94"}` |
| Object inside a prefab instance, from M2 | `{"$object": ["<instance id>", "<id in the prefab>"]}` |
| Asset | `{"$asset": "<id>", "path": "res://hero.png"}` |

Collie reads and writes these forms, and a resolver supplied by Corgi or Labrador turns them into handles. Objects are created first and references are resolved second, so order in the file does not matter. A reference that cannot be resolved becomes empty and is logged.

In an asset reference, the ID is authoritative and `path` is a readable hint. Hand-written files may give only `path`; saving adds the ID.

## 4. Versions

Every file has `format` and an integer `version`.

| File version | Behaviour |
|---|---|
| Current | Loaded |
| Newer | Rejected, naming both versions |
| Older | Rejected in M0, when none exist. Migrated from M2 |

Unknown component types and properties are kept and written back when saving, with a warning. Opening a scene without one of its modules therefore does not destroy data.

## 5. Later milestones


### 5.1 M1: Editor metadata

| Attribute | Effect |
|---|---|
| `category` | Group in the Add component list |
| `label` | Name shown in the Inspector. Without it, `maxGroundAngle` is shown as "Max Ground Angle" |
| `step` | Amount a number changes when dragged |
| `multiline` | Large text field |
| `choices` | Name of a list, such as `renderLayers` or `collisionLayers`, that fills a drop-down |
| `control` | From M2: name of a [custom control](shepherd.md#93-m2-custom-property-controls). Without such a control, the usual one is shown |

Import settings and project sections are registered as structs, so the Inspector can edit them in the same way.

### 5.2 M1: Types from scripts

Husky creates a type for each script file from its declared properties. These types use the same metadata as C++ types but can be replaced when the script changes. A component returns its type from `ownProperties()`. In a scene file, the values are nested under `properties` within those of the component:

```json
{ "type": "Script", "properties": { "script": { "$asset": "…", "path": "res://player.lua" }, "properties": { "speed": 8 } } }
```

Values that no longer match any property are kept in the scene file, and shown in the Inspector as unused with a button to remove them.

### 5.3 M2: Migrations

A module registers functions that convert one version of a format to the next:

```cpp
registry.migrations().add("mutt.scene", 1, [](Value& file) -> Result<void> { /* 1 to 2 */ });
```

- Several modules can each convert their own data for the same version. Corgi registers every version of scenes and prefabs, so a file loads even if the module whose data changed is missing.
- They run in order on the `Value`, before any objects are created. A file from version 1 passes through every step up to the current version.
- Loading does not change the file. It is written in the new version when next saved, and Shepherd says so when it opens an older file.
- They run on worker threads for files that are loaded in the background, so they change only the data they are given.
- A migration that fails stops the load with an error, and the file is left as it was.
- Each format keeps example files of every old version in the repository. Tests load all of them.

The first real migration converts the tile data in scenes from version 1 to 2, described in [dachshund.md §5.5](dachshund.md#55-m2-large-maps).

A single renamed property needs no migration. `renamedFrom` handles it.

## 6. Tests

- One registered property can be saved, loaded, and used from Lua. The Inspector is added in M1.
- Every built-in component survives a round trip with default and non-default values.
- Save, load, and save again gives identical bytes.
- Out-of-range values are clamped on load.
- Truncated, malformed, and newer files give a clear error and no partial data.
- Unknown properties survive a round trip.
- In M2: a scene from version 1 loads, and saving it writes version 2 with the same content.

## 7. Requirements owned

| Requirement | Where |
|---|---|
| OBJ-011 | §1 |
| EDT-015 | §1 |
| EDT-017 | §1.2 |
| DAT-003 | §1, §2 |
| DAT-006 | §4 |
| DAT-007 | §5.3 |
| DAT-009 | §2 |
| DAT-010 | §2, §3, with the scene schema in [corgi.md §6](corgi.md#6-scene-and-prefab-files) |
