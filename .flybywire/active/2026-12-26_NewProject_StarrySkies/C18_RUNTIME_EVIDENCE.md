# C18 RealSky Runtime Evidence — 2026-12-26

## Runtime log

- DLL behavior is the deferred-initialization build with render-thread-safe publication.
- `[PassThrough] OG hook installed` succeeds.
- First eligible sequence `9948745`, thread `32280`: `valid=true`, `readerStateEqual=true`, `boundTargetsMatch=true`.
- Runtime root resolves to `C:\Program Files (x86)\Steam\steamapps\common\Fallout 4\Data\assets\catalogs` through the MO2 virtual filesystem.
- First catalog result: `catalogStars=109400`, `instances=109400`, `didDraw=true`, `uploaded=true`.
- No catalog initialization, publication, or render fallback appears in the log.

## RenderDoc capture

- File: `D:/FalloutRenderDocDumps/StarrySkies_03.rdc`.
- Catalog draw: event `12966`, `DrawInstanced`, 6 vertices per instance, **109,400 instances**.
- Catalog SRV: `ResourceId::47066`, structured `StarCatalog` with 48-byte stride.
- Constant buffer: `ResourceId::47065`, `StarSplatConstants`, 272 bytes.
- Scene: `ResourceId::107`, 2560x1440 `R11G11B10_FLOAT`.
- Motion: `ResourceId::208`, 2560x1440 `R16G16_FLOAT`.
- Depth: `ResourceId::118`, 2560x1440 `D24S8_TYPELESS`.
- Pixel shader `ResourceId::47064` writes both MRT outputs: `ColorPeak + fade alpha` and motion RG + the same alpha.
- The previous vanilla `ResourceId::27449` star texture is not present in the capture, confirming no vanilla textured sphere double-draw.
- Scene resource usage continues into the existing bloom/post-processing chain. Final image inspection shows RealSky stars with the skyline visible.

## Readback limitation

`get_cbuffer_contents` and some raw intermediate values remain unreliable on this host, consistent with the earlier RenderDoc replay limitation. Confirmation uses the runtime metrics, instance count, resource layouts, draw state, resource usage, and final image rather than reflected intermediate numerical values. Exact HDR survival through bloom/tonemapping remains a later diagnostic/artistic comparison, not a claim based on zeroed readback.

## Verdict

Milestone G5 PASS: RealSky renders once with the expected catalog count, Gaussian MRT output, depth/motion targets, no vanilla double-draw, working game post-processing, and user visual confirmation. C18's runtime evidence supports advancing to G6 fallback/diagnostics and MVP packaging.
