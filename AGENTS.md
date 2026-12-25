# Working on the Mutt Engine

Rules for anyone changing this repository, whether a person or an AI agent.

Mutt is a general-purpose 2D game engine for Windows and Linux, written in C++20 with Lua scripting. Its modules are named after dog breeds.

## Read first

| Document | Use it for |
|---|---|
| [SRS](docs/2D_Game_Engine_SRS.md) | What the engine must do, and every confirmed decision |
| [Specs](docs/specs/README.md) | How each module does it |
| [Architecture](docs/specs/mutt.md) | Dependencies, frame order, conventions, and build order |
| [Wiki](docs/wiki/index.md) | What people who make games are told. A change that they notice also updates it |

Before changing a module, read its spec. If a spec and the SRS disagree, the SRS wins.

## Protect existing work

- Never discard or overwrite work to make a task easier.
- Look at `git status` before you start. Changes you did not make belong to someone else, so leave them alone.
- Do not force-push, reset, or delete branches or files unless you were asked to.
- Never make a check pass by weakening it. Do not delete or skip a failing test, loosen a tolerance, silence a warning, or update a reference image without explaining why the new result is correct.
- Never commit passwords, keys, or personal data.

## Scope

- Favor small, reviewable features with tests over speculative frameworks.
- Work only on the current milestone. Follow its build order in [mutt.md §8](docs/specs/mutt.md#8-build-order).
- Do not build features of later milestones early, but do follow the M0 rules that prepare for them. They are listed in [mutt.md §8.1](docs/specs/mutt.md#81-m0).
- Fix the cause of a problem, not its symptom.
- Keep unrelated cleanup out of a change. Mention it instead.
- Match the style of the code around you.

## When the specs do not fit

- If a spec turns out to be wrong, unclear, or impossible, say so. Do not quietly build something else.
- Update the spec in the same change as the code that differs from it.
- Raise a choice the SRS does not cover, as described in the [specs README](docs/specs/README.md#decisions-behind-these-specs). Do not add or change requirements or decisions without approval.
- Check how a library behaves in its documentation or source, at the version pinned in [mutt.md §7](docs/specs/mutt.md#7-build). Do not rely on memory.

## Architecture

- Include only the modules allowed by the table in [mutt.md §1.1](docs/specs/mutt.md#11-dependencies). Do not add a dependency between modules to save time.
- Never include third-party headers in public headers.
- Do not add a third-party library without approval. Pin every library to an exact version.
- Return `Result<T>` for expected failures. No exception may cross a module boundary.
- Refer to objects you do not own by handle, not by stored pointer.
- Only the main thread touches a `World`, a `GameObject`, a `Component`, or Lua.
- Breed names never appear in the Lua API, file formats, or editor labels.

## Tests

- Add tests for new game rules, transitions, edge cases, and fixed regressions.
- A bug fix should normally include a test that fails before the fix and passes afterward.
- Use Arrange/Act/Assert structure and behavior-oriented test names, such as `"a character does not catch on tile seams"`.
- Test behavior through public interfaces, not private details.
- Keep tests repeatable. Supply time explicitly, and do not depend on the real clock, the network, the order of tests, or the speed of the machine.
- Keep random behavior reproducible by accepting a seed or random-number dependency in gameplay code. In Lua, call `math.randomseed` with a known seed, because Lua 5.4 otherwise picks a different one each time.
- Put unit tests in the module's own `tests` folder, and tests that span modules in Terrier. See [terrier.md](docs/specs/terrier.md).

## Build and test

```text
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

On Windows, run them from a Visual Studio 2022 developer prompt for x64.

## Before handing work back

1. Inspect `git status --short` and ensure only intended files changed.
2. Build the project with zero warnings when practical. CI treats warnings as errors.
3. Run the complete test suite.
4. Summarize changed behavior, verification, and any remaining risks.

Report results as they are. If a test fails, a step was skipped, or something was not checked on both platforms, say so.

## Commits and pull requests

- Commit, push, or open a pull request only when asked to.
- Work on a branch, never directly on `main`.
- Keep each commit to one purpose. Start its message with a verb, such as "add moving platforms to M2".
- Name the requirement IDs that a change implements, such as PHY-022, in the pull request.
