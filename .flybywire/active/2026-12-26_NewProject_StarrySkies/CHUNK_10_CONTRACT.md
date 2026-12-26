# Chunk Contract: JSON Settings and Schema
## Plan: Starry Skies
## Date: 2026-12-26
## Chunk ID: C10
## Advances Milestone: G3

### Scope
- Add `ISettingsRepository`, versioned settings snapshot, JSON repository, and settings schema.
- Add tests for round-trips, invalid input, future schemas, migration backups, and last-valid behavior.

### Inputs
- C04 render settings, C06 generation recipe, C08 filesystem/atomic/result primitives.
- nlohmann/json 3.12.0.

### Outputs
- `src/Application/Settings/ISettingsRepository.h`.
- `src/Infrastructure/Persistence/JsonSettingsRepository.h/.cpp`.
- `assets/config/settings.schema.json`.
- `tests/Infrastructure.Tests/JsonSettingsRepositoryTests.cpp`.

### Constraints
- Persist rendering settings, active catalog path, UI state, diagnostics preference, and current generator recipe.
- Atomic writes only. Unknown future schemas are preserved without overwrite; known migrations create `.bak` first.
- Invalid input retains last-valid in-memory state and never silently rewrites the source.
- `reference/08-native-interop.md` applies: no process-global state, no render-hot-path I/O, and complete temp/handle cleanup.

### Verification
- Test default/fully populated round-trip, every persisted field, invalid ranges/types/keys, unknown future schema, migration backup, failed writes preserving original bytes, and source preservation on invalid input.
- Compile and run `JsonSettingsRepositoryTests.cpp` with zero errors/failures.

### Rollback
- Revert only the listed files; do not alter other chunks.
