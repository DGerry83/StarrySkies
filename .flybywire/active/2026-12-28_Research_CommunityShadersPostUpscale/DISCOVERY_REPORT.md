# Discovery Report: Community Shaders Post-Upscale Star Rendering
## Session Date: 2026-12-28

## Status and evidence boundary

Phase 1 source archaeology is complete. This is a source-only feasibility map: the user confirmed that no FSR/DLSS-enabled RenderDoc captures are currently available. No native hook was installed, no Ghidra context was opened, and no runtime claim is made.

The Community Shaders checkout examined is `C:/Users/Matt/source/repos/fallout4-community-shaders`, `main` at `9e7422aeac53bd62abe56ca378fcf46ab2ac0a98` (`v0.5.2-dev.324`, `fix(upscaling): drop the duplicate render size in the depth upscale`). The checkout already had a modification to `src/Render/ShaderSubclassHooks.cpp`; it was left untouched.

### Original request

> Now that 1.0.0 is out and Nexus release is done, I'd like to investigate what we can do regarding rendering the stars *after* Community Shaders FSR/DLSS based upscaling takes place. I would assume we would want to start from a renderdoc capture with CS's upscaling in play, and we also have the CS source repo cloned in the repos/ folder. I think rendering after upscaling is the only way we can preserve the look of the stars.

Follow-up evidence:

> There are no upscaling enabled RDC files available

## Files in Scope

| File | Relevance | Current Role | Risk Notes |
|---|---|---|---|
| `src/Infrastructure/F4SE/StarRenderHook.cpp` | Starry Skies type-5 dispatch | Reads the sky pass and either calls the original sphere draw or consumes it after catalog rendering. | Deferred mode must not consume the only scheduled star draw without a guaranteed later render attempt. |
| `src/Infrastructure/F4SE/EngineFrameReader.cpp` | Per-frame camera/target snapshot | Captures unjittered current/previous view-projection matrices, sky transforms, logical scene/motion/depth views, and the render viewport. | Cached target dimensions and viewport must be replaced after a successful output-size resolve. |
| `src/Application/Rendering/RenderFrame.h` | Shared frame contract | `EngineFrame` owns transforms, matrices, viewport, target views, fade, and validity flags. | It has no engine frame identifier or explicit resolution-space tag. |
| `src/Infrastructure/Rendering/D3D11StarRenderer.cpp` | Existing splat renderer | Draws six vertices per catalog star into scene and motion targets with read-only depth testing and scoped state restoration. | Reusable at the later seam, but requires valid full-size views/viewport and same-thread execution. |
| `shaders/StarSplat.vert.hlsl` | PSF and motion generation | Uses `TargetSize` for projection, angular PSF size, and quad footprint; uses unjittered matrices for motion. | Output-size drawing directly restores output-pixel rasterization; angular and legacy size modes need separate visual comparison. |
| `src/Composition.cpp` | Render orchestration | `RenderCatalog` currently renders immediately and returns `Consumed`. | Needs a deferred pending-frame path without moving catalog I/O or publication into a new hot path. |
| `src/main.cpp` | Plugin-load ordering | Calls `Composition::Initialize()` from `F4SEPlugin_Load`. | This is the useful window for installing a wrapper before CS's `PostPostLoad` temporal hooks. |
| CS `src/Render/TemporalRenderHooks.cpp` | Upscale engine hook | `DrawWorldRenderUI_RenderEffectRange::thunk` resolves before invoking the saved `RenderEffectRange` target. | This defines the exact post-resolve/pre-imagespace ordering needed by Starry Skies. |
| CS `src/Render/TemporalResolve.cpp` | Provider and chain-input resolve | Captures render-size color, evaluates FSR/DLSS, upscales depth/motion/masks, waits for output, and publishes full-size color. | Provider/fallback success and the active resolution space must be distinguished at the star seam. |
| CS `src/Render/TemporalRendererInternals.h` | Resource contract | Defines `kMain` as pre-tonemap scene color, requires `R11G11B10_FLOAT`, and copies provider output into it. | Starry Skies should use engine logical views, not CS private texture pointers. |
| CS `src/Render/TemporalFrameGenerationInputs.cpp` | Frame-generation inputs | Captures depth/motion before super resolution and HUD-less color after imagespace. | Post-upscale stars need a shared depth/motion refresh for fully coherent frame generation. |
| CS `src/Render/EngineCallSite.cpp` | Foreign-hook chaining | Accepts a non-engine target at a validated rel32 call site so thunk calls can chain. | Still requires exact OG/AE byte/signature verification in Starry Skies. |
| CS `features/Upscaling/src/UpscalingAnchors.h` | Address-library anchor | Identifies `DrawWorld::Render_UI -> ImageSpaceManager::RenderEffectRange` at offsets `{ 0x9F, 0x83, 0x83 }`. | Offsets are leads, not Starry Skies runtime verification. |

