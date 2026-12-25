# LoveC Native Compiler 0.7.0

## Release highlights

LoveC 0.7.0 introduces the first integer-array implementation.

### New language features

- Integer array literals:
  `scores := [90, 85, 100]`
- Indexed array reads:
  `love_say scores[0]`
- Indexed array assignments:
  `scores[0] = 95`
- Array iteration:
  `love_for score in scores ... end`
- Array length:
  `love_count(scores)`

### Safety and validation

- Runtime array bounds checking.
- Negative index detection.
- Integer-only array element validation.
- Integer-only array index validation.
- Array assignment type checking.
- Loop-variable scope validation.
- Empty arrays rejected until type inference is implemented.
- Calls to `main` rejected; it is the program entry point.

### Loop behavior

- Array iteration supports nested loops.
- `love_break` exits the current loop.
- `love_continue` advances to the next iteration.

### Current limitations

- Arrays currently contain integers only.
- Empty arrays are not supported.
- Array parameters and return values are not supported.
- Array allocations are managed by the existing allocation manager
  and remain allocated until program cleanup at main return.

### Validation

- Full regression suite: 49 tests.
- Array runtime and semantic regression coverage.
- Existing compiler regression tests retained.

## Compatibility

This release builds on LoveC Native Compiler 0.6.0.
