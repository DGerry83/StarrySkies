# Options Analysis: Community Shaders Post-Upscale Star Rendering
## Date: 2026-12-28
## Phase: 3 — Options Analysis and Strategic Recommendation
## Evidence Base: `DISCOVERY_REPORT.md`, `RESEARCH_SYNTHESIS.md`

## Decision Goal

Rasterize catalog Gaussian splats at final output resolution while preserving skyline occlusion, HDR exposure, Game/Smooth bloom, tonemapping, motion-vector responsibilities, OG/AE support, optional CS operation, and the existing CS-off renderer.

RenderDoc is optional. CS's own previews/telemetry and targeted Starry Skies instrumentation are the planned evidence path.[^1^]

## Approach A: Starry Skies-Only Early RenderEffectRange Wrapper (Recommended First)

**Description**: Install a Starry Skies wrapper at `DrawWorld::Render_UI -> ImageSpaceManager::RenderEffectRange` during `F4SEPlugin_Load`. CS installs its temporal wrapper later at `PostPostLoad` and saves Starry Skies' wrapper as its original call target. At runtime, CS resolves SR and full-size chain inputs, then calls Starry Skies, which renders the cached catalog frame before invoking the original imagespace chain.[^2^]

At type-5 dispatch, Starry Skies caches the sidereal-adjusted `EngineFrame` and consumes the vanilla sphere only when deferred rendering is armed. At the later seam it refreshes logical target views, selects output or render-size dimensions from live engine state, renders once, and clears the pending record.

| Factor | Assessment |
|--------|------------|
| Implementation Effort | Medium: one additional native call-site hook, pending-frame lifecycle, resolution/target refresh, diagnostics, and tests. The splat shaders and D3D11 renderer remain substantially reusable. |
| Risk Level | Medium-high during prototype: exact OG/AE bytes/signature, hook shutdown order, current-thread proof, and pending-frame fallback require verification. |
| Compatibility | CS remains optional and no CS build or exported ABI is required. Existing immediate rendering remains the CS-off/unscaled path. |
| Frame Generation | Source predicts late star color without a corresponding late shared FG motion update. FG-off isolation comes first; FG acceptability is a separate promotion gate.[^3^] |
| GPU Cost | One catalog draw at output resolution. No additional full-screen composite or private color target is inherent to this approach. |
| Technical Debt | Bounded resolution-selection and pending-frame policy in Infrastructure. No CS private-resource linkage. |
| Future Extensibility | The seam could support other post-SR additions, but no general framework is needed for this feature. |

**Structural Implications**:

- Add an Infrastructure-native imagespace call-site hook with the same install verification, rollback, and shutdown discipline as the existing type-5 hook.
- Add a value-owned pending-frame record; do not retain `Pass`, `Property`, or `Geometry` pointers.
- Reuse `RenderSession::Render` and `D3D11StarRenderer::Render` after rebuilding the frame's target/viewport snapshot.
- Keep CS/module/resolution detection and engine resource inspection out of Core and Application.
- If deferred rendering fails after consuming the sphere, disable deferred mode for later frames and restore the existing immediate path; same-frame vanilla replay is not currently available.

**Files Expected to Touch**:

- `src/Composition.cpp` — scheduling, pending-frame ownership, deferred render invocation, fallback, and diagnostics.
- New `src/Infrastructure/F4SE/PostUpscaleRenderHook.{h,cpp}` — native call-site verification, chaining, and restoration.
- `src/Infrastructure/F4SE/EngineFrameReader.{h,cpp}` or a narrow Infrastructure helper — refresh logical views and live resolution state.
- `src/Infrastructure/F4SE/RuntimeSupport.{h,cpp}` only if runtime admission policy needs extension.
- `tests/Infrastructure.Tests/` and focused Application tests for pending/resolution policy.
- `CMakeLists.txt` for new sources/tests.

**Main Tradeoff**: lowest external coupling in exchange for relying on verified hook-chain order and local resolution/provider-state inference.

---

## Approach B: Versioned CS Post-Resolve Interop Callback

**Description**: Add a small optional, versioned CS plugin ABI that lets Starry Skies register a post-resolve/pre-imagespace callback. CS invokes it after color/depth/motion publication with explicit frame identity, effective provider, render/output extents, publication/fallback state, and FG state. Starry Skies uses engine logical views rather than CS private texture pointers.

A follow-up FG extension can preserve the early frame-constant freeze while refreshing or deferring shared depth/motion capture until after the callback, using output dimensions.[^3^]

