# Bernard: Export

| | |
|---|---|
| Target | `mutt_bernard` |
| First needed | M2 |
| Depends on | Basenji, Beagle, Newfoundland, Collie, Labrador |

Bernard delivers the finished game. It turns a project into a folder that runs on a clean machine. **Status: direction only**, to be detailed before M2.

## 1. Export steps

1. Check the project: every referenced asset exists and loads.
2. Collect the start scene and everything it refers to, plus folders listed in the project's `alwaysInclude` setting. Scripts can build paths at runtime, which Bernard cannot detect.
3. Copy the prebuilt release version of Whippet for the current platform, renamed after the game.
4. Write the assets as loose files or one archive, with the asset index from [labrador.md §2.1](labrador.md#21-asset-index).
5. Add required libraries and third-party licence notices.
6. On macOS, build an `.app` bundle, then sign and notarize it with the developer's credentials. Credentials are read from the system keychain and are never stored in the project.

Export writes to a new folder and replaces the previous export only if every step succeeds. It also runs from the command line, so games can be exported in CI.

Games with their own C++ modules use their own build of Whippet in step 3.

## 2. To settle before M2

- Archive format and compression.
- The oldest supported version of each operating system, and which Linux distributions count as a clean machine.
- Where the Mac for signing and testing comes from (DEC-023).

## 3. Requirements owned

| Requirement | Where |
|---|---|
| SER-002 | §1 |
| EDT-025 | §1, started from Shepherd |
| RES-010 | §1 |
| BLD-003 | §1 |
| BLD-004 | §1 |
| BLD-005 | §1 |
| BLD-007 | §1 |
