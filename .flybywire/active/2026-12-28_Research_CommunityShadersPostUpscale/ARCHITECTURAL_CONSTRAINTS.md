# Architectural Constraints Identified
## Community Shaders Post-Upscale Star Rendering
## Date: 2026-12-28
## Related: `DISCOVERY_REPORT.md`, `RESEARCH_SYNTHESIS.md`, `OPTIONS_ANALYSIS.md`

## Hard Constraints (Non-Negotiable)

### Runtime and Dependency Boundaries

- Support OG 1.10.163 and AE 1.11.240 only. Verify OG first and map AE independently using the correct Ghidra context before native implementation.
- Community Shaders remains optional. CS-off, CS-on without upscaling, and missing/older CS interop must retain the existing immediate renderer.
- No second D3D device, deferred context, runtime download, or mandatory CS dependency.
- Use the engine immediate context and logical engine scene/motion/depth views. Do not link Starry Skies to CS private texture objects.
- Preserve the vanilla type-5 sky scheduler, weather/interior visibility behavior, and single-draw behavior.

### Layering

- Preserve strict Core ← Application ← Infrastructure dependency direction.
- Keep D3D11, F4SE, Windows, and CS types out of Core and Application interfaces.
- `EngineFrame` remains a value-owned Application contract. Engine frame identity may be added as data if needed; native hook handles and D3D views may not be exposed beyond the existing borrowed-view infrastructure boundary.
- `src/Composition.cpp` remains the concrete Infrastructure construction site.

### Render Correctness

- Render into linear pre-tonemap scene color before the original imagespace chain so Game/Smooth bloom and tonemapping continue to apply. AMD likewise recommends post-upscale bloom and tonemapping.[^1^]
- Bind both scene color and motion-vector outputs. Depth testing is mandatory and depth writes remain disabled.
- Use unjittered current/previous view-projection and current/previous sidereal sky transforms. Post-upscale drawing must not reintroduce CS's render-size jitter.
- Derive output dimensions and viewport from live output state/actual resource descriptions at the deferred seam. Do not reuse the cached render-size viewport unchanged; Unreal explicitly distinguishes pre-upscale view size from post-upscale target size.[^2^]
- Preserve unrelated scene color, depth, and motion. Only covered star fragments may change Starry Skies' scene/motion outputs.
- Preserve catalog alignment, exposure, selected Angular/Legacy size behavior, and Original/Smooth bloom semantics.

### Native Hook Proof and Lifecycle

- Verify exact OG/AE call-site bytes, expected/foreign call target, rel32 encoding, callee signature, calling convention, thread, and runtime behavior before enabling the new hook.
- Verify the intended installation order: Starry Skies call-site wrapper during plugin load; CS temporal wrapper at `PostPostLoad`; CS saves the prior target as its original. CS source explicitly supports chaining a foreign target.[^3^]
- Installation must fail closed with exact-byte/target checks, protected writes, instruction-cache flush, rollback, and diagnostics.
- Shutdown must restore the live call site only when the expected owned patch is still present. It must not overwrite a later third-party hook or free a trampoline that can still be referenced.
- Define behavior if CS is unloaded, reinitialized, or changes its hook target. No unsupported live unhook ordering should be assumed.

### Pending-Frame Ownership and Fallback

- Cache only value data required for rendering. Never retain the type-5 `Pass`, `Property`, `Geometry`, or other engine object pointers for later dereference.
- Tag pending work with engine frame identity and consume it exactly once.
- Clear pending work on successful draw, render failure, fallback, scene/visibility transition, shutdown, and stale-frame rejection.
- Consume the vanilla sphere only when a deferred render attempt is validly armed. Otherwise run the original type-5 dispatch.
- If deferred rendering fails after the sphere was consumed, disable deferred mode for subsequent frames and restore the immediate path. The design must acknowledge the possible missing catalog draw on that failed frame; no unsafe saved-pass replay is permitted.
- Render-size/provider fallback frames must still produce a bounded same-frame catalog render attempt before imagespace or restore immediate behavior on later frames.

### Hot Path, State, and Resources

- Zero steady-state heap allocation in hook and deferred-render paths. Catalog I/O, JSON work, preview publication, UI work, shader compilation, and resource creation stay outside the per-frame seam.
- Logging is one-shot, transition-based, or rate-limited with fixed/bounded state. No per-frame formatted logging.
- Capture and restore all modified D3D state on every exit path through the existing state-scope discipline.
- Every trampoline, native query, staging texture, D3D view, and CS registration has a named release point on success, partial initialization failure, shutdown, and device-loss paths.
- Any explicit readback is development-only and user-triggered. Recurring synchronous full-frame staging/map operations are forbidden in the render hot path.
- GPU timestamp results are collected asynchronously with disjoint handling; no blocking query wait in the measured frame.

### Frame Generation

- Treat FG input coherence as a required investigation gate. CS captures shared depth/motion before SR and HUD-less color after imagespace, so post-upscale star motion is not automatically included in shared FG inputs.[^4^]
- The first prototype isolates SR with FG off. Promotion requires FG visual evidence using CS's HUD-less color, conditioned motion/depth, and final previews.
- If late shared depth/motion refresh is necessary, preserve CS's early frame-constant freeze and use output dimensions. Do not shift camera constants blindly or sample full-size textures with stale render extents.
- A CS interop patch requires direct runtime evidence and a minimal versioned contract; it is not part of the first Approach A prototype.

### Evidence and Acceptance

