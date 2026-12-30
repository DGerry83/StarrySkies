# Phase 3 Implementation Report: OG Deferred Integration

## Date: 2026-12-30
## Status: Technical/runtime gates PASS; cloud architecture decision remains before Phase 4

Phase 3 activates deferred catalog rendering for eligible scaled OG+CS frames. The new coordinator owns scheduling and failure state; `Composition` performs the existing preparation, then either renders immediately or caches a value-owned frame for the post-resolve callback.

## Integration behavior

- Deferred arming requires OG, installed hook, registered callback, observed `FO4CommunityShaders.dll`, valid prepared frame, active published catalog, nonzero engine frame/thread/output, and render extent no larger than output with at least one smaller axis.
- CS-off, CS-on/unscaled, missing hook/catalog, invalid state, and latch-off cases use the existing immediate render tail and original-once fallback.
- Armed or same-frame already-pending scheduling consumes the vanilla type-5 pass. Pending stores only `EngineFrame`, engine frame ID, and thread ID.
- The callback consumes pending before any refresh/render, rejects stale/wrong-thread work, refreshes current logical targets and resolution, updates `LastStarFrame` through the shared render helper, and calls `RenderSession::Render` exactly once.
- Wrong-thread, refresh, and render failures clear pending and latch deferral off. No saved engine pass is replayed; later eligible frames render immediately.
- Shutdown shuts down the coordinator before disabling the hook callback and tearing down type-5/backend resources.
- `D3D11StarRenderer`, shaders, public settings/data formats, and CS were not changed.

## Diagnostics

Fixed coordinator counters cover immediate/deferred scheduling, already-pending, consumed, succeeded, failed, stale, cancelled, and wrong-thread events plus pending IDs and latch state.

Composition logging is bounded:

- one first deferred scheduling record with engine frame, hook sequence, thread, cached/output extents, and ratios;
- at most eight resolution/mode transition records with cached/active/output dimensions, ratios, actual scene/motion/depth extents and formats, viewport/depth range, instances, draw state, counters, and latch;
- at most four stale records;
- one deferred-disable latch record;
- existing Phase 1 hook diagnostics remain capped at four.

There is no recurring readback, new GPU resource, or per-frame formatted post-upscale log.

## Focused integration verification

```text
PostUpscaleRenderCoordinatorTests cases=5 checks=38 failures=0
PASS: PostUpscaleRenderCoordinatorTests
```

The fake hook/reader/backend driver verifies:

- every immediate scheduling gate and immediate-render original fallback;
- armed/already-pending consumption and exactly one callback render attempt;
- repeated callback no-op and no immediate/deferred double draw;
- stale callback and never-completed pending replacement;
- explicit cancellation;
- wrong-thread, refresh, and render failure latches with later immediate recovery and no same-frame replay;
- shutdown cancellation and post-shutdown immediate behavior;
- zero allocation over 200 integrated schedule/callback frames with exactly 200 deferred draws.

## Standard verification and deployment

- Standard DLL build: PASS.
- Independent exports/version verifier: PASS; version `1.0.1.0`, OG `1.10.163`, AE `1.11.240`.
- Full CTest: **37/37 PASS**, zero failures, **10.45 seconds**.
- Phase 1 hook, Phase 2 frame policy/reader, EngineFrameReader, RenderSession, D3D state/renderer, and bloom suites remain green.
- Built/staged DLL SHA-256: `e1afe4cc8b737925573e3c31e217c4477b0ccb68d9dce7a10810ec05be1ccfcb`.
- Staged path: `dist/StarrySkies-DEV/F4SE/Plugins/StarrySkies.dll`; staged verifier PASS.

## Gate status

| Gate | Verdict | Evidence |
|---|---|---|
| G1 — arming conditions/immediate fallback | PASS | Coordinator matrix and Composition audit |
| G2 — value ownership/exactly once/stale/no double draw | PASS | Fake-pipeline integration tests |
| G3 — refresh/shared tail/LastStarFrame/diagnostics | PASS | Source audit plus sustained full-size MRT logs and user visual parity |
| G4 — failure latch/recovery/shutdown | PASS | Failure matrix and Composition shutdown order |
| G5 — bounded diagnostics/zero allocation | PASS (static); runtime log audit under G7 | Counter/log caps and 200-frame allocation loop |
| G6 — standard build/verifier/full tests/scope | PASS | 37/37 and scoped source diff |
| G7 — staged OG FSR FG-off output-size MRT runtime | PASS | 1398 successful scheduled/deferred frames, zero failure/stale/latch, immediate secondary fallback, and user visual acceptance |

## Runtime failure and correction update

The original staged build was rejected for fixed-camera/flickering output and stars over clouds. Ratio-matched pre-callback world scheduling corrected the camera/flicker defect. Sustained FSR FG-off evidence reaches **1398 scheduled/deferred/succeeded frames with zero failure/stale/cancel/latch**. The user confirms heading/flicker resolved, Smooth bloom working, and good visual parity against CS-off. Phase 3 technical/runtime gates are PASS.

Cloud correctness remains a separate architecture blocker requiring pre-cloud CS interop, a cloud-aware composite, or cloudy-sky immediate fallback. See `RATIO_GATE_RUNTIME_EVIDENCE.md`, `SMOOTH_AND_PARITY_VALIDATION.md`, and `RUNTIME_FAILURE_INVESTIGATION.md`; Phase 4 awaits that decision.
