# LoveC Native Compiler 0.8.0

## Typed Arrays

LoveC 0.8.0 expands array support beyond integers.

### Supported array types

- `array<int>`
- `array<float>`
- `array<bool>`
- `array<string>`

### Features

- Typed array literals.
- Explicitly typed empty arrays.
- Indexed element reads and writes.
- Type-checked array assignments.
- Typed `love_for` iteration.
- Generic `love_count` support.
- Array type validation and diagnostics.
- LLVM 23.1.8 compatibility improvements.

### Type safety

- Array elements must have consistent types.
- Array assignments must match the declared element type.
- Array indices must be integers.
- Unsupported array element types are rejected.
- Empty arrays require an explicit array type.

### Current limitations

- Array function parameters and return values are not supported yet.
- Mixed-type arrays are not supported.
- Untyped empty arrays are not supported.

### Regression testing

The development test suite contains 58 tests.

Last verified result:
58/58 tests passed.
