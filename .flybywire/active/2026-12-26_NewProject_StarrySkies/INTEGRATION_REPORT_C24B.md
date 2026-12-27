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
- Pyramid: R11G11B10_FLOAT, threshold 0.2 once, 13-tap 2:1 downsample, four-bilinear-tap 1:1 downsample, 3×3 tent upsample, no Karis or clamp. Level 0 has zero weight and blurred levels share normalized weight.
- Quarter reads logical target `0x46` (resource 375 in the baseline captures). Half creates full-scene input from logical target `1` (resource 107). Both write the final pyramid to a private texture.
- Original BrightPassBlur15, Blur15, and composite remain intact, preserving the engine's cached render-state sequence and fallback behavior. Immediately after Blur15, one resolve pass writes the private result into logical game bloom target `0x45` (resource 163). Half resolves to the game's quarter-resolution dimensions with threshold zero, so no second bright-pass threshold is applied.
- OG vtables: BrightPassBlur15 `0x3088e88`, Blur15 `0x3087b88`, HDRTonemapBlendCinematic `0x308e408`.

### Runtime failure diagnosis and correction
- `StarrySkies_SmoothQuarter_02.rdc` ran original Blur15 and had no private targets because the quarter path depended on an unavailable recaptured output RTV.
- `StarrySkies_SmoothHalf_02.rdc` contained the private pyramid, but composite event 14475 had stale scene/luminance/LUT bindings after original Blur15 was skipped. The engine's state restoration sequence must remain intact.
- `StarrySkies_SmoothHalf_03.rdc` proved that returning `RunOriginal` lets the original screen-geometry draw overwrite a pre-composite SRV substitution. `StarrySkies_SmoothHalf_04.rdc` showed that manually consuming the composite instead draws into the still-bound quarter target 163 with missing scene/LUT inputs; the original draw supplies those states later. `StarrySkies_SmoothQuarter_04.rdc` contained no private targets because BrightPass input is likewise bound only inside the original draw.
- The current path avoids composite interception entirely and uses logical targets `0x46`/`0x45` rather than transient pre-draw SRV bindings. Private-output WARP coverage verifies RTV-sourced quarter rendering, the final SRV, half-to-quarter resolve, normalized contents without a second threshold, and complete state restoration.

### Verification
- Full standard build and **31/31 CTests PASS in 11.37 s**.
- Real-WARP pyramid checks cover dimensions/levels, weights, finite energy, private quarter output, state/ref restoration, resize/failure behavior, and zero steady-state allocations.
- Selector, publication, persistence, schema, and registration regressions pass.
- Deployed DLL export/version verification passes. Built/deployed SHA-256: `3130050bedd8d53f6088974bc42d41032e96b6a99a557659c4ef24e1bef450d7`.

### OG comparison needed
- Use the same scene/save and capture Original, Smooth 1/4, and Smooth 1/2 at EV3 and EV8.
- Inspect pyramid levels, final composite, fallback behavior, and counters to report additional draw count and measured cost against the baseline above.
- Confirm no square boundary, double bloom, missing stars, or scene corruption. Community Shaders remains off.
