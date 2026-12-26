# Chunk Contract: PSF and Motion Projection
## Plan: Starry Skies
## Date: 2026-12-26
## Chunk ID: C05
## Advances Milestone: G2

### Scope
- Implement catalog-direction projection to screen-space PSF centers and sigma pixels for angular/legacy modes.
- Implement current/previous clip motion vectors using the confirmed `(-0.5,+0.5)` engine convention.
- Add independent Core math tests.

### Inputs
- C03 rotation semantics and C04 render settings.
- TheStars projection/PSF formulas and vanilla motion-vector shader evidence.

### Outputs
- `src/Core/Rendering/StarProjection.h/.cpp` and `MotionVectorProjection.h/.cpp`.
- `tests/Core.Tests/ProjectionTests.cpp`.

### Constraints
- Core-only, deterministic, no external dependencies or I/O.
- `reference/08-native-interop.md` applies to per-frame projection: no process-global state, zero per-call heap allocation, and no acquired resources.
- Behind-camera cutoff `viewZ <= 0.001`; sigma clamp 0.5–100 px; quad extent is 3.5 sigma.
- Preserve top-left pixel coordinates and current-minus-previous motion convention.

### Verification
- Test center projection, behind-camera rejection, angular and legacy sigma calculations/clamps, matrix transform, zero motion, and nonzero current/previous motion signs.
- Compile and run `ProjectionTests.cpp` with zero errors/failures.

### Rollback
- Revert only the listed files; do not alter other chunks.