| Factor | Assessment |
|--------|------------|
| Implementation Effort | Medium-high across two repositories: ABI design/versioning, callback lifetime, CS invocation, Starry Skies discovery/registration, tests, and coordinated deployment. |
| Risk Level | Medium: fewer assumptions about hook order and provider state; new cross-plugin ABI and lifecycle risk. |
| Compatibility | CS remains optional through runtime export discovery, but post-upscale rendering requires a CS build carrying the ABI. Older CS builds retain current behavior. |
| Frame Generation | Best integration point for explicit late shared depth/motion coherence. Any refresh adds a bounded output-size pass when enabled. |
| GPU Cost | Same single catalog draw as A; callback overhead is negligible. Optional FG refresh is additional full-output work. |
| Technical Debt | A permanent compatibility contract must be versioned, documented, tested, and maintained. |
| Future Extensibility | Strongest generic interop option, but that generality is unnecessary until a second consumer exists. |

**Structural Implications**:

- Use a fixed-width C ABI/versioned descriptor at the Infrastructure boundary; do not expose C++ standard-library objects across DLLs.
- Define registration ownership, unregistration, render-thread behavior, exception containment, and callback order relative to `ReleaseRenderScale` and FG capture.
- Report explicit provider/output state instead of inferring it from dynamic-resolution ratios.
- Keep the existing immediate Starry Skies path when the ABI is unavailable.

**Files Expected to Touch**:

- The Approach A Starry Skies scheduling/renderer files, minus the independent imagespace hook if CS owns the seam.
- New Starry Skies Infrastructure CS ABI discovery/registration adapter.
- CS `TemporalRenderer`/`TemporalPipeline` or a narrow new interop module, plus the DLL export surface and tests.
- Potentially CS `TemporalFrameGenerationInputs.cpp` for late shared depth/motion refresh.

**Main Tradeoff**: explicit state and strongest FG coherence in exchange for a maintained CS compatibility surface and coordinated releases.

---

## Approach C: Private Output-Size Star Layer with Post-Upscale Composite

**Description**: At type-5 scheduling, rasterize stars at output dimensions into private color/motion targets. After CS publication, composite those targets into the engine scene/motion targets while testing against output-size main depth.

| Factor | Assessment |
|--------|------------|
| Implementation Effort | High: private MRT allocation/lifetime, a depth-valid layer path, composite shaders, output-size resize handling, the later hook, and additional diagnostics/tests. |
| Risk Level | High: more resource/state transitions, more complex motion blending, depth handling across two passes, and greater fallback surface. |
| Compatibility | Can be Starry Skies-only with the same hook-chain requirement as A; no CS ABI is inherently required. |
| Frame Generation | Has the same late shared FG input issue as A unless Approach B-style refresh is added. |
| GPU Cost | Output-size catalog draw plus private-target writes and a full-output composite/readback of color/motion. Additional memory and bandwidth are inherent. |
| Technical Debt | A second rendering path and composite pipeline must remain visually equivalent to the direct renderer. |
| Future Extensibility | Useful only if direct engine-target rendering at the seam proves impossible or a separate star layer becomes independently necessary. |

**Structural Implications**:

- Add private output-size color/motion resources and resize/device-loss recovery.
- Add a composite path that preserves existing scene/motion contents and tests full-size depth correctly.
- Keep allocations outside the hot path and bound all resource lifetimes.
- Reuse catalog transforms and PSF generation, but add a second integration-specific pixel path.

**Files Expected to Touch**: Approach A files plus `D3D11StarRenderer` or a new private-layer renderer, new HLSL composite source(s), shader build wiring, and additional real-WARP tests.

**Main Tradeoff**: an isolated star layer in exchange for substantial extra complexity, memory, bandwidth, and failure modes without solving FG coherence by itself.

---

## Approach D: Pre-Upscale PSF/Exposure Compensation

**Description**: Keep the current immediate draw and adjust sigma/flux from the live render/output ratio to make stars survive temporal reconstruction more effectively. CS's existing masks and motion inputs remain unchanged.

| Factor | Assessment |
|--------|------------|
| Implementation Effort | Low-medium: ratio detection, compensation policy, settings/tests, and visual tuning. |
| Risk Level | Low-medium technically; high artistic uncertainty. |
| Compatibility | No new CS integration or native hook. |
| Frame Generation | Retains current pre-upscale star depth/motion behavior. |
| GPU Cost | Potentially increased splat footprint/overdraw if sigma is enlarged. |
| Technical Debt | Provider/ratio-specific artistic tuning can become a persistent maintenance burden. |
| Future Extensibility | Useful as a fallback mitigation, not as exact output-resolution rendering. |

