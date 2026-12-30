# Chunk Contract: OG Deferred Post-Upscale Rendering Integration
## Plan: Community Shaders Post-Upscale Star Rendering — Phase 3
## Date: 2026-12-30
## Chunk ID: C03
## Advances Milestone: Phase 3 — Deferred Integration and Diagnostics

### Scope
- Add a testable Infrastructure coordinator for immediate/deferred scheduling, pending ownership, fixed counters, and the deferred-failure latch.
- Split `Composition`'s current `RenderCatalog` tail into existing preparation and a shared prepared-frame render helper.
- Arm only for OG, installed/registered post-upscale hook, observed CS module, currently scaled render extent, valid prepared frame, active published catalog, and an unlatched coordinator.
- Consume the vanilla type-5 draw only when deferred work is armed or already pending for the same frame; preserve immediate rendering/fallback otherwise.
- At the post-upscale callback, consume pending once, reject stale/wrong-thread work, refresh actual targets/resolution, update `LastStarFrame`, and call the shared render helper exactly once.
- Latch deferred mode off after wrong-thread, refresh, or render failure; never replay the saved engine pass. Later eligible frames use immediate rendering.
- Clear pending and disable callbacks before hook/backend teardown.
- Add fixed counters and bounded transition/one-shot diagnostics for scheduling, frame/thread identity, dimensions/ratios/formats/viewports, mode, success/failure/stale/cancelled counts, and latch state.

### Inputs (must exist before starting)
- Phases 0–2 complete with all gates PASS and user approval to enter Phase 3.
- Runtime-verified OG `PostUpscaleRenderHook` chain and same-render-thread evidence.
- Tested `PostUpscalePendingFramePolicy`, `PostUpscaleResolutionPolicy`, and `PostUpscaleFrameReader`.
- Existing `RenderSession`, D3D11 MRT renderer, state scope, and Smooth bloom integration.

### Outputs (must be created/changed)
- New `src/Infrastructure/F4SE/PostUpscaleRenderCoordinator.{h,cpp}` and focused tests.
- Scoped `Composition.cpp` preparation/render split, deferred callback, diagnostics, activation, and shutdown.
- CMake source/test additions and Phase 3 evidence records.
- Staged OG DLL and runtime validation showing one output-size MRT draw at the intended seam and functional immediate fallback.
- No public settings/schema/translation/catalog/shader changes.

### Constraints
- OG only. AE retains the existing immediate renderer and no post-upscale hook/admission change.
- CS remains optional. CS-off, CS-on/unscaled, missing hook/catalog, invalid frame, or latch-off scheduling remains immediate.
- Strict Core ← Application ← Infrastructure; no native/D3D/CS types enter Core/Application.
- Never retain native pass/property/geometry pointers. Pending owns only the Phase 2 value record.
- Exactly one catalog render attempt for an armed scheduled frame; repeated callback is a no-op and same-frame repeated scheduling cannot produce a double draw.
- Stale pending is cleared without rendering. Wrong-thread/refresh/render failures clear pending, latch deferral off, log once, and skip only the failed frame's catalog draw.
- `reference/08-native-interop.md` applies:
  - **Process-global state:** no new patch site. Existing Phase 1 hook and D3D immediate-context rendering are used; all D3D state remains under `D3D11StateScope` restoration.
  - **Hot-path allocation:** zero steady-state coordinator/callback/render-policy allocation. Initialization/generator pump behavior stays in the existing preparation path. No formatted per-frame logs, recurring readback, or new GPU resource allocation.
  - **Resource-acquisition symmetry:** pending owns no COM/native engine resources. Refreshed views remain borrowed. No query/staging/device/view is created. Backend shutdown retains its existing ownership and runs after pending/callback disable.
- Keep `D3D11StarRenderer` and shaders unchanged unless direct focused/runtime evidence demonstrates a defect.
- Render-size fallback still attempts the deferred draw before imagespace; deferred failure affects later frames only.

### Verification
- Coordinator/integration fakes cover every immediate/deferred gate, same-frame re-schedule, exactly-once callback, no double draw, stale/no-callback replacement, wrong-thread, refresh/render failure latch, later immediate recovery, shutdown, and zero allocation.
- Existing Phase 1/2, RenderSession, D3D renderer/state/bloom tests remain green.
- Standard build, independent verifier, and complete CTest suite pass on the DLL deliverable.
- Stage the verified DLL with matching built/staged hashes/exports/metadata.
- OG runtime with FSR and FG off: direct bounded logs establish scheduled/deferred engine frame/thread identity, output dimensions/full viewport or explicit fallback, actual target formats/extents, one successful deferred draw, no stale/duplicate/failure latch, and unchanged immediate behavior in CS-off/unscaled/fallback cases.
- Write Phase 3 runtime evidence; full provider visual A/B and artistic acceptance remain Phase 4.

### Rollback
- On any integration failure, clear pending and latch deferral off; subsequent type-5 frames use the existing immediate renderer. No saved-pass replay.
- Revert the coordinator/Composition/test changes if automated or runtime evidence shows unsafe chaining, double-draw, stale rendering, or unrecoverable fallback. Phase 1 pass-through remains safe with callbacks disabled.
- No persistent/data rollback is required.