Paths are relative to the Starry Skies root unless prefixed with `CS`.

## Data Structures Found

| Type | Location | Used By | Shape Stability Note |
|---|---|---|---|
| `EngineFrame` | `src/Application/Rendering/RenderFrame.h:62` | Frame reader, `RenderSession`, D3D11 renderer | Stable application-layer value type; can be cached without retaining engine pass/geometry pointers. |
| `RenderTargetSnapshot` | `src/Application/Rendering/RenderFrame.h:48` | D3D11 renderer | Holds borrowed scene RTV, motion RTV, depth DSV, width, height, and presence flags. |
| `SkyTransformSnapshot` | `src/Application/Rendering/RenderFrame.h:27` | Sidereal adapter and splat constants | Value-copies current/previous sky transforms, so it remains usable after type-5 dispatch returns. |
| `StarSplatConstantsData` | `src/Infrastructure/Rendering/D3D11StarRenderer.h:25` | VS/PS constant buffer | Contains current/previous VP and sky rows plus target size and PSF parameters. |
| CS `SuperResolutionRequest` | CS `src/Render/TemporalResolve.cpp:137` | FSR/DLSS provider | Explicitly carries render/output extents, linear pre-tonemap color, depth, motion, masks, camera, and jitter. |
| CS `PreUiHandoffPlan` | CS `src/Render/TemporalPipelineState.h:554` | SR/FG handoff | Separates `captureFrameGenerationInputs` from `driveSuperResolution`, but current capture still occurs before SR. |
| CS `FrameGenerationCaptureResources` | CS `src/Render/TemporalPipeline.cpp:1908` | Shared FG inputs | Exposes shared motion/depth/HUD-less views inside CS only; no external plugin ABI was found. |

## Execution Paths

### Current Starry Skies path

1. `F4SEPlugin_Load` calls `Composition::Initialize`, which installs the type-5 hook.[^1^]
2. An eligible type-5 pass reads an `EngineFrame`, calls `RenderCatalog`, and consumes the vanilla sphere only after successful catalog rendering.[^2^]
3. `EngineFrameReader` deliberately captures `viewProjUnjittered` and `previousViewProjUnjittered`, the current shadow-state viewport, and logical scene/motion/depth views.[^3^]
4. `D3D11StarRenderer` writes scene and motion MRTs, tests against the main DSV without depth writes, draws `6 * CatalogCount` vertices, and restores D3D state.[^4^]
5. Native-resolution capture evidence places scene reduction, bloom extraction/blur, tonemapping, LUT, and final output downstream of this draw.[^5^]

### Current CS FSR/DLSS path

