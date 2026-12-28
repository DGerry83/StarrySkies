# Expanded Catalog Staging and Performance

## Date: 2026-12-28
## Status: Awaiting OG captures
## Type: Performance

### Staging

- Read-only TheStars source catalogs matched the pinned dependency copies byte-for-byte.
- `hyg_v42_tycho2_250k.bin`: 250,000 stars, 12,000,256 bytes; staged SHA-256 `972400637da01f67470580291e0475f1e353472f273f8ff27d37e1487b20e124`.
- `hyg_v42_tycho2_400k.bin`: 400,000 stars, 19,200,256 bytes; staged SHA-256 `97110934f18c1da344a7da7ef896344d8ddd314dfdc834fd4304263a2cd072e6`.
- Both development copies restore HYG handedness and use the current absolute sidereal rotation `(18.103866577148438, 313.4615478515625, 245.0877685546875)`. TheStars originals are unchanged.
- TheStars' validator passes both staged files with exact star counts. HYG/Tycho-2 attribution and noncommercial notices, project licenses, and upstream notices are staged in `dist/StarrySkies-DEV`.

### Required OG performance evidence

Use OG 1.10.163, Community Shaders off, the same outdoor scene/camera, resolution, exposure, PSF settings, and **Original** bloom for the baseline comparison. Select each catalog through Catalogs and capture one RenderDoc frame:

- `D:/FalloutRenderDocDumps/StarrySkies_Perf109k.rdc`
- `D:/FalloutRenderDocDumps/StarrySkies_Perf250k.rdc`
- `D:/FalloutRenderDocDumps/StarrySkies_Perf400k.rdc`

Measure the instanced star draw's GPU duration, instance count, scene/motion/depth targets, and total frame context separately from the known ~0.2 ms Smooth bloom addition. Single-frame timings will be labeled as such; matched repeated captures can be added if variance obscures scaling.

### OG GPU measurements

All three captures contain one 6-vertex instanced catalog draw at 2560×1440 with R11G11B10 scene, R16G16 motion, and D24S8 depth targets. Raw RenderDoc counter values are seconds (the inspection tool labels them `ms`; the earlier 0.18224 ms bloom result confirms the raw-unit interpretation).

| Catalog | Event | Instances | Raw GPU seconds | GPU time |
|---|---:|---:|---:|---:|
| RealSky 109k | 5017 | 109,400 | 0.0007 | ~0.7 ms |
| Expanded 250k | 5050 | 250,000 | 0.0015 | ~1.5 ms |
| Expanded 400k | 5026 | 400,000 | 0.0018 | ~1.8 ms |

The 400k sky has 3.657× the stars but costs 2.571× the 109k draw. Per-100k cost falls from ~0.640 ms to ~0.600 ms to ~0.450 ms. These are single-frame star-draw timings, excluding CPU hook time, catalog load/upload, and bloom. Smooth resources are present in the captures but are outside these measurements. Full evidence: `PERFORMANCE_REPORT.json`.
