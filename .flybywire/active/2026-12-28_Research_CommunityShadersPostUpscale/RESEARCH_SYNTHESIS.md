# Research Synthesis: Community Shaders Post-Upscale Star Rendering
## Date: 2026-12-28
## Phase: 2 — External Research and Precedent Analysis
## Related: `DISCOVERY_REPORT.md`

## Constraint Update

The user reports that FSR/DLSS captures have not worked and that CS itself warns about capture incompatibility. This is confirmed by the examined CS source: its RenderDoc page displays "Upscaling and frame generation may be incompatible with captures."[^1^] RenderDoc is therefore an optional bonus, not a dependency or acceptance gate.

The user also reported a possible intermittent AE catalog-startup issue, then confirmed that the current AE launch loaded and rendered the catalog. No persistence change was made, and the remainder of this research concerns upscaling.

## Research Questions

1. Is output-resolution rendering after temporal upscaling an established pipeline pattern?
2. Where should bloom and tonemapping sit relative to FSR/DLSS?
3. Which depth/motion responsibilities remain when content is drawn after super resolution?
4. Can the integration be validated without RenderDoc?
5. What precedent exists for separating frame-generation input diagnostics from SR diagnostics?

## External Precedents

### Precedent 1 — AMD FSR 3: post-upscale bloom and tonemapping

AMD's FSR 3 integration guide places tonemapping and bloom in its recommended "Post processing B" column, meaning they run after upscaling at presentation resolution. It also specifies render-resolution color/depth/motion inputs, a distinct output result, linear HDR handling, and reactive/transparency masks for alpha-blended content.[^2^]

Relevance:

- The proposed Starry Skies seam before Fallout 4's bloom and tonemapping matches AMD's recommended ordering.
- Drawing stars after FSR means they are deliberately outside FSR's color/depth/motion inputs for that frame; FSR reactive masks cannot improve content that has not been rendered yet.
- The existing pre-upscale motion-vector requirement remains valid for the current immediate renderer, while post-upscale motion is mainly relevant to later consumers and FG.

Confidence: **high** for pipeline guidance; no claim that AMD documents this exact Fallout 4 integration.

### Precedent 2 — UNIGINE: post-processing at output resolution

UNIGINE's DLSS/FSR documentation states that its default is to upscale before post-processing so those effects render at output resolution; the upscale stage can be moved later when lower-resolution effects are desired.[^3^]

Relevance:

- Output-resolution post-upscale work is a normal engine integration choice with an explicit resolution-space boundary.
- Starry Skies should choose this boundary only for catalog stars, retaining CS's existing choices for the rest of the scene.

Confidence: **high** as an architectural precedent.

### Precedent 3 — Unreal Engine: explicit output sizing and runtime visualization

Unreal documents post-process materials after TSR as full-resolution and warns that view-size properties can still describe the pre-upscale view; code must use the actual post-upscale input size. It also provides a Temporal Upscaler visualization with raw input/output buffers and states that its RHI-level DumpGPU path avoids incompatibilities with third-party temporal-upscaler binaries.[^4^]

Relevance:

- The cached Starry Skies type-5 viewport must not be reused unchanged after CS resolves. The deferred renderer must derive dimensions from output state/resource descriptions.
- Runtime-owned diagnostics are a valid replacement for external frame captures. CS already follows this pattern with frozen input/output previews and telemetry.

Confidence: **high** for the precedent and its application to resolution handling.

### Precedent 4 — NVIDIA Streamline: distinct input/output contracts

NVIDIA's DLSS guide requires render-resolution input color and final-resolution output color, along with depth and motion vectors. It also requires the host to restore command state after evaluation.[^5^]

Relevance:

- A draw after provider evaluation and publication is not a DLSS input and should not be expected to affect the current DLSS reconstruction.
- Starry Skies must continue using its complete D3D11 state scope at the new seam.

Confidence: **high**.

## CS Facilities That Replace the Capture Dependency

The examined CS checkout (`9e7422aeac53bd62abe56ca378fcf46ab2ac0a98`) provides:

