# Chunk Contract: Catalog Rotation
## Plan: Starry Skies
## Date: 2026-12-26
## Chunk ID: C03
## Advances Milestone: G2

### Scope
- Implement active right-handed catalog Euler rotation in X-then-Y-then-Z order using degrees.
- Reuse the catalog vector type from C02 and add deterministic Core tests.

### Inputs
- C02 catalog types and `ValidationResult` contract.
- TheStars rotation formulas and approved metadata range 0–360 degrees.

### Outputs
- `src/Core/Catalog/CatalogRotation.h` and `CatalogRotation.cpp`.
- `tests/Core.Tests/CatalogRotationTests.cpp`.

### Constraints
- Core-only, deterministic, no external dependencies or I/O.
- `reference/08-native-interop.md` applies because rotation is used per frame: no process-global state, zero per-call heap allocation, and no acquired resources.
- Preserve exact X/Y/Z operation order and right-handed formulas.

### Verification
- Test identity, each axis at 90 degrees, combined rotation against an independently computed expected vector, zero vector, and 360-degree normalization behavior.
- Compile and run `CatalogRotationTests.cpp` with zero errors/failures.

### Rollback
- Revert only the two source files and one test file; do not change other chunks.
