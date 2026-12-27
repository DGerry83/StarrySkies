# Chunk Contract: Smooth Bloom Pyramid
## Date: 2026-12-27
## Chunk ID: C24B

### Evidence and baseline
- EV8/EV3 share a finite 15×15 blur support with nonzero outer weights. Replace blur with a mip pyramid rather than a larger bounded kernel.
- EV8 counter timings: extraction 0.1 ms, first blur 0.1 ms, second blur 0.1 ms, composite+following shader 0.4 ms at capture counter resolution. Downsample/luminance steps round to zero. Later captures compare exact added work.
- OG vtables: BrightPassBlur15 `0x3088e88`, Blur15 `0x3087b88`, HDRTonemapBlendCinematic `0x308e408`, HDRDownSample4 `0x308d858`. Use primary vptr at `context.Shader+0`.

### User behavior
- Rendering adds Bloom selector: Original (default), Smooth 1/4 res, Smooth 1/2 res.
- Original is byte-for-byte the current game path. Smooth replaces blur only and preserves the original composite/tonemap shader.
- Smooth 1/4 starts at 640×360 at 2560×1440; Smooth 1/2 starts at 1280×720. Scale with scene size.

### Renderer contract
- New `D3D11SmoothBloomPipeline` and HLSL downsample/upsample shaders.
- Bright pass threshold once (0.2), no Karis averaging or intensity clamp. Use R11G11B10_FLOAT targets.
- 5–7 levels chosen from base dimensions. 13-tap downsample, 3×3 tent upsample. Two RTV+SRV pyramid chains; normalized level weights sum to 1.0. Avoid a hard rectangular support cutoff.
- Original second Blur15 pass is consumed only after successful custom output; original first BrightPassBlur15 remains as valid fallback. On preflight failure run original second blur.
- Quarter uses captured BrightPass input 375 and writes final output to game RTV 163. Half creates full-scene SRV from cached type-5 scene RTV and final private SRV; composite callback substitutes that SRV for input 163 while running the original composite state/shader.
- No original extraction suppression. No double composite. No custom bloom for Original.
- Allocate targets only on init/mode/size change; zero steady-state heap allocation. Restore all D3D state on every exit. No per-frame full-scene SRV creation.

### Integration
- Reintroduce a disposition-capable bloom callback for non-sky shader vtables. No global D3D hook.
- Cache BrightPass input when its vtable appears. Cache valid type-5 scene RTV for half mode.
- Settings adds `render.bloomQuality` with safe migration and Reset support. Rendering presenter/view exposes the selector with literal option labels; existing 169-string asset remains valid.

### Verification
- Real WARP tests: target dimensions/levels, normalized weights, no NaN, energy/finite output, state/ref restoration, resize/failure preservation, and zero steady-state allocation.
- Full build/CTest and OG runtime EV3/EV8 comparison. Capture passes and counters for both modes; report added draws and measured cost against the baseline above.
