# Implementation Roadmap: Community Shaders Post-Upscale Star Rendering
## Date: 2026-12-28
## Assumed Decision: Approach A — Starry Skies-Only Early RenderEffectRange Wrapper
## Source: `OPTIONS_ANALYSIS.md`, `ARCHITECTURAL_CONSTRAINTS.md`

## Execution Status

- **2026-12-30:** Phase 0 **PASS**. Correct OG program identity, exact call bytes/target, full ABI, return behavior, thread hypothesis, and updated CS chain mechanics are recorded in `OG_POST_UPSCALE_NATIVE_EVIDENCE.md`. The selected OG call site is VA `0x1428571AF` / RVA `0x28571AF`; the original target is `0x1427D9E70`. Updated CS main revision `4868b3d932fd77df94de10aef9d3072b7045e491` retains the required foreign-target saved-function chain.
- **2026-12-30:** Phase 1 **PASS**, including OG runtime G7. `PostUpscaleRenderHook` and Composition lifecycle/diagnostics are implemented with OG-only admission, direct/island rel32 patching, foreign chaining, rollback, and ownership-aware shutdown. Focused result is **8 cases/172 checks/0 failures**; full suite is **35/35 PASS**. Built/staged DLL SHA-256 is `8cc9ef7cfffff55c034b0cc1b966711f7cbc14f85964d04b217b58595c64e8bc`. User tested all requested configurations successfully. Preserved FSR logs explicitly show CS chaining the exact Starry Skies island and a same-render-thread foreign caller with one bounded diagnostic. Deferred rendering remains disabled. See `PHASE1_IMPLEMENTATION_REPORT.md` and `OG_PHASE1_PASS_THROUGH_RUNTIME_VALIDATION.md`.
- **2026-12-30:** Phase 2 **PASS**. Value-owned pending frame/thread identity, exactly-once/stale/shutdown policy, output/render-size selection, logical-view refresh, and actual D3D allocation-description validation are implemented. Focused tests pass **7 cases/98 checks**, including 200-iteration zero allocation and real-WARP end-to-end output/fallback refresh. Full suite is **36/36 PASS**; built/staged DLL SHA-256 is `77767ef86d723ad07f51f8799e2df9f6269eac9db7a07de50bb8310f48360c88`. Evidence: `.flybywire/active/2026-12-30_CommunityShadersPostUpscale_Phase2Policy/PHASE2_REPORT.md`.
- **2026-12-30:** Phase 3 technical/runtime gates **PASS**. The coordinator requires pre-callback scheduling plus non-unit live ratios and exact ratio-matched cached extents. Sustained evidence is **1398 scheduled/deferred/succeeded with zero failure/stale/cancel/latch**. User confirms heading/flicker resolved, Smooth bloom working, and good CS-off/FSR visual parity. Tested DLL SHA-256 is `2e8ded9cb45e05e5a12eea5a12719bd9f2f50d1343fa1547ca257b304cdfe9ad`. Cloud correctness remains a separate architecture blocker; Phase 4 awaits a pre-cloud CS interop/composite/fallback decision. See `RATIO_GATE_RUNTIME_EVIDENCE.md`, `SMOOTH_AND_PARITY_VALIDATION.md`, and `RUNTIME_FAILURE_INVESTIGATION.md`.
- **2026-12-30:** Option 1 contained CS interop is implemented and automated-verification green on `feature/post-upscale-celestial-interop` in `C:/Users/Matt/source/repos/fallout4-community-shaders-DGFork/build/worktrees/post-upscale-celestial-interop`, based on fresh upstream main `4868b3d932fd77df94de10aef9d3072b7045e491`. CS provides a generic versioned post-resolve callback and output-size vanilla-cloud transmittance without any Starry Skies code or dependency. Full plugin/exports, focused ABI/blend/WARP **32 checks**, unit **4/4**, and OG/AE shader **3/3** suites pass; built DLL SHA-256 is `bae939dd07cc5fc8923ac0fdf08b42deaef6b7be03ae0a3be44e0f1d0194ae48`. CS commit `90f300e479c3c710b4f3b7fc1d65ac535fe2dda0` is pushed to DGFork using Conventional Commit `feat(render): add celestial composition interop`; owner review/PR discussion is next and no upstream PR has been opened. Final committed CS package DLL SHA-256 is `2a8d0ab28bb958356741a592e1482756bae5ea2b5a6171bbacc0e49c94580718`. The separate Starry Skies consumer is implemented with dynamic registration, fail-closed mask application, active-rectangle UVs, and double-draw avoidance; focused ABI **30 checks**, renderer WARP **16 cases/342 checks**, and full **38/38** suites pass. Starry Skies 1.1.0 adds default-off diagnostic logging and remains unpublished pending CS merge/Nexus release; final staged DLL SHA-256 is `5a08c90f54d9adf4570fd0c9ca70a0f70e4766def6f581ae701cfc32226b0b78`, with full **38/38** suites and 171 translations passing. Runtime logs confirm **1546 scheduled/deferred/succeeded with zero failure/stale/cancel/latch**, valid masks, and correct FSR scales. User confirms crisp stars and correct cloud extinction/occlusion with upscaling off and across tested modes; the cloud visual gate passes. Contract: `docs/deviations/CelestialComposition.md` in the CS worktree.