| Facility | Exact capability | Use for Starry Skies |
|---|---|---|
| `render_subrect` debug preview | Frozen active render-subrect scene color | Confirm the low-resolution star input in the current renderer. |
| `render_proxy` debug preview | Frozen render-resolution proxy scene color | Diagnose proxy/extent discrepancies if the ordinary preview is unclear. |
| `motion_vectors` debug preview | Frozen provider motion-vector input | Establish the current star-vector behavior before moving the color draw. |
| `provider_output` debug preview | Frozen published `kMain` output after SR publication | Confirm the pre-imagespace, post-upscale image without RenderDoc. |
| Upscaling telemetry | Effective method, quality, full/render/active extents, dynamic ratios, publication, failures, fallbacks, missed resolve, dispatch/reset counters | Prove which path ran and whether the frame actually resolved. |
| FG debug previews | HUD-less color, conditioned depth, conditioned motion, final output | Evaluate the post-upscale color/motion ordering issue with FG enabled. |

These are source-confirmed in `TemporalDiagnostics.cpp`: four SR debug views are registered, and telemetry includes `full_width`, `full_height`, `render_width`, `render_height`, `active_width`, `active_height`, `sr_published_to_framebuffer`, `provider_failures`, `spatial_fallbacks`, `missed_resolve_frames`, and `dispatches`.[^6^]

## Pattern Synthesis

The common pattern across the sources is an explicit temporal boundary:

```text
render-resolution scene + depth + motion
  -> temporal upscaler
  -> output-resolution scene
  -> selected full-resolution rendering/post-processing
  -> tonemap/display
```

Starry Skies fits this pattern by moving only its catalog draw across that boundary. The strongest local call chain remains:

```text
CS ResolveSceneBeforeImagespace
  -> Starry Skies early-registered RenderEffectRange wrapper
  -> original imagespace/bloom/tonemap chain
```

No RenderDoc claim is needed to justify this chain. Native hook verification and runtime instrumentation provide the remaining proof.

## Capture-Free Validation Plan

### Stage A — Establish the CS baseline

1. Enable CS upscaling with FG off and select a fixed FSR or DLSS quality mode.
2. Enable CS telemetry and record the effective method, quality, full/render/active extents, dynamic ratios, publication state, dispatch count, and fallback counters.
3. Use CS's frozen `render_subrect`, `motion_vectors`, and `provider_output` previews in the same clear-night scene.
4. Record the current Starry Skies render dimensions, instance count, and exposure/PSF/bloom settings.
5. Repeat for the other provider. Do not infer provider success from the selected dropdown alone; require telemetry/publication evidence.

### Stage B — Instrument the prototype seam

Add development diagnostics with transition/one-shot logging, bounded counters, and no steady-state allocation:

- engine frame identity and thread ID at type-5 scheduling and deferred rendering;
- cached render dimensions and unjittered-matrix validity;
- output `State::screenWidth/screenHeight`, live dynamic-resolution ratios, and selected viewport;
- scene/motion/depth resource dimensions and formats obtained from the actual borrowed views;
- presence of GS/HS/DS and same-render-thread validation;
- counts for scheduled, deferred, full-size resolved, render-size fallback, succeeded, failed, and stale/cancelled pending frames;
- one log per resolution/provider/fallback transition, with failures rate-limited.

These values replace the specific pipeline-state facts that a capture would have supplied. Resource descriptions and call counts are direct runtime evidence; they do not claim to visualize depth unless a dedicated debug copy is added.

### Stage C — Visual and numerical A/B matrix

Use the same save, camera, game time, weather, exposure, size mode, bloom mode, and catalog for:

1. CS off + current immediate rendering (native visual reference).
2. CS FSR/DLSS + current immediate rendering (known poor reconstruction).
3. CS FSR/DLSS + deferred post-upscale rendering (candidate).

Review:

- static PSF shape, apparent size, exposure, and catalog alignment;
- shimmer during a stationary hold and a slow camera pan;
- skyline occlusion and bright/dark halos around foreground edges;
- Original and Smooth bloom, including EV5 and EV8;
- render-size fallback frames and provider history resets;
- 109k first, then 250k/400k after correctness is established.

Use CS `provider_output` as the pre-stars HDR-scene reference for the deferred path. A normal final-frame screenshot provides the post-bloom/post-tonemap result. The existing Starry Skies alignment JSON/star-layer BMP path can provide matching projected star coordinates and an output-size isolated PSF reference; it does not by itself prove final compositing.

