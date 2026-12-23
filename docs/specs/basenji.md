# Basenji: Foundation

| | |
|---|---|
| Target | `mutt_basenji` |
| First needed | M0 |
| Depends on | nothing |

Basenji holds the small, general types that every other module uses. The breed is known for not barking, and this module never logs: it returns errors and lets the caller report them.

## 1. Contents

| Type | Purpose |
|---|---|
| `Vec2`, `Rect`, `Color`, `Affine2` | 2D math. `Affine2` is a 2×3 matrix |
| `Result<T>`, `Error` | Error handling, as described in [mutt.md §5.2](mutt.md#52-errors) |
| `Handle<T>`, `SlotMap<T>` | Safe references to objects that may be destroyed |
| `Id64`, `Id128` | Random identifiers written to files as lowercase hex |
| `StringId` | An interned name that is quick to compare |
| `MUTT_ASSERT`, `MUTT_ASSERT_MAIN_THREAD` | Development checks |
| `JobSystem` (M2) | Background work |

## 2. Handles

A handle is a 32-bit slot index and a 32-bit generation. Looking up a handle succeeds only if both match.

```cpp
template <class T> struct Handle { uint32_t index = 0; uint32_t generation = 0; };

template <class T> class SlotMap {
public:
    Handle<T> insert(T value);
    T* get(Handle<T>);          // nullptr if the object is gone
    bool erase(Handle<T>);
};
```

- Generation 0 is never issued, so a default handle is always invalid.
- Erasing increases the slot's generation, so old handles stop working.
- A slot whose generation reaches the maximum is retired and never reused. A handle can therefore never refer to a newer object.
- Pointers from `get` are temporary and must not be stored across frames.

## 3. Assertions

A failed assertion calls a replaceable handler. The default prints to standard error and stops the program. Beagle installs one that also writes to the log, and Terrier installs one that fails the current test.

The main thread is recorded at startup. `MUTT_ASSERT_MAIN_THREAD()` compares it with the calling thread.

## 4. Later milestones

### 4.1 M2: Job system

```cpp
Job<Image> job = jobs.submit(Priority::Normal, [bytes = std::move(bytes)](JobContext& ctx) {
    return decodePng(bytes, ctx);          // returns Result<Image>
});
job.then(*this, [this](Result<Image> image) { /* main thread, step 1 */ });
```

- The pool has one worker fewer than the number of hardware threads, with a minimum of one and a maximum of eight.
- Work with high priority starts first. Jobs that wait for the disk use two threads of their own, so they do not block calculations.
- `job.cancel()` prevents a job from starting. A running job can check `ctx.cancelled()` and stop early. After cancelling, `then` is not called.
- Waiting for a job from inside another job is not allowed, which rules out that kind of deadlock. The main thread may wait.
- Destroying a `Job` does not cancel it, but its `then` is skipped if the owner given to `then` no longer exists.
- When the program closes, waiting jobs are cancelled and running ones are finished.
- Jobs never receive a `World`, `GameObject`, or `Component`, as described in [mutt.md §4](mutt.md#4-threading).

Tests can use a pool with no workers. Jobs then run on the main thread in a fixed order, so results are repeatable.

**Details**

- A job system must be destroyed before whatever its jobs use.
- `wait()` returns the result of one job. If the job has not started, the main thread runs it itself, so waiting never depends on a free worker. The function given to `then` is not called afterwards.
- An owner is anything that has `JobOwner` as a base or a member. The jobs notice when it is destroyed.
- An exception inside a job becomes an error result.

## 5. Tests

- Handles stay unique through 100,000 create and destroy cycles, and stale handles return nothing.
- A slot at its last generation is retired.
- Matrix composition, inversion, and decomposition match known values.
- The main-thread assertion fires on another thread.
- In M2: cancelled jobs never call back. 10,000 small jobs finish correctly under thread sanitizer.
- From M2: assets loaded on workers match those loaded on the main thread.

## 6. Requirements owned

| Requirement | Where |
|---|---|
| ARC-006 | §4.1 |
| ARC-007 | §3 and [mutt.md §4](mutt.md#4-threading) |
| ARC-008 | §4.1 |