- RenderDoc is optional and cannot be an acceptance dependency. CS itself warns that upscaling/FG may be incompatible with captures.[^5^]
- Require direct runtime logs for effective provider/state, dimensions, viewport, target formats, thread, draw count, fallback, and errors.
- Require matched native/current-upscaled/deferred visual A/B evidence for FSR and DLSS on OG and AE.
- Test stationary shimmer, slow camera motion, skyline occlusion/halos, EV5/EV8, Original/Smooth bloom, resolution transitions, and provider fallback.
- Preserve and run the full existing test suite. Add focused tests because the project already has a test suite: hook bytes/chaining/restoration, pending lifecycle, stale frames, resolution selection, invalid targets, wrong thread, state restoration, and fallback.
- Measure output-size GPU cost with provider, quality, render/output extents, FG, catalog count, PSF, and bloom context.

## Soft Constraints (Trade-offs)

- A small Infrastructure resolution-selection helper is reasonable, but a general post-upscale framework is unnecessary until another consumer exists.
- `D3D11StarRenderer` should be reused unchanged if its existing validation accepts the refreshed frame. A render-mode flag or new shader variant is justified only by observed differences.
- Public render settings and persistence schemas should remain unchanged during the prototype. A development-only toggle can be considered for soak testing after correctness is established.
- Direct state/resource logging is preferred over new readback code. Targeted readback is acceptable only for a specific unresolved question.
- Approach A is preferred for minimal coupling; Approach B becomes preferable if explicit provider state or FG ordering proves necessary.
- Native performance targets remain empirical. Output-size rendering is expected to change pixel/overdraw cost, but no fixed budget is invented before measurement.

## Risk Areas

| Area | Failure Mode | Required Control |
|---|---|---|
| Call-site hook order | Starry Skies runs before CS resolve or after the imagespace chain | Prove actual saved-target chain and one deferred draw at the required seam. |
| Shutdown with co-hosted hooks | Restoring bytes removes CS/another mod's patch or frees a live target | Ownership checks, chain-aware shutdown policy, and exact restoration tests. |
| Resolution-space mismatch | Correct stars rendered with stale render-size viewport/target constants | Live output dimensions and resource-description validation. |
| Pending-frame lifetime | Stale sky appears in an interior/weather transition or draws twice | Engine frame tag, exactly-once consumption, and stale cancellation counters. |
| Deferred failure | Vanilla sphere already consumed; catalog draw fails | Disable deferred mode afterward, bounded error reporting, and no saved-pass replay. |
| CS provider fallback | No full-size resolve even though upscaling was requested | Detect live ratio/output state and retain a render-size before-imagespace attempt. |
| Bilinear-upscaled depth | Missing stars or halos around skyline edges | Static/moving skyline A/B review; targeted depth readback only if needed. |
| Motion after SR | Incorrect assumption that late vectors affect the completed SR resolve | Document consumer boundary; validate downstream/FG separately. |
| FG shared-input ordering | Star color is present without corresponding late shared motion | CS FG previews and minimal late-refresh interop if evidence requires it. |
| Smooth bloom | Cached target/view data references the wrong resolution or stale resource | Refresh logical views before rendering and keep existing Blur15 hook ordering. |
| Hot-path diagnostics | Allocations, log floods, or readback stalls distort frame time | Fixed counters, transition logs, asynchronous timestamps, explicit readback only. |

## Native Interop / Hot-Path Checklist Verdicts

- **Process-global state:** the native hook intentionally modifies game call-site bytes for the session. All other process-global state is out of scope. The patch must be ownership-checked and restored on every valid shutdown path; CS/third-party chain ownership must be respected.
- **Hot-path allocation:** required verdict is zero steady-state allocation. Any exception must be removed or hoisted to initialization/configuration change; no recurring allocation is accepted for diagnostics.
- **Resource-acquisition symmetry:** the implementation roadmap must enumerate trampoline allocation/write/flush/patch stages and every rollback/free path, plus optional query/readback resources and any CS callback registration. Existing `D3D11StateScope` restoration must remain active on every render return.

## Migration Complexity

No public settings, catalog, STRC, translation, or save-schema migration is required for the recommended Approach A prototype.

If Approach B is selected, its new CS ABI needs explicit versioning and older-CS fallback, but no user-data migration. If a future user-facing compatibility setting is approved, it requires a separate settings-schema/default/UI decision; it is not implicit in this research.

## Decision

The constraints permit a bounded Approach A prototype. Native call-site proof, pending-frame safety, and runtime output-state validation are the first gates. FG coherence and any CS patch remain evidence-driven follow-up work.

## References

[^1^]: https://gpuopen.com/manuals/fsr_sdk/techniques/super-resolution-upscaler/, verified 2026-12-28, "Post processing B" includes "Tonemapping" and "Bloom", confidence: high.
[^2^]: https://dev.epicgames.com/documentation/unreal-engine/temporal-upscalers-in-unreal-engine?application_version=5.2, verified 2026-12-28, post-TSR materials run at full resolution and view size can differ from target size, confidence: high.
[^3^]: `file:///C:/Users/Matt/source/repos/fallout4-community-shaders/src/Render/EngineCallSite.cpp#L127-L144` and `src/PCH.h#L75-L82`, verified 2026-12-28, foreign call targets are accepted for chaining and `T::func` receives the prior call target, confidence: high.
[^4^]: `file:///C:/Users/Matt/source/repos/fallout4-community-shaders/src/Render/TemporalResolve.cpp#L726-L743` and `src/Render/TemporalFrameGenerationInputs.cpp#L360-L468`, verified 2026-12-28, shared depth/motion capture precedes SR and HUD-less color is captured after imagespace, confidence: high.
[^5^]: `file:///C:/Users/Matt/source/repos/fallout4-community-shaders/features/RenderDoc/src/RenderDoc.cpp#L697-L704`, verified 2026-12-28, "Upscaling and frame generation may be incompatible with captures.", confidence: high.
