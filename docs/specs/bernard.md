# Bernard: Export

| | |
|---|---|
| Target | `mutt_bernard` (library) and `bernard` (program) |
| First needed | M2 |
| Depends on | Basenji, Beagle, Newfoundland, Collie, Labrador |

Bernard delivers the finished game. It turns a project into a folder that runs on a clean machine.

## 1. Settings

The `export` section of the project file:

```json
{
  "version": "1.0.0",
  "icon": "res://icon.png",
  "copyright": "© 2027 Example Studio",
  "include": "used",
  "alwaysInclude": ["res://levels/"],
  "archive": true,
  "macos": { "signingIdentity": "", "notaryProfile": "" }
}
```

| Key | Default | Meaning |
|---|---|---|
| `version` | `"0.1.0"` | Shown in the file's properties |
| `icon` | Mutt's own | Square PNG, at least 512 × 512 |
| `include` | `"used"` | `used` or `all` |
| `alwaysInclude` | None | Files and folders to add to those found automatically |
| `archive` | `true` | One archive, or loose files |

The game's `name` and `identifier` come from [the project itself](mutt.md#63-m2-project-identity).

## 2. Running an export

In Shepherd, **Project > Export** shows the settings, progress, and any problems. From the command line, which suits CI:

```text
bernard --project <folder> --out <folder> [--loose] [--skip-signing]
```

It exits with 0 on success and 1 on failure, with the reason in the log. Bernard exports only for the platform it runs on (DEC-020).

## 3. Steps

1. **Check.** Every asset reference points to an existing file with a loader. Missing assets stop the export, and the message names what refers to them.
2. **Collect.** See §3.1.
3. **Copy the program.** The release build of Whippet for this platform, renamed after the game, with its icon and version set.
4. **Write the assets** and the [asset index](labrador.md#21-asset-index), as one archive or loose files. `.meta` files and editor data are left out.
5. **Add licences.** See §5.
6. **Sign and notarize**, on macOS only. See §6.
7. **Test.** Run the exported game with `--check`, which loads every asset without a window and exits.
8. **Replace** the previous export.

Everything is written to a temporary folder next to the target. The previous export is replaced only after every step succeeds. Bernard refuses to replace a folder that it did not create, which it recognizes by a marker file.

### 3.1 Choosing assets

With `include` set to `used`, Bernard starts from `startScene` and everything named in the project file, such as the default font, and follows references. It adds:

- Everything that scenes, prefabs, and other assets refer to
- Every script in the project, because scripts are small and are often loaded by name
- Assets named in scripts as complete strings, such as `"res://sounds/coin.wav"`
- Everything in `alwaysInclude`

It cannot detect paths that scripts build from pieces, such as `"res://levels/" .. n .. ".scene"`. Those need `alwaysInclude`. The export lists project assets that were left out, so mistakes are easy to notice.

## 4. Result

| Platform | Result |
|---|---|
| Windows | Folder with `Good Boy.exe`, `game.pack`, and `licenses/` |
| Linux | Folder with `good-boy`, `game.pack`, `licenses/`, and an icon |
| macOS | `Good Boy.app`, with the rest inside |

With loose files, `project.mutt` and the asset folders take the place of `game.pack`.

**One program file (DEC-060).** SDL, Box2D, Lua, and the other libraries are linked statically. On Windows, the C++ runtime is too, so players need no redistributable package. On Linux, the C++ standard library is static, while the C library, graphics drivers, and audio system come from the player's system.

### 4.1 Supported systems

| Platform | Oldest supported (DEC-059) | Clean machine test |
|---|---|---|
| Windows | Windows 10 22H2, 64-bit, with a Direct3D 12 or Vulkan GPU | A new Windows 10 and Windows 11 installation |
| Linux | 64-bit with glibc 2.39 and Vulkan, such as Ubuntu 24.04 | Ubuntu 24.04 and the current Fedora |
| macOS | macOS 14 on Apple silicon | A Mac without Xcode |

Release builds for Linux are made on Ubuntu 24.04, because a program built on a newer system may not start on an older one.

**Windows signing (DEC-066).** Bernard does not sign Windows games in M2. Windows may show a warning when players open a downloaded, unsigned game. Developers with a certificate can sign the `.exe` after exporting. Stores such as Steam do not require it.

### 4.2 Archive format

`game.pack` contains (DEC-058):

| Part | Content |
|---|---|
| Header | `MUTTPACK`, format version, and the position and size of the index |
| Files | Each file's bytes, unchanged, aligned to 16 bytes |
| Index | The asset index, with each file's position and size |

Files are not compressed, because PNG and Ogg already are and the rest is small. Loading is then a single read. Nothing is encrypted, since the key would have to ship with the game.

Positions and sizes are checked when the archive is opened. A shortened or damaged archive gives a clear error.

## 5. Licences

The export contains `licenses/THIRD_PARTY_NOTICES.txt`, with the licence text of every library in the game. The list comes from one file in the engine's repository, `third_party/licenses.json`. CI fails if a dependency that ships with games is missing from it.

Files in the project's own `licenses/` folder are copied too, for fonts and other assets.

## 6. macOS signing

1. Build the `.app` with its `Info.plist` and icon.
2. Sign it with `codesign`, using the hardened runtime and a secure timestamp.
3. Send it to Apple with `xcrun notarytool submit --wait`.
4. Attach the result with `xcrun stapler staple`, so it opens without an internet connection.

This needs Apple's command line tools and a paid Apple Developer membership, which the game's developer provides. The project stores only the names of the signing identity and of the credentials profile. The credentials themselves stay in the system keychain, where the developer places them with `xcrun notarytool store-credentials`.

If no identity is set, the app is signed only for local use, and the export warns that other Macs will block it. If Apple rejects the app, its log is shown.

## 7. Games with C++ modules

Such a game builds its own Whippet (DEC-038). `mutt_add_game` registers it, so exporting from `my_game_editor` uses the matching release build. If that build is missing or older than the module's source, the export stops and names the command that builds it.

## 8. Tests

- Exports with an archive and with loose files both pass `--check` and give the same results in a scripted 600-frame run.
- The exported game runs after the project folder is renamed.
- CI runs the Linux export in a container with only a graphics driver installed, and the Windows export on a machine without the build tools on its path.
- A missing asset, a failed step, and a full disk leave the previous export intact.
- An asset used only through `alwaysInclude` is present, and an unused one is left out and listed.
- A truncated archive gives an error, not a crash.
- By hand: a signed and notarized game opens on a clean Mac.

## 9. Requirements owned

| Requirement | Where |
|---|---|
| SER-002 | §4 |
| EDT-025 | §2, §3 |
| RES-010 | §4.2 |
| BLD-003 | §4 |
| BLD-004 | §4, §5 |
| BLD-005 | §3.1 |
| BLD-007 | §6 |