## Scope

Implement an optional output-resolution catalog draw at the CS post-resolve/pre-imagespace seam. The existing type-5 hook remains the scheduler. CS-off and unscaled rendering use the current immediate path. Public settings, catalog formats, persistence schemas, translations, and UI remain unchanged for the prototype.

The first runtime configuration is OG with FSR/DLSS and frame generation off. AE receives an independent native mapping after OG proof. FG evaluation is a later gate. Approach B is outside this roadmap unless runtime evidence stops Approach A; that requires a new user decision.

## Phase Breakdown

| Phase | Deliverable | Dependencies | Est. Complexity | Exit Gate |
|---|---|---|---|---|
| 0 | OG native call-site evidence ledger | Approved Approach A; correct OG Ghidra tab supplied | Medium | Exact bytes, target, signature, calling convention, and thread hypothesis recorded; no implementation before proof |
| 1 | OG pass-through `PostUpscaleRenderHook` with chain-safe lifecycle and tests | Phase 0 | High | Pass-through works with CS on/off; full suite passes; no render behavior change |
| 2 | Pending-frame and output/render-size selection policy with focused tests | Phase 1 | Medium | Exactly-once/stale/fallback/resolution cases pass without enabling deferred rendering |
| 3 | OG deferred renderer integration and bounded runtime diagnostics | Phases 1–2 | High | Output-size MRT draw occurs once at the intended seam; immediate fallback remains functional |
| 4 | OG FSR/DLSS runtime A/B validation and visual acceptance | Phase 3; user runtime review | Medium | Provider-specific quality, occlusion, bloom, alignment, fallback, and stability gates pass with FG off |
| 5 | AE native mapping, implementation, and matched runtime validation | OG Phases 0–4; correct AE Ghidra tab supplied | High | AE native/runtime evidence matches OG; no OG regression |
| 6 | FG coherence evaluation and decision | Phases 4–5; CS FG previews | Medium | FG accepted by evidence, or a separate Approach B/limitation decision is requested |
| 7 | Performance, soak testing, documentation, and release-mode decision | Phases 4–6 | Medium | Measured cost, full regression suite, deployment evidence, and explicit automatic/default decision |

## Critical Path

### Phase 0 — OG Native Evidence

1. Request the correct OG Ghidra tab. Call `get_program_info` before any other Ghidra operation and record program identity/hash.
2. Resolve `RE::ID::DrawWorld::Render_UI` and the CS lead offset `0x9F` for `DrawWorld::Render_UI -> ImageSpaceManager::RenderEffectRange`.
3. Record exact bytes at the rel32 call site, decoded original target, `RenderEffectRange` identity, full thunk signature, argument registers/stack, return behavior, and surrounding instructions.
4. Establish the expected render thread from existing type-5 evidence and identify what must be checked at runtime.
5. Verify that a five-byte Starry Skies thunk patch can save the current engine/foreign target and that CS's later `write_call<5>` will save the Starry Skies detour as its `func`.
6. Write `OG_POST_UPSCALE_NATIVE_EVIDENCE.md`. Do not infer AE addresses from OG.

**Artifact**: `OG_POST_UPSCALE_NATIVE_EVIDENCE.md` with byte/address/signature evidence and explicit unknowns.

### Phase 1 — Pass-Through Hook and Chain-Safe Lifecycle

Add `src/Infrastructure/F4SE/PostUpscaleRenderHook.{h,cpp}` and focused Infrastructure tests.

