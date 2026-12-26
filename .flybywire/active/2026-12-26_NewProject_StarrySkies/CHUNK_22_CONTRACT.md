# Chunk Contract: Second Bloom Injection and Custom Renderer
## Plan: Starry Skies
## Date: 2026-12-26
## Chunk ID: C22
## Advances Milestone: G7

### Scope
- Inject custom catalog output after game bloom extraction and before the first downsample.
- Add Custom classic/soft bloom and Off rendering while preserving Game behavior.
- Validate custom pipeline pixels, state restoration, and no double bloom on real WARP and matched captures.

### Inputs (must exist before starting)
- C16 renderer/state scope, C17 session, C21 settings, C20 MVP, and pinned TheStars classic/soft HLSL.
- `StarrySkies_03.rdc`: extraction at event 13863 (`ResourceId::375`, 640x360) and first downsample at 13876 (`ResourceId::379`, 160x90). OG downsample shader vtable RVA `0x308df98`.

### Outputs (must be created/changed)
- `src/Infrastructure/Rendering/D3D11BloomPipeline.h/.cpp` and bloom/composite resource code.
- `src/Infrastructure/Rendering/D3D11StarRenderer.h/.cpp` and extended `D3D11StarShaderBytecode`.
- `shaders/CompositeLayout.hlsli`, `Fullscreen.hlsl`, `ClassicComposite.hlsl`, `SoftPrefilter.hlsl`, `BlurX.hlsl`, `BlurY.hlsl`, `SoftComposite.hlsl`.
- `tests/Infrastructure.Tests/D3D11BloomPipelineTests.cpp`.
- Parent-owned hook/frame-reader/Composition and CMake integration.

### Constraints
- Identify post-extraction dispatch by exact OG downsample shader vtable, not by texture name or an unverified address. Run custom output before original downsample and never consume that original pass.
- Game uses the existing type-5 path with game bloom. Custom/Off suppress the vanilla sphere and render only at the verified second site. Any identification/frame/renderer failure returns the original vanilla path without drawing duplicate custom output.
- Custom allocates private full-resolution star HDR and half-resolution bloom targets on initialization/resize only. Clear private targets, never borrowed scene/motion/depth. Off uses no private bloom targets or bloom passes.
- Classic uses pinned `ClassicComposite` with threshold/intensity/extinction/dimming. Soft uses pinned prefilter, BlurX, BlurY, SoftComposite. ACES and sRGB remain disabled. Motion output is generated once by the catalog draw, never by bloom passes.
- Extend `D3D11StarShaderBytecode` with fullscreen VS, classic composite, soft prefilter, BlurX, BlurY, and SoftComposite bytecode. Compile/embed only the vertex and required pixel shaders, never include-only helpers.
- `D3D11BloomPipeline` owns its resources, has no global mutable state or per-frame allocation, and restores C15-covered state on every exit. Non-null GS/HS/DS returns fallback. Engine device/context is not released.
- Custom/Off must preserve last-good catalog and return success only after all required draws complete. A partial failure cannot suppress vanilla or leak/bind private views into the next engine pass.
- No second device, deferred context, CS interop patch, new ESP/NIF, runtime download, or unverified global D3D hook.
- Native-interop checks: zero steady-state allocation, complete resource symmetry on resize/init/draw failures, and hook-before-backend shutdown.

### Verification
- Real WARP: classic and soft bloom output, threshold rejection, zero intensity, extinction/dimming, Off direct scene, Game unchanged, last-good on failure, full state restoration and reference balance.
- Hook tests identify only exact downsample vtable, run custom before original downsample, and never consume that original pass.
- Runtime/capture: Game, Custom classic, Custom soft, and Off each render once with no game-extraction star contribution and no double bloom. Validate final artistic output and structured settings persistence.
- C23/C24 supplies DMUI integration and the user runtime checkpoint. Do not claim G7 complete before that evidence.

### Rollback
- Revert C22 renderer/shader/hook changes and remove only newly staged custom-bloom artifacts. Restore the verified Game path and C14 original-once fallback without altering external projects.