1. CS handles `PostPostLoad`, freezes the temporal request, and installs temporal hooks there.[^6^]
2. At `DrawWorld::Render_UI -> ImageSpaceManager::RenderEffectRange`, its thunk first calls `ResolveSceneBeforeImagespace`, then invokes the saved target.[^7^]
3. `PerformUpscaling` captures render-size input, evaluates the external provider, runs `UpscaleChainInputs`, waits for the D3D12 result, and publishes the output into `kMain`.[^8^]
4. `UpscaleDepth` writes the main DSV at full extent; `UpscaleMotionAndMasks` writes full-extent engine motion and mask targets.[^9^]
5. After successful external resolve, CS releases render scale and jitter so the imagespace chain and UI run at full extent.[^10^]
6. The scene contract is linear, pre-tonemap `R11G11B10_FLOAT`; publication is a `CopyResource` into the engine scene resource.[^11^]

### Candidate call chain with an early Starry Skies wrapper

Starry Skies can install a wrapper at the same `RenderEffectRange` call site during its normal plugin-load initialization. CS installs its wrapper later at `PostPostLoad`; CS's call-site resolver explicitly accepts a foreign hook, and its thunk helper saves the previous call target as `func`.[^12^]

The resulting chain is:

```text
DrawWorld::Render_UI
  -> CS DrawWorldRenderUI_RenderEffectRange::thunk
       -> ResolveSceneBeforeImagespace
            -> FSR/DLSS + full-size depth/motion + publish kMain
       -> Starry Skies RenderEffectRange wrapper (CS's saved func)
            -> render cached catalog frame at output size
            -> original ImageSpaceManager::RenderEffectRange
                 -> existing bloom / tonemap / LUT chain
```

This ordering is the strongest source-derived candidate. A wrapper installed after CS would bracket the entire CS thunk and could only run before resolve or after the original imagespace chain; it would not provide the required middle seam.

## Key Findings

### 1. The desired seam exists before bloom and tonemapping

CS upscales `kMain` before the original `RenderEffectRange` call, while the established Starry Skies capture evidence puts bloom extraction and tonemapping inside the downstream chain. Drawing in the Starry Skies wrapper between those calls preserves linear HDR, Game/Smooth bloom, tonemapping, LUT, ReShade, and UI ordering.[^5^][^7^][^11^]

Confidence: **high for source ordering**, **unverified at runtime with an upscaler**.

### 2. Output-resolution depth and motion targets exist

CS does not merely upscale color. It writes the full-extent main DSV and full-extent engine motion target before publishing color and releasing render scale. The existing Starry Skies MRT renderer can therefore retain its depth-tested scene+motion draw at this seam, subject to capture validation of the actual bound resources and dimensions.[^4^][^9^]

The depth resolve uses bilinear sampling through `LinearSampler`; skyline-edge occlusion and possible halos remain visual test items rather than assumed-correct behavior.[^13^]

### 3. Most of the existing renderer is reusable

The cached `EngineFrame` already owns all required transforms, matrices, fade values, and borrowed logical views. For the deferred draw, Starry Skies would:

- cache the sidereal-adjusted frame at type-5 dispatch and consume the vanilla sphere;
- re-read logical scene/motion/depth views at the later seam;
- use `State::screenWidth/screenHeight` and a full output viewport when CS has released render scale;
- retain the cached render-size viewport when CS has not resolved, preserving a same-frame fallback before imagespace;
- call the existing `RenderSession::Render` and clear the pending record exactly once.

The angular PSF already scales from `TargetSize.y`; legacy pixel sigma becomes output-pixel sigma in deferred mode.[^14^]

No D3D/CS types need to enter Core or Application. Resolution detection, engine view refresh, and hook chaining belong in Infrastructure.

### 4. Activation cannot rely on a public CS plugin API

No exported CS render callback/interop ABI was found in `src`; the exported functions in `XSEPlugin.cpp` are the normal F4SE query/version/load exports.[^6^] A Starry Skies-only prototype therefore needs conservative local detection, such as CS module presence plus a scaled render viewport, and must behave safely when CS is absent, disabled, or falls back.

The engine's dynamic-resolution ratios alone do not prove which CS provider is active. The proposed deferred wrapper can still render at the current resolution space before imagespace, avoiding dependence on provider identity for correctness.

