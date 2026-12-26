# Chunk Contract: Renderer, Catalog, and Generation State Rules
## Plan: Starry Skies
## Date: 2026-12-26
## Chunk ID: C07
## Advances Milestone: G2

### Scope
- Add explicit renderer, catalog, and generation state enums and legal transition functions.
- Add tests for success, fallback, loading, generation, cancellation, and invalid transitions.

### Inputs
- Approved state machines in `DESIGN_SPEC.md` and `INTEGRATION_CONTRACT.md`.

### Outputs
- `src/Core/State/RendererState.h`, `CatalogState.h`, and `GenerationState.h`.
- `tests/Core.Tests/StateTests.cpp`.

### Constraints
- Core-only, header-only where practical, no external dependencies or I/O.
- `reference/08-native-interop.md` applies to per-frame renderer state use: no process-global state, zero per-call allocation, and no acquired resources.
- Unsupported runtime must never reach `Active`; late generation results must not publish.

### Verification
- Test every legal transition and representative illegal transitions, including device failure, unsupported runtime, previous-catalog retention, supersession, and stale-result rejection.
- Compile and run `StateTests.cpp` with zero errors/failures.

### Rollback
- Revert only the listed files; do not alter other chunks.