### Stage D — Targeted readback only if needed

If logs plus CS previews leave a specific question unresolved, add an explicit user-triggered, development-only readback at the deferred seam. Copy a small scene/motion/depth region to staging before and after the star draw, then write the result outside the render hot path. This is preferable to making full-frame readback a recurring runtime cost.

### Stage E — Frame generation

After FG-off correctness:

1. Enable FG and use CS's HUD-less color, conditioned motion, conditioned depth, and final previews.
2. Confirm whether stars appear in HUD-less color without corresponding late motion, as the source ordering predicts.
3. Test stationary and rotating cameras for star doubling, streaking, or brightness pumping in generated frames.
4. Propose a minimal CS shared depth/motion refresh only if this mismatch is visible or required by the integration contract. Preserve the early frame-constant freeze and use output dimensions for any late refresh.

### Stage F — Performance

Measure the deferred star draw with D3D11 timestamp/disjoint queries and deferred result collection, avoiding a synchronous GPU stall. Report render/output extents, provider, quality, FG state, catalog count, PSF, bloom mode, and sample count. Compare against the existing native 109k/250k/400k draw measurements without treating them as the same pipeline configuration.

## Updated Feasibility Verdict

**CONTINUE to options analysis.** RenderDoc availability changes the evidence collection method, not the candidate architecture. CS's own previews and telemetry cover provider state and input/output inspection; targeted Starry Skies instrumentation covers the new hook, resource contract, resolution selection, and draw/fallback counts.

The first runtime prototype should isolate SR with FG off. FG remains part of the overall investigation through CS's dedicated FG previews and the later shared-input coherence test.

## Gaps / Dead Ends

- A working FSR/DLSS `.rdc`: **NOT FOUND**; the user reports repeated unsuccessful attempts, and CS warns of possible incompatibility.
- Direct external precedent for catalog stars rendered after Fallout 4 CS upscaling: **NOT FOUND** in the searched NVIDIA, AMD, Epic, UNIGINE, and RenderDoc sources. The recommendation synthesizes their general pipeline guidance with local CS source.
- Runtime equivalence between the examined CS checkout and every installed OG/AE build: **NOT FOUND** without matching build logs.
- Actual post-upscale skyline quality and FG artifacts: **NOT FOUND** until runtime A/B testing.

## References

[^1^]: `file:///C:/Users/Matt/source/repos/fallout4-community-shaders/features/RenderDoc/src/RenderDoc.cpp#L697-L704`, verified 2026-12-28, "Upscaling and frame generation may be incompatible with captures.", confidence: high.
[^2^]: https://gpuopen.com/manuals/fsr_sdk/techniques/super-resolution-upscaler/, verified 2026-12-28, "Post processing B" includes "Tonemapping" and "Bloom"; "Color buffer | Render" and motion vectors support render or presentation resolution, confidence: high.
[^3^]: https://raw.githubusercontent.com/unigine-engine/ai-docs/main/ai_docs/md_docs/principles/render/upscaling/index.md, verified 2026-12-28, "By default, upscaling is applied **before** any post-processing effects are rendered, so the effects are rendered at the output resolution.", confidence: high.
[^4^]: https://dev.epicgames.com/documentation/unreal-engine/temporal-upscalers-in-unreal-engine?application_version=5.2, verified 2026-12-28, "This means that they are running at full resolution and are different from the view size" and "there is no incompatibility with third-party temporal upscalers' binaries" for RHI DumpGPU, confidence: high.
[^5^]: https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuideDLSS.md, verified 2026-12-28, "DLSS requires depth, motion vectors, render-res input color and final-res output color buffers" and "Host is responsible for restoring state on the command list", confidence: high.
[^6^]: `file:///C:/Users/Matt/source/repos/fallout4-community-shaders/src/Render/TemporalDiagnostics.cpp#L7-L28` and `#L622-L720`, verified 2026-12-28, four registered SR views and telemetry fields including `full_width`, `render_width`, `sr_published_to_framebuffer`, `provider_failures`, `spatial_fallbacks`, and `dispatches`, confidence: high.
