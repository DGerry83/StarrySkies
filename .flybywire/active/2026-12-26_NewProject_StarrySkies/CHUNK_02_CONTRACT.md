# Chunk Contract: Catalog Model and Validator
## Plan: Starry Skies
## Date: 2026-12-26
## Chunk ID: C02
## Advances Milestone: G2

### Scope
- Add `CatalogId`, `Catalog`, `CatalogMetadata`, `StarRecord`, and shared `ValidationResult` domain types.
- Add catalog invariant validation for metadata, records, uniqueness, directions, colors, numeric fields, and hero counts.
- Add focused Core tests without external test frameworks.

### Inputs
- `IMPLEMENTATION_PLAN.md`, `CHUNK_MAP.md`, `INTEGRATION_CONTRACT.md`.
- G1 build, metadata, deployment, and runtime initialization verified.
- TheStars STRC field semantics from the approved research.

### Outputs
- `src/Core/Catalog/{Catalog.h,CatalogMetadata.h,StarRecord.h,CatalogValidator.h,CatalogValidator.cpp,ValidationResult.h}`.
- `tests/Core.Tests/CatalogTests.cpp`.
- No production code changes outside this scope.

### Constraints
- Core has no external dependencies or Application/Infrastructure includes.
- Preserve STRC v4–v6 semantics and origin-qualified ID uniqueness.
- No I/O, native calls, global mutable state, or test frameworks.
- Test both valid data and each invalid class, including non-unit/non-finite values and duplicate IDs.

### Verification
- Compile `CatalogTests.cpp` and run it with zero errors/failures.
- Verify valid catalog, empty catalog, duplicate source IDs, invalid rotation, invalid direction, invalid colors/temperature/spectral values, and hero-count mismatch.
- Verify the test executable returns nonzero on failure and prints a named PASS result on success.

### Rollback
- Revert only the listed new files if validation is wrong; do not alter other chunks or reset/rebase.