Design requirements:

- Validate the `E8 rel32` call site and expected original/foreign target before patching.
- Save the current call target as the original function. The detour initially does nothing except invoke that target.
- Use protected writes and instruction-cache flush with rollback on every partial-install failure.
- Keep callbacks registration-only before installation, matching the existing hook discipline.
- Install during `Composition::Initialize`, before CS's `PostPostLoad` temporal-hook installation.
- Support two shutdown states:
  - **Owned outer patch:** if the live call site still targets Starry Skies, restore the original five bytes.
  - **Chained inner pass-through:** if CS/another mod now targets its own later wrapper, do not overwrite that wrapper. Disable Starry Skies callbacks and leave our detour as a permanent-for-session pass-through because CS may still call it. No live trampoline is freed.
- Reject unexpected byte/target states without damaging co-hosted hooks.
- Expose bounded state snapshots for installation, chaining, callback, and shutdown diagnostics.

Tests:

- expected engine target and pre-existing foreign target installation;
- malformed opcode/wrong target/protect/write/flush failures and rollback;
- pass-through argument/return forwarding;
- outer-owner shutdown restoration;
- later-CS-wrapper shutdown preserving the CS patch and leaving a functional pass-through;
- repeated shutdown and callback rejection after shutdown;
- no stale callback invocation or resource free through a retained chain.

Runtime checkpoint:

- CS off: original imagespace output unchanged.
- CS on/upscaling off: pass-through unchanged.
- CS FSR/DLSS: confirm the runtime chain is CS resolve → Starry Skies pass-through → original imagespace through bounded transition logs.

Run the standard build/verifier and full CTest suite. Do not enable deferred star scheduling in this phase.

### Phase 2 — Pending Frame and Resolution Policy

Keep policy testable without D3D or CS types in Application/Core.

1. Add an Infrastructure pending record containing:
   - value-copied `EngineFrame`;
   - engine frame count captured separately from the hook sequence;
   - pending/armed state.
2. Add narrow pure resolution-selection inputs/outputs for:
   - cached render dimensions/viewport;
   - output `screenWidth/screenHeight`;
   - live dynamic width/height ratios;
   - valid actual scene/motion/depth allocation descriptions;
   - selected `OutputSize` or `RenderSizeFallback` mode.
3. Add an `EngineFrameReader`-level refresh helper, or a narrow sibling Infrastructure helper, to re-resolve logical scene/motion/depth views and rebuild the target/viewport snapshot at the deferred seam.
4. Require `R11G11B10_FLOAT` scene, `R16G16_FLOAT` motion, valid main depth, nonzero dimensions, finite viewport, and current engine frame identity.
5. Use output dimensions/full viewport when CS has released render scale. Retain cached render dimensions/viewport when the frame remains scaled.
6. Leave `D3D11StarRenderer` and shaders unchanged unless a focused runtime/test failure demonstrates a required adjustment.

Tests:

- arm/consume once and repeated-callback no-op;
- stale engine frame rejection and pending clear;
- success, render failure, fallback, and shutdown clearing;
- output-size and render-size fallback selection;
- invalid/zero/mismatched extents and nonfinite ratios;
- target re-resolution and wrong/missing views;
- wrong-thread rejection;
- no native pass/property/geometry pointer retention;
- zero steady-state allocation over a measured policy loop.

Deferred rendering remains disabled until Phase 3.

### Phase 3 — OG Deferred Integration and Diagnostics

Refactor only the necessary tail of `Composition.cpp`:

1. Split the current `RenderCatalog` into:
   - existing initialization/generator pump/settings preparation;
   - a shared prepared-frame render helper that calls `RenderSession::Render`, publishes diagnostics, updates `LastStarFrame`, and reports success/failure.
2. At an eligible type-5 pass, retain immediate rendering unless all arming conditions hold:
   - supported OG runtime;
   - post-upscale hook installed and callback registered;
   - CS module observed after plugin load;
   - current render extent smaller than output extent;
   - valid frame and active published catalog;
   - deferred mode not latched off by an earlier failure.
3. When armed, store the value-owned pending frame and return `Consumed`. Otherwise preserve the current immediate `Session.Render` plus original/consumed fallback behavior.
4. At the post-upscale callback:
   - reject stale/mismatched engine frames;
   - take and clear the pending record before rendering to prevent reentrancy/double-draw;
   - refresh logical target views and select output/render-size dimensions;
   - verify the recorded render thread;
   - call the shared prepared-frame render helper exactly once.
