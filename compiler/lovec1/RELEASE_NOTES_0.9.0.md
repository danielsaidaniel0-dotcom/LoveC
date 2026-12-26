# LoveC Native Compiler 0.9.0

## Typed Array Improvements

- Added typed array parameters to functions.
- Added typed array return types from functions.
- Added support for empty arrays when the expected type is known.
- Added support for array-returning function calls in expressions.
- Added typed array reassignment, including reassignment to empty arrays.
- Added semantic checks for incompatible array types.
- Rejected unsupported nested array element types.

## Testing

- Expanded the native compiler test suite to 67 tests.
- All 67 tests pass.
