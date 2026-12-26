# Chunk Contract: D3D State Scope and Pass-Through Proof
## Plan: Starry Skies
## Date: 2026-12-26
## Chunk ID: C15
## Advances Milestone: G4

### Scope
- Add fixed-capacity D3D11 state capture, comparison, release, and RAII restoration for every state class the catalog renderer will modify.
- Wire C13/C14 into Composition with bounded diagnostics and a frame-reader override that proves Starry Skies' read path leaves pipeline state unchanged.
- Build a deployable OG pass-through test. Runtime output/capture verification is the explicit user checkpoint after this chunk.

### Inputs (must exist before starting)
- C13 runtime gate and C14 exact OG pass-through/frame reader; standard CTest 14/14 PASS.
- `C14_NATIVE_EVIDENCE.md`, confirmed clear vanilla capture, and current `Composition::Initialize` version logging.

### Outputs (must be created/changed)
- `src/Infrastructure/Rendering/D3D11StateScope.h/.cpp`.
- `tests/Infrastructure.Tests/D3D11StateScopeTests.cpp`.
- Parent integration may change `src/Composition.cpp/.h`, `src/Infrastructure/F4SE/StarRenderHook.*` only if a defect is found, and CMake test/source lists.
- `D3D11StateSnapshot` owns only the references returned by D3D Get calls, supports capture/compare/restore/release, and is non-copyable.
- `D3D11StateScope` captures on construction and restores then releases on destruction on every normal/early/exception exit.

### Constraints
- Capture/restore exactly the states the renderer may modify: IA input layout/topology/vertex and index buffers; VS/PS shaders and class instances; VS/PS constant buffers, SRVs, and samplers; blend state/factor/sample mask; depth-stencil state/reference; rasterizer/viewports/scissors; and OM RTVs/DSV. Do not claim coverage for unmodified GS/HS/DS/SO/predication state.
- Use fixed D3D limits, no heap allocation in capture/compare/restore/release. Every Get-returned interface/class instance is released exactly once on every path. No copy semantics that could double-release.
- Snapshot comparison is non-restoring. `D3D11StateScope` is the only automatic restoration path. Null context/capture overflow or incomplete capture must be reported and cleaned safely.
- Pass-through proof wraps only `EngineFrameReader::Read` using C14's existing frame-reader override. Capture immediately before and after the reader, compare, and release. Do not restore around the original engine dispatch; its own state changes are vanilla behavior judged by matched captures.
- Composition evaluates C13 before install. Unsupported runtimes and recognized AE do not install OG code. Install failure logs a bounded status and leaves vanilla rendering active.
- Register bounded diagnostics before install. First invocation/eligible event records thread ID; first eligible frame records frame validity and logical-vs-bound scene/motion/depth view equality. Camera state comes from the embedded shadow state at `BSGraphics::Context +0x1B70`, never `RendererData +0x00`. Any `OMGetRenderTargets` diagnostic must release all returned views on every path and run only once.
- No catalog drawing, sphere suppression, render-state mutation, second device, DMUI work, or AE mapping. C14's original dispatch remains exactly once per pass.
- Native-interop checklist applies: document permanent-for-session hook state, zero steady-state allocation, and complete D3D/executable-memory cleanup. Controlled shutdown restores the hook; process exit itself is not a new in-game callback.
- Keep CS off and preserve the current flattened MO2 deployment layout. Do not alter game captures/executables or external projects.

### Verification
- Use a real WARP D3D11 device/context in standard tests: change each captured state class, verify scope restoration, comparison behavior, null handling, and balanced reference counts on success and failure paths.
- Prove snapshot capture/compare/release alone does not alter current pipeline state. Run focused and standard tests with zero warnings/errors/failures.
- Rebuild the DLL, run `verify_plugin.py`, and stage it to `dist/StarrySkies-DEV/F4SE/Plugins/StarrySkies.dll` with matching SHA-256.
- OG user runtime checkpoint: load a clear-night exterior, inspect the Starry Skies log for install/first-invocation/eligible/frame-valid/target-equality/state-equality records, and take a matched pass-through RenderDoc capture. Confirm vanilla stars and skyline output are unchanged and no double draw/crash occurs.
- C15 implementation is ready for the runtime checkpoint when build/tests/deployment pass. Do not claim milestone G4 runtime PASS until the user supplies the runtime result/capture.

### Rollback
- Revert only the C15 state-scope/test and integration changes. Preserve verified C13/C14 files unless an implicated defect requires their focused re-verification. Remove the deployed C15 DLL by restoring the prior staged artifact through normal file copy, never destructive Git operations.
