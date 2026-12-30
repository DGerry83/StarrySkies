# Chunk Contract: Post-Upscale Pending Frame and Resolution Policy
## Plan: Community Shaders Post-Upscale Star Rendering — Phase 2
## Date: 2026-12-30
## Chunk ID: C02
## Advances Milestone: Phase 2 — Pending Frame and Resolution Policy

### Scope
- Add a value-owned Infrastructure pending record containing `EngineFrame`, engine `frameCount`, render-thread ID, armed state, and terminal shutdown state.
- Implement exactly-once consume, stale-frame rejection, wrong-thread rejection, clear-on-consume/failure/fallback/shutdown, and zero steady-state allocation.
- Add a pure resolution-selection policy covering cached render dimensions/viewport, output dimensions, live dynamic ratios, and actual scene/motion/depth allocation descriptions.
- Select full output only at unit dynamic ratios with valid full-size targets; otherwise select a validated render-size fallback for scaled ratios.
- Add a narrow `PostUpscaleFrameReader` that reads engine frame/output/ratio state, re-resolves logical scene/motion/depth views, inspects actual D3D texture descriptions, and applies the policy to a value-copied frame.
- Refactor only the existing target-resolution tail of `EngineFrameReader` into a reusable borrowed-view snapshot helper.
- Keep all deferred scheduling/rendering disabled; do not modify Composition behavior in Phase 2.

### Inputs (must exist before starting)
- Phase 0 native evidence and Phase 1 automated/runtime gates all PASS.
- User approval to proceed to Phase 2 received 2026-12-30.
- `EngineFrame` value contract and existing `EngineFrameReader` logical target IDs.
- Pinned CommonLib `BSGraphics::State::frameCount`, `screenWidth/screenHeight`, and render-target-manager dynamic ratios.
- Updated CS `DropRenderScale()` evidence: unit ratios and dynamic resolution disabled after publication.

### Outputs (must be created/changed)
- New `src/Infrastructure/F4SE/PostUpscaleFramePolicy.{h,cpp}`.
- New `src/Infrastructure/F4SE/PostUpscaleFrameReader.{h,cpp}`.
- Scoped `EngineFrameReader.{h,cpp}` target-snapshot refactor.
- New focused `tests/Infrastructure.Tests/PostUpscaleFrameTests.cpp` and CMake targets/sources.
- Build/verifier/full CTest and staged DLL evidence.
- No Composition activation, pending member, render callback, or deferred draw in this phase.

### Constraints
- Strict Core ← Application ← Infrastructure. D3D/Windows/RE types stay out of Core/Application and out of the pure policy interface.
- `EngineFrame` remains value-owned. Never retain `Pass`, `Property`, `Geometry`, or other native scheduler pointers.
- `reference/08-native-interop.md` applies:
  - **Process-global state:** no new hook, patch, engine write, D3D state mutation, or CS modification. Helpers only read engine state and borrowed views.
  - **Hot-path allocation:** zero steady-state allocation in pending/resolution loops. D3D description lookup uses bounded local objects and balances every `GetResource`/interface reference.
  - **Resource-acquisition symmetry:** no ownership of engine target views. Any temporary COM resource/interface acquired for `GetDesc` is released on every success/failure path. No device, texture, view, query, or staging allocation is added to production.
- Require `R11G11B10_FLOAT` scene, `R16G16_FLOAT` motion, valid main depth, nonzero matching allocation extents, finite valid viewport, finite ratios in `(0,1]`, and current nonzero engine frame identity.
- Render-size fallback uses the CS/engine truncation rule `uint32_t(outputExtent * ratio)` and preserves the cached viewport. Output mode uses top-left `(0,0)`, full output extent, and cached depth range.
- No runtime downloads, second device/context, readback, shaders, settings, schemas, translations, catalogs, or CS dependency.

### Verification
- Pending tests: arm/consume once, repeated empty consume, replacement rejection, stale and wrong-thread clearing, success/failure/fallback clearing, shutdown rejection, value-copy independence, and zero allocation over a measured loop.
- Resolution tests: output-size, scaled fallback, non-unit one-axis ratios, invalid/zero/nonfinite/greater-than-one ratios, zero/mismatched extents, wrong formats, missing depth, nonfinite viewport, and cached/expected render-size mismatch.
- Refresh tests: current/stale frame identity, logical-to-physical re-resolution, missing/wrong views, output/fallback frame application, preserved transforms/matrices/sequence, live-state reads, and actual WARP `GetDesc` formats/extents/refcount balance.
- Standard build, post-build plugin verifier, and full CTest must pass; stage the resulting DLL and verify built/staged hashes/exports/metadata.
- Static diff audit confirms deferred rendering remains disabled and no public settings/data formats changed.

### Rollback
- Revert only the new policy/reader/tests and scoped target-snapshot refactor if verification fails. The existing Phase 1 pass-through and immediate renderer remain independent.
- No runtime/data rollback is required because Phase 2 has no activation or persistent changes.
