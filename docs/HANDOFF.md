# HANDOFF — Starry Skies

## Current state (2026-12-27)

- G1–G6 are complete. RealSky renders 109,400 catalog stars in OG with skyline depth, motion vectors, no vanilla double-draw, and confirmed silent vanilla fallback when the catalog is renamed.
- G7 is simplified per runtime review: Rendering exposes only exposure, size mode, Angular/Legacy PSF sigma, and Reset. Custom bloom and its second hook are removed; legacy Custom/Off settings migrate to Game. UI scale, extinction, dimming, and detailed GPU controls are removed.
- G8 is implemented and staged for OG runtime verification. The pinned TheStars generator runs deterministically on one cooperative worker with newest-request-wins completion. Catalog disk work uses a separate serialized worker.
- DMUI pages are uncategorized directly under Starry Skies, eliminating duplicate nesting. Rendering, Catalogs, Generator, and a focused Generator preview overlay are registered with `app.open` and `app.togglePreview`.
- Generator exposes all 21 fields, rotation, New, Generate/Cancel, automatic preview, Revert, and read-only unlock. User-facing recipe load/save is removed; internal generator settings still persist in `settings.json`. New starts an empty unprotected Procedural Sky and preserves the previous catalog for Revert.
- Catalogs now uses one combined dropdown across Game and Documents catalogs, with immediate load on selection and duplicate-name disambiguation only when needed. Folder browsing/refresh/open controls are removed. Save As opens a filename dialog, validates it, then shows overwrite confirmation and always targets `Documents/My Games/Fallout4/F4SE/StarrySkies/Catalogs`. Saves write only `.bin`; no new recipe sidecars are read or written, and existing sidecar files are preserved.
- Rendering now offers Original and Smooth (quarter resolution). Legacy `SmoothHalf` settings migrate to `SmoothQuarter`; the half-resolution option is removed from the dropdown. Quarter reads actual BrightPass output from logical target `0x44` (resource 159 in `07`); `0x46`/375 is unthresholded extraction input and was the washout source. The private result is resolved back into `0x44` **before** original Blur15, so the original horizontal pass completes the previously oval bloom shape. Same-size output uses `CopyResource`; the original composite remains untouched.
- The pyramid retains the 13-tap filter for 2:1 downsampling but uses four bilinear taps for 1:1 input, eliminating the single-parity checkerboard. Level 0 has zero weight and blurred levels use normalized 1.5× geometric falloff. Upsampling remains a 3×3 tent.
- OG 2560×1440 EV8 raw-counter measurements from the `06` captures: original extraction/bright/blur/composite work is ~0.602 ms in each frame. Smooth 1/4 adds **0.21356 ms** across 11 pyramid draws (same-size copy has no timestamp result), totaling **0.81516 ms**. Smooth 1/2 adds **0.56640 ms** across 13 pyramid draws plus resolve, totaling **1.16840 ms**. Half therefore adds 0.35284 ms more than quarter and ~2.65× its custom GPU work. These are single-frame GPU measurements, not CPU-hook or averaged performance results.
- User visual review: Smooth 1/4 looks great after the parity fix; Smooth 1/2 looks worse and costs more. Keep this evidence when deciding whether half remains exposed.
- Quarter optimization is confirmed in `StarrySkies_SmoothQuarter_07.rdc`: 10 pyramid draws cost **0.18224 ms**, down from **0.21356 ms** in `06`, with the same six levels and widest glow. Total measured bloom-chain work is **0.80096 ms** in `07`.
- Blurred mip weights fall off geometrically by 1.5× toward finer levels. At six levels the coarsest weight is ~7.6%, retaining the widest glow while limiting full-screen veil.
- User confirms the bloom is rounded and the washout is fixed; no further capture is needed. Startup settings are now published to the render session on the first star frame, fixing saved exposure/bloom quality being shown in the UI but not applied until a slider moved.
- Rendering includes a temporary **Capture Alignment Reference** button. `RealSky.bin` uses rotation **X=346.929651°, Y=41.322096°, Z=70.689390°**, matching the renderer's column-vector convention. Latest direct Stellarium verification is **0.10790° RMS / 0.54476° maximum** across 30 valid HIP correspondences. OG visual review is pending. Comparison artifacts: `build/alignment-annotated.png`, `build/alignment-comparison.png`, and `build/alignment-comparison.csv`.
- Full standard suite: **32/32 CTest targets PASS in 9.73 s**, including alignment JSON content/projection, writer failure, camera-basis extraction, presenter callback, and aligned-catalog reload checks. Integration evidence: `INTEGRATION_REPORT_C24B.md` plus the earlier generator reports.
- MO2 deployment is refreshed at `dist/StarrySkies-DEV/` with no Data wrapper. Built/deployed DLL SHA-256: `64145115a3b0abb6481e97c086e95a5f396e2c6906550a20289444666c918cf3`; deployed RealSky SHA-256: `b9c40781d1c92f4cd48cbfc048dbc450c5812d088c86e09e8a57947c6845caf6`; exports/version metadata pass.
- C25/C26/C27/C28 are integrated. G8 remains open only for the user's OG runtime checkpoint and any resulting fixes.

## OG runtime checklist

1. Use OG 1.10.163 with Community Shaders off. Confirm RealSky still renders and Rendering EV/PSF edits apply and persist.
2. Open Catalogs: verify the combined Game/Documents dropdown enumerates entries and immediately loads the chosen catalog, including RealSky, without folder controls. Check duplicate naming and shared preview updates.
3. In Generator, select **New**, set Count to 1,000, and generate. Confirm the empty new catalog becomes a generated sky, then Revert to the previous catalog. Verify the unlock dialog remains usable.
4. In Catalogs, select Save As, edit the filename in the text dialog, and confirm overwrite. Verify the status shows the actual path once, only a new `.bin` is created in the Documents user catalog directory, no new recipe sidecar appears, existing sidecars remain unchanged, and the saved catalog reloads after restart.
5. Exercise overwrite, delete, unlock, and revert confirmations. Built-in/protected files must remain unchanged.
6. Open/close the focused preview and verify focus release, resizing, and settings persistence. Inspect F4SE logs for generator initialization, preview publication, worker/thread, or fallback errors.
7. At EV3 and EV8, review Original and Smooth from the same scene. Confirm the washout is gone, bloom is rounded rather than vertically oval, and the dropdown exposes only Original and Smooth. At the Fenway reference point, use **Capture Alignment Reference** and verify `alignment-reference.json` contains the current camera/time and useful visible-star correspondences.

## Standing constraints

- OG 1.10.163 is the only feature-verified runtime. AE 1.11.240 remains metadata-only; NG unsupported. Community Shaders stays off during baseline testing.
- Strict Core ← Application ← Infrastructure; `src/Composition.cpp` is the only production concrete-infrastructure construction site. Preview publication runs on the engine render thread; workers never touch RenderSession, DMUI, or SettingsService.
- TheStars `1993eafb5f930ba3b36c513d7a7cae8932992e40`; CommonLibF4 AV `e337150ac993daaa9d089fcddf7a6ce9a6bad42f`; DMUI API `acabd633c9d3b9c774247c635b6fe2a22f9807ea`, ABI 2.2.
- Commit and push every verified chunk to private `DGerry83/StarrySkies`. Snapshot this deployable milestone as `VersionBackup/v1` when convenient.