5. On deferred failure, clear pending and latch deferred mode off for the prototype so later type-5 passes use immediate rendering. Log the latch once; do not replay a saved engine pass.
6. Update `LastStarFrame` with the refreshed output-size frame so downstream Smooth bloom uses current resources/dimensions.
7. Clear pending and disable callbacks during shutdown before backend teardown.

Add fixed-state counters and transition/one-shot logs for:

- scheduled immediate/deferred frames;
- engine frame ID and thread identity;
- cached/output/active dimensions and live ratios;
- actual scene/motion/depth dimensions/formats and selected viewport;
- output-size versus render-size fallback;
- success/failure/stale/cancelled counts;
- deferred latch state.

No per-frame formatted logging, recurring readback, or steady-state allocation.

Focused integration tests use fake hook/frame readers/backends to prove immediate/deferred dispositions, no double-draw, stale handling, deferred-failure latch, and current immediate fallback.

### Phase 4 — OG Runtime Validation with FG Off

Use CS build/commit-matched runtime configuration and record telemetry. No RDC is required.

Baseline matrix:

1. CS off + current immediate rendering.
2. CS FSR + current immediate rendering reference (previous release/current non-deferred path).
3. CS FSR + deferred rendering.
4. Repeat available DLSS cases independently.

At the deferred seam, require direct logs for:

- one scheduled and one deferred draw for the same engine frame;
- expected output dimensions/full viewport after publication;
- `R11G11B10_FLOAT` scene, `R16G16_FLOAT` motion, valid main depth;
- correct thread and valid transforms;
- no unexpected fallback/latch/stale count.

Visual review in a matched clear-night scene:

- static PSF shape/size, exposure, and catalog alignment;
- stationary shimmer and slow camera pan;
- skyline occlusion and bright/dark halos;
- Original and Smooth bloom at EV5 and EV8;
- camera cuts/history resets and provider/spatial fallback;
- interior/exterior/weather transitions and stale-pending counters.

Use CS `render_subrect`, `motion_vectors`, and `provider_output` previews plus final-frame screenshots. Existing alignment JSON/star-layer capture may support coordinate/PSF comparisons, but final visual review decides compositing quality.

Write `OG_POST_UPSCALE_RUNTIME_VALIDATION.md` with exact settings, CS telemetry, counters, screenshots, and unresolved issues. Do not start AE until OG is accepted.

### Phase 5 — AE Mapping and Validation

1. Request the correct AE Ghidra tab and call `get_program_info` before other Ghidra operations.
2. Independently verify `DrawWorld::Render_UI + 0x83` as the CS lead, exact call bytes/target, thunk signature, and runtime context.
3. Add AE admission/address data only after the ledger is complete; retain unsupported-version fail-closed behavior.
4. Run hook/policy unit tests for both runtime variants and the full suite.
5. Deploy the rebuilt DLL and matching catalogs to remote AE; verify hashes/exports/metadata.
6. Repeat Phase 4 FSR/DLSS, fallback, transition, Original/Smooth, and visual checks on AE with FG off.
7. Write `AE_POST_UPSCALE_NATIVE_EVIDENCE.md` and `AE_POST_UPSCALE_RUNTIME_VALIDATION.md`.

### Phase 6 — FG Coherence Decision

With post-upscale SR correctness established:

1. Enable FG and collect CS HUD-less color, conditioned depth, conditioned motion, and final previews.
2. Compare static and rotating-camera output for star doubling, streaking, brightness pumping, and occlusion artifacts.
3. Record whether late star color appears without corresponding late shared star motion, as the source ordering predicts.
4. Outcomes:
   - **Accepted by evidence:** document FG behavior and continue Approach A.
   - **Not accepted:** stop and present the evidence. Request a separate decision for Approach B's versioned CS interop/late shared depth-motion refresh or a documented FG limitation.
5. Do not modify CS silently under the Approach A approval.

Write `POST_UPSCALE_FG_VALIDATION.md`.

### Phase 7 — Performance, Soak, and Release Decision