### 5. Frame generation needs a separate input-coherence step

CS currently calls `CaptureFrameGenerationInputs` before `PerformUpscaling`; that function copies shared depth/motion and records the capture. HUD-less color is copied later from post-imagespace RT0 in `FinishPreUiScene`.[^15^]

Consequently, post-upscale stars would be present in HUD-less color but their new motion would not be present in the already-captured shared FG input. Writing the engine motion RTV remains necessary, but it does not by itself update CS's shared FG texture.

A small CS interoperability change is justified only for FG-on coherence: preserve the early frame-constant freeze, then refresh or defer the shared depth/motion copy until after the post-upscale star draw, using output dimensions. This should be evaluated after the FG-off prototype rather than bundled blindly into the first patch.

### 6. Motion-vector responsibility changes after SR

The deferred star draw cannot contribute to the FSR/DLSS resolve that has already completed. Its motion output remains relevant to downstream consumers and FG, while all unrelated scene geometry retains CS's upscaled vectors. Native TAA is disabled after external SR publication, so no claim should be made that the new star vectors improve the current SR frame.[^10^][^15^]

## Interfaces Identified

- `StarRenderHook::SetDispatchSink` in `src/Infrastructure/F4SE/StarRenderHook.h`: existing type-5 scheduling callback.
- `RenderSession::Render` in `src/Application/Rendering/RenderSession.*`: existing thread-checked render use case; reusable for deferred rendering.
- `EngineFrameReader::ResolveTargetSlotIndex` in `src/Infrastructure/F4SE/EngineFrameReader.cpp`: reusable logical-to-physical target resolution.
- CS `DrawWorldRenderUI_RenderEffectRange::thunk` in `src/Render/TemporalRenderHooks.cpp`: the critical foreign-hook chain point.
- CS `ResolveCallSite` in `src/Render/EngineCallSite.cpp`: validates the rel32 site and accepts a foreign target.
- CS `TemporalPipeline::GetFrameGenerationCaptureResources` in `src/Render/TemporalPipeline.cpp`: internal-only FG resource access; not an external Starry Skies ABI.

## Current API Surface

| Function | Location | Called By | Stability Note |
|---|---|---|---|
| `Composition::Initialize` | `src/Composition.cpp:834` | `F4SEPlugin_Load` | Correct early installation point for a Starry Skies call-site wrapper. |
| `RenderCatalog` | `src/Composition.cpp:552` | Type-5 dispatch sink | Currently immediate; would need split scheduling and deferred-render helpers. |
| `D3D11StarRenderer::Render` | `src/Infrastructure/Rendering/D3D11StarRenderer.cpp:461` | `RenderSession` | Already supports explicit targets, viewport, MRT, depth test, and state restoration. |
| CS `ResolveSceneBeforeImagespace` | CS `src/Render/TemporalResolve.cpp:717` | CS RenderEffectRange thunk | Internal C++ method; ordering is usable through hook chaining, not direct linkage. |
| CS `PerformUpscaling` | CS `src/Render/TemporalResolve.cpp:356` | Resolve seam | Produces or spatially reconstructs full-size color and chain inputs. |
| CS `CaptureFrameGenerationInputs` | CS `src/Render/TemporalFrameGenerationInputs.cpp:228` | Resolve seam | Runs before SR; FG coherence remains an open integration item. |

## Risks and Required Verification

