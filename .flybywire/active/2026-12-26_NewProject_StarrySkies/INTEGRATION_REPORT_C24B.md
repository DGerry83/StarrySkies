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
- Rendering selector: Original and Smooth (quarter resolution), persisted as `render.bloomQuality`. Legacy `SmoothHalf` loads as `SmoothQuarter`; the half-resolution option is no longer exposed.
- Pyramid: R11G11B10_FLOAT, 13-tap 2:1 downsample, four-bilinear-tap 1:1 downsample, 3×3 tent upsample, no Karis or clamp. Level 0 has zero weight and blurred levels use normalized 1.5× geometric falloff.
- Quarter reads actual BrightPass output from logical target `0x44` (resource 159 in `07`). Half creates full-scene input from logical target `1` and applies the current HDR data's runtime bloom threshold and scale once. Both write the final pyramid to a private texture.
- Original BrightPassBlur15, Blur15, and composite remain intact, preserving the engine's cached render-state sequence and fallback behavior. Before Blur15, the private result is resolved into logical BrightPass target `0x44` (resource 159). The original horizontal Blur15 then filters that custom output into `0x45` (resource 163), correcting the vertical oval produced when its output was overwritten. Half-resolution resolve support remains in the pipeline but is not exposed by the UI.
- OG vtables: BrightPassBlur15 `0x3088e88`, Blur15 `0x3087b88`, HDRTonemapBlendCinematic `0x308e408`.

### Runtime failure diagnosis and correction
- `StarrySkies_SmoothQuarter_02.rdc` ran original Blur15 and had no private targets because the quarter path depended on an unavailable recaptured output RTV.
- `StarrySkies_SmoothHalf_02.rdc` contained the private pyramid, but composite event 14475 had stale scene/luminance/LUT bindings after original Blur15 was skipped. The engine's state restoration sequence must remain intact.
- `StarrySkies_SmoothHalf_03.rdc` proved that returning `RunOriginal` lets the original screen-geometry draw overwrite a pre-composite SRV substitution. `StarrySkies_SmoothHalf_04.rdc` showed that manually consuming the composite instead draws into the still-bound quarter target 163 with missing scene/LUT inputs; the original draw supplies those states later. `StarrySkies_SmoothQuarter_04.rdc` contained no private targets because BrightPass input is likewise bound only inside the original draw.
- The current path avoids composite interception entirely and uses logical targets `0x44`/`0x45` rather than transient pre-draw SRV bindings. Private-output WARP coverage verifies RTV-sourced quarter rendering, the final SRV, half-to-quarter resolve, normalized contents without a second threshold, and complete state restoration.

### Verification
- Full standard build and **31/31 CTests PASS in 9.61 s**.
- Real-WARP pyramid checks cover dimensions/levels, weights, finite energy, private quarter output, state/ref restoration, resize/failure behavior, and zero steady-state allocations.
- Selector, publication, persistence, schema, and registration regressions pass.
- Deployed DLL export/version verification passes. Built/deployed SHA-256: `128398c7a408307df990730b708de63359ef3bf0b94f180d02b0a1b0c1221aaa`.

### Measured OG results (2026-12-27, `06` captures)
Raw RenderDoc GPU-duration counters at 2560×1440, EV8, Community Shaders off:

| Stage | Smooth 1/4 | Smooth 1/2 |
|---|---:|---:|
| Original extraction + BrightPass + Blur15 + composite/following | 0.60160 ms | 0.60200 ms |
| Custom pyramid | 0.21356 ms (11 draws) | 0.51896 ms (13 draws) |
| Resolve | Same-size `CopyResource`; no timestamp result | 0.04744 ms (1 draw) |
| Added custom GPU work | **0.21356 ms** | **0.56640 ms** |
| Total measured bloom-chain work | **0.81516 ms** | **1.16840 ms** |

Smooth 1/2 adds 0.35284 ms more than Smooth 1/4 and approximately 2.65× its custom GPU work. The original Blur15 and composite remain in both totals. These are single-frame GPU counter measurements; they do not measure CPU hook overhead or establish an average across frames.

User visual review reports Smooth 1/4 looks great after the parity correction, while Smooth 1/2 looks worse and costs more. No half-mode removal or default change is implied by the measurements.

### Quarter level-0 optimization experiment
- The private quarter path now skips its zero-weight 1:1 draw and reads the already-thresholded BrightPass texture directly for the first 2:1 downsample. This reduces 11 pyramid draws to 10 while preserving all six mip levels and the widest glow. Half mode is unchanged.
- `StarrySkies_SmoothQuarter_07.rdc` confirms 10 pyramid draws at **0.18224 ms**, down from 0.21356 ms in `06`. Total measured bloom-chain work is 0.80096 ms. The visual result is substantially unchanged, but this capture also exposed a preexisting full-screen washout at lower exposure.
- Real-WARP verification confirms level 0 remains untouched, prethresholded input produces the normalized result, and same-size resolve remains byte-identical.

### Coarse-mip washout experiment
- Equal blurred-level weights allow coarse mips to spread star energy into a full-screen veil. The composite samples only RGB, so alpha and the same-size copy are not the cause.
- Blurred levels now use normalized 1.5× geometric falloff toward finer mips. At six levels the coarsest weight changes from 20% to ~7.6%; all six levels and the widest glow remain active. This is independent of the level-0 optimization and of any future mip-count experiment.
- Geometric weighting alone did not remove the washout. The original sequence in `07` is extraction resource 375 (`0x46`) → BrightPass resource 159 (`0x44`) → Blur15 resource 163 (`0x45`). Quarter was therefore reading unthresholded extraction input rather than actual BrightPass output. It now reads `0x44`; half uses the current HDR data's runtime threshold and scale instead of a hardcoded 0.2.
- Full suite: 31/31 PASS in 9.61 s, including geometric weights, runtime-threshold/scale behavior, two-option UI, and legacy migration. Deployed SHA-256: `128398c7a408307df990730b708de63359ef3bf0b94f180d02b0a1b0c1221aaa`. Visual washout and rounded-bloom review is pending.

### OG comparison needed
- Retain `06` as the pre-optimization baseline and `07` as the level-0 optimization result. Review the geometric-weight build at low and high exposure for washout, local glow, and preservation of the widest skirt.
- Confirm no square boundary, double bloom, missing stars, or scene corruption during continued use. Community Shaders remains off.