1. Add asynchronous D3D11 timestamp/disjoint measurement only if existing tools cannot provide representative output-size star-draw timing. No synchronous query waits.
2. Measure representative 109k/250k/400k catalogs with provider, quality, render/output extents, FG state, size mode, exposure, and bloom recorded.
3. Soak resolution changes, provider changes, weather/interior transitions, save/reload, missing catalog, generator preview, and settings persistence.
4. Run the complete standard build, plugin verifier, and CTest suite on the final deliverable.
5. Update `docs/HANDOFF.md`, `docs/PROGRESS_LOG.md`, `.flybywire/plans/community-shaders-upscaling.md`, compatibility/fallback documentation, and performance evidence.
6. Decide explicitly whether successful Approach A becomes automatic for compatible scaled CS rendering or remains a development setting for further soak testing. No new persisted setting is added by default.

## File Map

| File | Planned Change |
|---|---|
| `src/Composition.cpp` | Arm/cache/consume deferred frames, share prepared-render helper, diagnostics, fallback latch, shutdown |
| `src/Infrastructure/F4SE/PostUpscaleRenderHook.{h,cpp}` | New rel32 call-site hook, saved-target chain, pass-through, ownership-aware shutdown |
| `src/Infrastructure/F4SE/EngineFrameReader.{h,cpp}` or narrow sibling | Refresh logical views and output/render-size target/viewport snapshot |
| `src/Infrastructure/F4SE/RuntimeSupport.{h,cpp}` | Only if separate post-upscale runtime admission data is needed |
| `src/Infrastructure/Rendering/D3D11StarRenderer.cpp` | Reuse; modify only for a demonstrated validation failure |
| `tests/Infrastructure.Tests/` | Hook lifecycle, chain/shutdown, target refresh, resolution and stale/fallback cases |
| `tests/Application.Tests/` or integration fakes | Pending scheduling/render disposition without native types in Application |
| `CMakeLists.txt` | New production/test sources |
| Research session artifacts | Native ledgers, OG/AE runtime validation, FG evidence, performance report |

No shader, public render-setting, JSON schema, translation, or catalog change is planned.

## Rollback Plan

- **Before Phase 3:** the pass-through hook has no intended rendering behavior; restore its owned call-site patch and remove the new source if proof fails.
- **After Phase 3:** latch deferred mode off to return subsequent type-5 passes to the existing immediate renderer. The post-upscale detour remains pass-through when chained inside CS.
- **Install/runtime mismatch:** fail closed before patching; existing type-5 rendering remains installed and functional.
- **Deferred render failure:** clear pending, latch deferred off, and resume immediate rendering on later eligible frames.
- **Visual/FG rejection:** stop promotion and revert the activation/integration commit while retaining useful diagnostics/tests where appropriate. Present Approach B evidence separately.
- **Data rollback:** none required; no persistent schema or catalog changes.

## Verification Checklist

- [ ] Correct OG/AE Ghidra contexts and `get_program_info` evidence recorded before native work.
- [ ] Exact call bytes, target, signature, thread, installation chain, and shutdown ownership verified.
- [ ] Existing public interfaces and settings/catalog schemas preserved.
- [ ] Strict Core ← Application ← Infrastructure direction preserved.
- [ ] CS-off and CS-on/unscaled immediate behavior unchanged.
- [ ] Exactly one catalog draw per armed eligible star frame; no stale or duplicate pending frames.
- [ ] Scene/motion/depth formats, dimensions, viewport, and thread verified at runtime.
- [ ] Depth writes remain disabled and D3D state restoration passes all exit-path tests.
- [ ] No steady-state hook/deferred-path allocation, unbounded logging, or recurring readback.
- [ ] OG FSR and DLSS visual A/B accepted with FG off.
- [ ] AE native mapping and matched visual A/B accepted.
- [ ] Original/Smooth bloom, EV5/EV8, occlusion, alignment, weather/interior, and fallback transitions pass.
- [ ] FG accepted by evidence or escalated for a separate Approach B/limitation decision.
- [ ] Output-size GPU cost measured with full context.
- [ ] `cmake --build --preset windows-msvc-release` and post-build plugin verifier pass.
- [ ] `ctest --test-dir build/windows-msvc-release -C RelWithDebInfo --output-on-failure` passes all existing and new tests.
- [ ] Final deployed OG/AE DLL/catalog hashes and exports/version metadata verified.
- [ ] Handoff, progress, compatibility, fallback, and performance documentation updated.

## Initial Execution Step

Begin Phase 0 by requesting the correct OG Ghidra tab for `Fallout4.exe` 1.10.163. Do not implement the new hook from the CS offset alone.
