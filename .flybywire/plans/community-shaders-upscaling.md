# Community Shaders Upscaling Follow-Up

## Status

Deferred for separate post-release investigation. Community Shaders is not a Starry Skies dependency.

## Runtime evidence

- OG 1.10.163 + Community Shaders: ordinary star rendering, controls, and frame generation work. Upscaling functions but produces a visibly low-resolution/poorly reconstructed starfield.
- AE 1.11.240 + Community Shaders: user reports the same results. Everything tested works except upscaled visual quality.
- Baseline OG/AE rendering without Community Shaders remains verified and is the release reference.

## Hypothesis

It may be possible to defer the Starry Skies draw until after the Community Shaders upscaler, allowing catalog splats to be rasterized at final output resolution instead of reconstructed from the lower-resolution scene. This is unverified and no interoperability patch is currently proposed.

## Investigation questions

1. Identify a supported, minimal post-upscale hook point in Community Shaders and determine the active render-target format, resolution, HDR range, depth availability, and viewport.
2. Preserve skyline occlusion. Determine whether output-resolution depth exists or whether low-resolution depth must be sampled/reprojected without introducing halos.
3. Place the star draw correctly relative to vanilla/Smooth bloom, tone mapping, UI, and frame generation.
4. Determine which motion-vector responsibilities change when stars are drawn after temporal upscaling; other scene geometry must retain its existing vectors.
5. Test FSR and DLSS separately, with frame generation on/off, at multiple output resolutions and star counts. Compare shimmer, PSF size, exposure, occlusion, bloom, and GPU cost against the baseline.
6. Prefer a Starry Skies-only implementation. Discuss a small Community Shaders interoperability patch with its developers only if direct evidence shows no viable independent hook.

## Release guidance

Document that upscaled starfield quality is currently poor on OG and AE with Community Shaders. Frame generation and the other tested Community Shaders features are compatible. Upscaling quality is a known limitation, not a release blocker.
