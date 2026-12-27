# Integration Report: Smooth Bloom Pyramid C24B
## Date: 2026-12-27

### Vanilla baseline (EV8 capture)
| Stage | Event(s) | Counter cost |
|------|----------|--------------|
| Extraction | 13659 | 0.1 ms |
| First BrightPassBlur15 | 13738 | 0.1 ms |
| Second Blur15 | 13752 | 0.1 ms |
| Composite + following shader | 13773–13794 | 0.4 ms |
| Downsample/luminance chain | 13672–13722 | Rounded to zero at capture resolution |

The finite 15×15 support with nonzero outer weights explains the EV8 square cutoff. EV3 uses the same kernel but is too dim to expose it clearly.

### Implementation
- Rendering selector: Original, Smooth 1/4 res, Smooth 1/2 res, persisted as `render.bloomQuality`.
- Pyramid: R11G11B10_FLOAT, threshold 0.2 once, 13-tap downsample, 3×3 tent upsample, normalized level weights, no Karis or clamp.
- Quarter starts with BrightPass input 375 and writes game RTV 163. Half creates full-scene input from the cached star-pass RTV and supplies a private half-resolution SRV to the original composite shader.
- Original first BrightPassBlur15 remains as fallback. Blur15 is consumed only after successful custom output. Original composite state is preserved by D3D11StateScope.
- OG vtables: BrightPassBlur15 `0x3088e88`, Blur15 `0x3087b88`, HDRTonemapBlendCinematic `0x308e408`.

### Verification
- Full standard build and **31/31 CTests PASS in 17.81 s**.
- Real-WARP pyramid checks cover dimensions/levels, weights, finite energy, state/ref restoration, resize/failure behavior, and zero steady-state allocations.
- Selector, publication, persistence, schema, and registration regressions pass.
- Deployed DLL export/version verification passes. Built/deployed SHA-256: `3545b279a5bff917b62c9edd749900a5ffde1bc19b7365a951f32f9e1d11a2a8`.

### OG comparison needed
- Use the same scene/save and capture Original, Smooth 1/4, and Smooth 1/2 at EV3 and EV8.
- Inspect pyramid levels, final composite, fallback behavior, and counters to report additional draw count and measured cost against the baseline above.
- Confirm no square boundary, double bloom, missing stars, or scene corruption. Community Shaders remains off.
