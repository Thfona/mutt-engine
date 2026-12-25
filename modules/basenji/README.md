# Basenji: foundation

Basenji has the small types that every other module uses: math, errors, handles, names, and jobs. It depends on nothing, and never logs. It returns errors, and lets the caller report them.

## What is in it

| Header | Contents |
|---|---|
| `result.h` | `Result<T>`, `Error`, and the macros `MUTT_TRY` and `MUTT_TRY_ASSIGN`. Every function that can fail as expected returns a `Result` |
| `handle.h` | `Handle<T>`, a reference that knows when its target is gone, and `SlotMap`, which hands them out |
| `math.h` | `Vec2`, `Rect`, `Color`, `Affine2` |
| `jobs.h` | `JobSystem`, for work on other threads whose results arrive on the main thread |
| `string_id.h`, `id.h` | Names that are fast to compare, and the random IDs in files |
| `assert.h` | `MUTT_ASSERT`, and the check that something runs on the main thread |

## How to use it

```cpp
Result<int> half(int number) {
    if (number % 2 != 0) {
        return Error(ErrorCode::InvalidArgument, "the number is odd");
    }
    return number / 2;
}

Result<int> quarter(int number) {
    MUTT_TRY_ASSIGN(const int two, half(number));  // returns the error, if there is one
    return half(two);
}
```

## More

- [Specification](../../docs/specs/basenji.md): all details, and the reasons behind them