1. **Native hook proof:** verify the OG and AE `RenderEffectRange` call-site bytes, exact function signature, thread, and shutdown restoration in the correct Ghidra contexts before implementation. CS's offsets are evidence leads only.
2. **Pending-frame safety:** tag the cached frame with the engine frame count, consume it once, and never retain `Pass`, `Property`, or `Geometry` pointers.
3. **Fallback behavior:** if deferred rendering fails after the sphere was consumed, disable deferred mode for subsequent frames and retain the existing immediate path; a same-frame vanilla replay is not currently available.
4. **Resource validation:** confirm full-size `R11G11B10_FLOAT` scene, `R16G16_FLOAT` motion, main depth DSV, viewport, null GS/HS/DS, and render-thread identity at the new seam.
5. **Depth quality:** inspect skyline occlusion and halos with CS's bilinear-upscaled depth; test both static and camera-moving views.
6. **FSR/DLSS differences:** verify provider publication and spatial-fallback frames independently.
7. **FG-on coherence:** test color/motion mismatch before proposing the minimal CS shared-input refresh.
8. **Hot path:** no catalog I/O, UI work, unbounded logging, or steady-state allocation in the new callback; restore every D3D state on all exits.

## Capture Needed for the Next Technical Gate

One clear-night capture per provider is sufficient for the first inspection, with matched CS-off/native and CS-on/upscaled frames if practical. Record runtime, CS commit/build, quality mode, render/output dimensions, FG state, exposure, size mode, bloom mode, and catalog count.

The capture must identify:

- the existing type-5 `DrawInstanced` and its render-size dimensions;
- `Upscaling::EncodeTextures`, provider evaluate, `UpscaleDepth`, `UpscaleMotionAndMasks`, and `PublishOutput` events;
- the exact post-publish/pre-imagespace event boundary;
- scene/motion/depth resource IDs, formats, extents, viewport, and DSV contents at that boundary;
- bloom extraction and tonemap events after the candidate star seam;
- FG shared depth/motion and HUD-less color capture events when FG is enabled.

## Open Questions

- Which CS build/commit is installed in the OG and AE runtime environments? The examined checkout is `v0.5.2-dev.324`; runtime equivalence is `NOT FOUND` without logs or captures.
- Does the early-wrapper chain install and shut down cleanly alongside CS on both OG and AE? Source supports the ordering, but runtime proof is `NOT FOUND`.
- Does CS's full-size bilinear depth produce acceptable skyline edges at each upscale ratio? `NOT FOUND` without an upscaling capture.
- Does FG visibly artifact if star color is updated after shared depth/motion capture? `NOT FOUND`; source establishes only the input-order mismatch.
- What is the output-size GPU cost for 109k/250k/400k stars and Original/Smooth bloom? `NOT FOUND`; existing native-resolution timings are not upscaling-path measurements.

## Phase 1 Recommendation

Proceed with a **Starry Skies-only, early-call-site-wrapper prototype with frame generation off** as the first implementation candidate after native hook verification. It has the smallest compatibility surface and reuses the existing HDR/MRT/depth renderer. Keep the current immediate path for CS-off and unscaled rendering. Treat a CS patch as a targeted FG-input-coherence follow-up only if runtime evidence shows it is needed.

## References

