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
- Quarter starts with BrightPass input 375. Half creates full-scene input from the cached star-pass RTV. Both write the final pyramid to a private texture and substitute only composite SRV slot 0.
- Original BrightPassBlur15 and Blur15 remain intact, preserving the engine's cached render-state sequence and fallback behavior. The composite is issued once from the hook with the captured original state except bloom SRV slot 0. The state is restored afterward; the original screen-geometry draw cannot be allowed to continue because it rebinds the game's bloom texture.
- OG vtables: BrightPassBlur15 `0x3088e88`, Blur15 `0x3087b88`, HDRTonemapBlendCinematic `0x308e408`.

### Runtime failure diagnosis and correction
- `StarrySkies_SmoothQuarter_02.rdc` ran original Blur15 and had no private targets because the quarter path depended on an unavailable recaptured output RTV.
- `StarrySkies_SmoothHalf_02.rdc` contained the private pyramid, but composite event 14475 had stale scene/luminance/LUT bindings after original Blur15 was skipped. The engine's state restoration sequence must remain intact.
- The corrected path no longer recaptures output RTVs. `StarrySkies_SmoothHalf_03.rdc` then proved that returning `RunOriginal` lets the original screen-geometry draw overwrite the substituted SRV: the pyramid completed at event 13762, but composite event 13814 sampled game texture 163. The hook now consumes only the composite draw with the otherwise preserved original state.
- Private-output WARP coverage verifies the 640×360 final SRV, normalized result, and preservation of the original game bloom target.

### Verification
- Full standard build and **31/31 CTests PASS in 10.31 s**.
- Real-WARP pyramid checks cover dimensions/levels, weights, finite energy, private quarter output, state/ref restoration, resize/failure behavior, and zero steady-state allocations.
- Selector, publication, persistence, schema, and registration regressions pass.
- Deployed DLL export/version verification passes. Built/deployed SHA-256: `104998860389c765faaf96ceb377aa1b9b064f042e14e40715e46498975991ee`.

### OG comparison needed
- Use the same scene/save and capture Original, Smooth 1/4, and Smooth 1/2 at EV3 and EV8.
- Inspect pyramid levels, final composite, fallback behavior, and counters to report additional draw count and measured cost against the baseline above.
- Confirm no square boundary, double bloom, missing stars, or scene corruption. Community Shaders remains off.
