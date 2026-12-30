# Phase 2 Report: Pending Frame and Resolution Policy

## Date: 2026-12-30
## Verdict: PASS — all frozen gates G1–G6 satisfied

Phase 2 adds tested Infrastructure policies for deferred work without activating deferred rendering. `Composition` has no pending member, post-upscale render callback, resolution call, or new dispatch disposition. The Phase 1 pass-through and existing immediate renderer remain the only active rendering paths.

## Implemented components

### Pending-frame policy

`PostUpscaleFramePolicy.{h,cpp}` provides:

- a value-owned `PendingPostUpscaleFrame` containing `EngineFrame`, engine `frameCount`, render-thread ID, and armed state;
- valid/nonzero arm admission and double-arm rejection;
- exactly-once consume that clears the pending record before returning ownership to the caller;
- stale/zero engine-frame rejection and wrong/zero thread rejection, both clearing pending state;
- explicit fallback clearing and terminal shutdown that clears pending and rejects later arm/consume;
- no native pass/property/geometry storage and no steady-state allocation.

### Resolution policy

The pure policy uses cached `EngineFrame` data, output dimensions, live ratios, and allocation descriptions without D3D/RE/CS types.

- Unit width and height ratios select `OutputSize` with a full `(0,0)` output viewport and cached depth range.
- Any valid scaled axis selects `RenderSizeFallback`, preserving the cached viewport.
- Scaled expected extents use `min(output, uint32_t(float(output) * ratio))`, matching CS's truncation rule.
- Scene format is checked as DXGI `R11G11B10_FLOAT` (`26`); motion as `R16G16_FLOAT` (`34`).
- Scene/motion/depth must be valid, nonzero, and match output allocation extents.
- Invalid cached frames/viewports, zero output, nonfinite/nonpositive/greater-than-one ratios, wrong formats, missing depth, and all extent mismatches fail closed.

### Refresh reader and target reuse

`PostUpscaleFrameReader.{h,cpp}`:

- reads `BSGraphics::State::frameCount`, `screenWidth/screenHeight`, and target-manager dynamic ratios;
- validates expected/current engine frame identity;
- re-resolves logical scene `1`, motion `32`, and depth `1` through a reusable `EngineFrameReader::ResolveTargets` borrowed-view snapshot;
- inspects actual `ID3D11Texture2D` allocation descriptions through temporary COM references released on every path;
- applies output/fallback selection while preserving sequence, sky transforms, matrices, camera data, and fade values;
- fails with default/invalid output rather than returning a renderable frame on stale or invalid state.

The production default refresh is OG-only. Existing target-map behavior remains available to the original `EngineFrameReader::Read`; no AE mapping is inferred or activated here.

## Focused verification

Final direct result:

```text
PostUpscaleFrameTests cases=7 checks=98 failures=0
PASS: PostUpscaleFrameTests
```

Coverage includes:

- pending value-copy independence, separate engine/hook identities, double-arm, exactly-once/repeated consume, stale/zero frame, wrong/zero thread, fallback clear, invalid arm, and terminal shutdown;
- zero heap allocation across 200 arm/consume iterations;
- output-size and scaled/single-axis/truncated fallback selection;
- invalid ratios, output/cached/target extents, formats, missing depth, nonfinite viewport, and cached/live-ratio mismatches;
- failed apply leaving the original frame unchanged;
- live-state reads and injected current/stale refresh;
- logical-to-physical target resolution and null engine pointers;
- real-WARP scene/motion/depth `GetDesc` validation and texture/view refcount balance;
- end-to-end WARP logical resolution → actual descriptions → output/fallback frame construction, including a missing re-resolved view failure.

Build iterations corrected test mock issues and verified the exact SDK DXGI constants (`R16G16_FLOAT=34`, depth view `D24_UNORM_S8_UINT`). The final production and test artifacts pass all checks.

## Standard verification and deployment

- Standard `cmake --build --preset windows-msvc-release`: PASS.
- Independent exports/version verifier: PASS; `F4SEPlugin_Query`, `F4SEPlugin_Load`, `F4SEPlugin_Version`; version `1.0.1.0`; OG `1.10.163` and AE `1.11.240` metadata.
- Full CTest: **36/36 PASS**, zero failures, **11.28 seconds**.
- Existing `EngineFrameReader`, `StarRenderHook`, `PostUpscaleRenderHook`, D3D state, star renderer, and bloom suites all pass.
- Built/staged DLL SHA-256: `77767ef86d723ad07f51f8799e2df9f6269eac9db7a07de50bb8310f48360c88`.
- Staged path: `dist/StarrySkies-DEV/F4SE/Plugins/StarrySkies.dll`; staged verifier PASS.
- `git diff --check`: PASS. No Composition activation or public data/settings/shader files are in the Phase 2 diff.

## Frozen gate verdicts

| Gate | Verdict | Evidence |
|---|---|---|
| G1 — pending ownership/identity/lifetime/allocation | PASS | Pending tests, value-copy audit, 200-iteration allocation loop |
| G2 — output/fallback resolution and failure matrix | PASS | Pure resolution tests |
| G3 — refresh/logical views/descriptions/refcounts | PASS | Injected and real-WARP tests |
| G4 — no activation/global mutation/public changes | PASS | Scoped diff and Composition search |
| G5 — standard build/verifier/full CTest | PASS | 36/36 result above |
| G6 — staged hash/verifier/documentation | PASS | Matching hash and updated companion records |

**Phase 2 session verdict: CONTINUE.** Phase 3 may integrate prepared-frame scheduling, exactly-once deferred rendering, fallback latching, and bounded diagnostics after separate approval. Runtime visual validation becomes an activation gate in Phases 3–4; Phase 2 itself changes no runtime rendering behavior.