[^1^]: `file:///C:/Users/Matt/source/repos/Starry%20Skies/src/main.cpp#L69-L78`, verified 2026-12-28, "StarrySkies::Composition::Initialize();" during `F4SE_PLUGIN_LOAD`, confidence: high.
[^2^]: `file:///C:/Users/Matt/source/repos/Starry%20Skies/src/Composition.cpp#L620-L650`, verified 2026-12-28, "auto rendered = runtime.Session.Render(frame);" and `return StarrySkies::StarDispatchDisposition::Consumed;`, confidence: high.
[^3^]: `file:///C:/Users/Matt/source/repos/Starry%20Skies/src/Infrastructure/F4SE/EngineFrameReader.cpp#L141-L221`, verified 2026-12-28, `viewProjUnjittered`, `previousViewProjUnjittered`, and logical scene/motion/depth view capture, confidence: high.
[^4^]: `file:///C:/Users/Matt/source/repos/Starry%20Skies/src/Infrastructure/Rendering/D3D11StarRenderer.cpp#L517-L655`, verified 2026-12-28, "rtvs[0] = sceneRtv; rtvs[1] = motionRtv" and `DrawInstanced(6, CatalogCount_, 0, 0)`, confidence: high.
[^5^]: `file:///C:/Users/Matt/source/repos/Starry%20Skies/.flybywire/active/2026-12-26_DesignSpec_StarrySkies/RENDERER_EVIDENCE.md#L74-L88`, verified 2026-12-28, "17370 | Quarter-resolution threshold extraction" and "17405 | Scene ... applies ... tonemapping", confidence: high for the existing native capture.
[^6^]: `file:///C:/Users/Matt/source/repos/fallout4-community-shaders/src/XSEPlugin.cpp#L53-L60` and `src/Render/TemporalPipeline.cpp#L549-L552`, verified 2026-12-28, `kPostPostLoad` calls `FreezeRequest()` and `_impl->renderer.InstallTemporalHooks();`, confidence: high.
[^7^]: `file:///C:/Users/Matt/source/repos/fallout4-community-shaders/src/Render/TemporalRenderHooks.cpp#L212-L224`, verified 2026-12-28, `ResolveSceneBeforeImagespace();` precedes `func(a_this, a_first, a_last, a_4, a_5);`, confidence: high.
[^8^]: `file:///C:/Users/Matt/source/repos/fallout4-community-shaders/src/Render/TemporalResolve.cpp#L392-L457`, verified 2026-12-28, `UpscaleChainInputs();`, `WaitForSuperResolutionOutput(...)`, and `PublishUpscalingOutput(...)`, confidence: high.
[^9^]: `file:///C:/Users/Matt/source/repos/fallout4-community-shaders/src/Render/TemporalResolve.cpp#L550-L715`, verified 2026-12-28, `UpscaleDepth(context);`, `UpscaleMotionAndMasks(context);`, main `depthDSV`, and `motionRTV`, confidence: high.
[^10^]: `file:///C:/Users/Matt/source/repos/fallout4-community-shaders/src/Render/TemporalResolve.cpp#L738-L757` and `src/Render/TemporalRenderHooks.cpp#L128-L136`, verified 2026-12-28, "The chain, UI and native TAA now run full-extent without jitter" and external publication disables native TAA, confidence: high.
[^11^]: `file:///C:/Users/Matt/source/repos/fallout4-community-shaders/src/Render/TemporalRendererInternals.h#L36-L50` and `#L253-L262`, verified 2026-12-28, `CopyResourcePreservingOM(...)` and `a_desc.Format == DXGI_FORMAT_R11G11B10_FLOAT`; color stage is also set to `kPreTonemap` in `TemporalResolve.cpp:198-204`, confidence: high.
[^12^]: `file:///C:/Users/Matt/source/repos/fallout4-community-shaders/src/Render/EngineCallSite.cpp#L127-L144`, verified 2026-12-28, "A thunk call keeps the old target as its original, so it chains"; `src/PCH.h:75-82` assigns `T::func = trampoline.write_call<5>(...)`, confidence: high.
[^13^]: `file:///C:/Users/Matt/source/repos/fallout4-community-shaders/features/Upscaling/Shaders/FO4/Upscaling/DepthRefractionUpscalePS.hlsl#L41-L49`, verified 2026-12-28, `psout.Depth = DepthTex.SampleLevel(LinearSampler, uv, 0);`, confidence: high.
[^14^]: `file:///C:/Users/Matt/source/repos/Starry%20Skies/shaders/StarSplat.vert.hlsl#L20-L30` and `#L64-L77`, verified 2026-12-28, `angularSigmaPx` uses `TargetSize.y` and `centerPx` uses `TargetSize`, confidence: high.
[^15^]: `file:///C:/Users/Matt/source/repos/fallout4-community-shaders/src/Render/TemporalResolve.cpp#L726-L743` and `src/Render/TemporalFrameGenerationInputs.cpp#L228-L358`, verified 2026-12-28, `CaptureFrameGenerationInputs();` precedes `PerformUpscaling();`; `TemporalFrameGenerationInputs.cpp:461-468` calls `CaptureHUDLessColor()` from `FinishPreUiScene`, confidence: high.
