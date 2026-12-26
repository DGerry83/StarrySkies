# Chunk Contract: Render Settings and Validator
## Plan: Starry Skies
## Date: 2026-12-26
## Chunk ID: C04
## Advances Milestone: G2

### Scope
- Add render settings types/defaults for EV, size modes, sigma values, bloom, extinction, and dimming.
- Add exact validation and TheStars-compatible bloom UI conversions.
- Add focused Core tests.

### Inputs
- C02 `ValidationResult` type.
- Approved defaults/ranges in `CONFIGURATION_SPEC.md`.

### Outputs
- `src/Core/Rendering/RenderSettings.h` and `RenderSettingsValidator.h/.cpp`.
- `tests/Core.Tests/RenderSettingsTests.cpp`.

### Constraints
- Core-only, no external dependencies or I/O.
- Defaults: EV 3, Legacy 0.5 px, Angular 1 arcmin, Game bloom, SoftHdr, threshold 0.08, intensity 0.5, extinction/dimming 0.
- `reference/08-native-interop.md` applies to per-frame settings use: no process-global state, zero per-call allocation, and no acquired resources.
- Do not add ACES/sRGB controls or optional depth/motion toggles.

### Verification
- Test defaults, every range boundary and out-of-range value, enum rejection, non-finite values, bloom UI mappings, and reset semantics.
- Compile and run `RenderSettingsTests.cpp` with zero errors/failures.

### Rollback
- Revert only the listed files; do not alter other chunks.
