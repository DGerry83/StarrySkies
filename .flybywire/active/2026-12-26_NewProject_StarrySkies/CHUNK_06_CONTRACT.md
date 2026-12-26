# Chunk Contract: Recipe Model and Validator
## Plan: Starry Skies
## Date: 2026-12-26
## Chunk ID: C06
## Advances Milestone: G2

### Scope
- Add schema/algorithm v1 generation recipe with all 21 editable fields and defaults.
- Add exact schema, range, finite-value, and cross-field validation.
- Add focused Core tests.

### Inputs
- C02 `ValidationResult` type.
- TheStars `recipe.schema.json`, `default.recipe.json`, and `SettingDescriptor.cpp`.

### Outputs
- `src/Core/Generation/GenerationRecipe.h` and `RecipeValidator.h/.cpp`.
- `tests/Core.Tests/RecipeTests.cpp`.

### Constraints
- Core-only, deterministic, no external dependencies or I/O.
- Preserve every field/default/range and the rules `maxMagnitude > minMagnitude + 1.17` and `heroCount <= count/4`.
- Algorithm version is fixed at 1; this chunk does not perform file I/O or generation.

### Verification
- Test default recipe, every editable field's invalid range, schema/algorithm rejection, magnitude and hero cross-field failures, and non-finite values.
- Compile and run `RecipeTests.cpp` with zero errors/failures.

### Rollback
- Revert only the listed files; do not alter other chunks.
