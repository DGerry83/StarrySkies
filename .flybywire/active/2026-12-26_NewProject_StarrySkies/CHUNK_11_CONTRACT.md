# Chunk Contract: JSON Recipe and Schema
## Plan: Starry Skies
## Date: 2026-12-26
## Chunk ID: C11
## Advances Milestone: G3

### Scope
- Add `IRecipeRepository` and a TheStars-compatible JSON recipe repository using the pinned source.
- Add `default.recipe.json` and `recipe.schema.json` from commit `1993eafb5f930ba3b36c513d7a7cae8932992e40`.
- Add tests for deterministic recipes, schema rejection, cross-field validation, and safe saves.

### Inputs
- C06 recipe model/validation and C08 filesystem/atomic/result primitives.
- TheStars pinned `JsonRecipeRepository`.

### Outputs
- `src/Infrastructure/Persistence/JsonRecipeRepository.h/.cpp`.
- `assets/config/default.recipe.json` and `recipe.schema.json` copied read-only from the pinned source.
- `tests/Infrastructure.Tests/JsonRecipeRepositoryTests.cpp`.

### Constraints
- Preserve all 22 keys, schema/algorithm versions, exact required keys/no extras, and cross-field rules.
- Use the exact full commit pin, not a moving branch or dirty checkout.
- Atomic writes only; invalid recipes and failed writes preserve prior data.
- `reference/08-native-interop.md` applies: no process-global state, no render-hot-path I/O, and complete temp/handle cleanup.

### Verification
- Verify default recipe and all 22 keys, deterministic repeat load/save, malformed JSON, unknown versions, missing/extra keys, magnitude/hero failures, save refusal, and original-byte preservation.
- Compile and run `JsonRecipeRepositoryTests.cpp` with zero errors/failures.

### Rollback
- Revert only the listed files; do not alter other chunks.