**Structural Implications**: adjust existing render constants/policy and tests; no second render phase.

**Files Expected to Touch**: render settings/policy, `Composition.cpp` or Infrastructure ratio observation, shader constant preparation, and focused tests.

**Main Tradeoff**: smallest implementation in exchange for ratio-dependent appearance. It cannot guarantee the native PSF because the stars still pass through temporal reconstruction.

---

## Comparative Summary

| Approach | Effort | Technical Risk | CS Coupling | FG Coherence | Extra Full-Screen GPU Work | Meets Native-PSF Goal |
|---|---:|---:|---|---|---|---|
| A — Early wrapper | Medium | Medium-high | None at build time | Requires evidence; possible follow-up | None inherent | Yes, direct output-size rasterization |
| B — CS callback ABI | Medium-high | Medium | Versioned optional ABI | Best; can order late shared-input refresh | Optional FG refresh | Yes |
| C — Private layer composite | High | High | Same hook dependency as A | Same issue as A | Composite plus private MRT traffic | Yes, with more complexity |
| D — Pre-upscale compensation | Low-medium | Low-medium | Minimal | Current behavior retained | Possible extra splat overdraw | Approximate only |

## Strategic Recommendation

Choose **Approach A for the first runtime prototype**, in this order:

1. Verify the OG call-site bytes, signature, thread, hook-chain behavior, and shutdown restoration; map and verify AE separately.
2. Implement bounded diagnostics and the pending-frame/resolution policy with FG off.
3. Validate OG FSR and DLSS independently, then AE, using CS telemetry/previews and matched visual A/B tests.
4. Test FG with CS's HUD-less/conditioned-motion/final previews.
5. Move to **Approach B** if the independent hook chain cannot be proven, provider-state inference is unreliable, or FG requires explicit shared-input ordering.
6. Use **Approach C** only if direct scene/motion/depth rendering at the seam is demonstrated to be infeasible. Use **Approach D** only as a mitigation if post-upscale integration is blocked.

The main tradeoff is A's small footprint and independence versus B's explicit state and FG ordering. Current evidence justifies trying A before asking CS to maintain a new ABI.

## Promotion Gates

Approach A should not become the released default until:

- CS-off immediate rendering and all existing tests remain green.
- OG/AE hook installation, chaining, and shutdown are verified.
- One and only one catalog draw occurs for each eligible scheduled star frame.
- Output dimensions, viewport, scene/motion formats, depth, and thread are directly validated at runtime.
- Stars preserve alignment, exposure, PSF appearance, skyline occlusion, and Original/Smooth bloom in FSR and DLSS A/B review.
- Provider/spatial fallback and resolution transitions do not strand stale pending frames.
- FG behavior is accepted by visual evidence or handled through Approach B.
- GPU cost is measured at output resolution for representative catalogs.

## Open Decision Points

- If FG needs a late shared depth/motion refresh, approve a minimal versioned CS ABI/change or retain a documented FG limitation. Source evidence alone cannot settle the visual severity.
- If Approach A works technically, decide whether the feature is automatic for compatible CS upscaling or introduced first as a development setting for soak testing. No new user setting is recommended for the initial prototype.

## Sources Consulted

[^1^]: `RESEARCH_SYNTHESIS.md`, 2026-12-28, CS four SR debug views, telemetry fields, FG previews, and capture-free validation stages, confidence: high; original exact evidence is cited there.
[^2^]: `file:///C:/Users/Matt/source/repos/fallout4-community-shaders/src/Render/TemporalRenderHooks.cpp#L212-L224` and `src/Render/EngineCallSite.cpp#L127-L144`, verified 2026-12-28, resolve precedes saved `func(...)`, and "A thunk call keeps the old target as its original, so it chains", confidence: high.
[^3^]: `file:///C:/Users/Matt/source/repos/fallout4-community-shaders/src/Render/TemporalResolve.cpp#L726-L743` and `src/Render/TemporalFrameGenerationInputs.cpp#L360-L468`, verified 2026-12-28, `CaptureFrameGenerationInputs()` precedes `PerformUpscaling()`, while HUD-less color is captured later, confidence: high.
[^4^]: https://gpuopen.com/manuals/fsr_sdk/techniques/super-resolution-upscaler/, verified 2026-12-28, bloom and tonemapping are recommended post-upscale operations, confidence: high.
