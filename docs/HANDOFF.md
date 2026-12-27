# HANDOFF — Starry Skies

## Current state (2026-12-27)

- G1–G6 are complete. RealSky renders 109,400 catalog stars in OG with skyline depth, motion vectors, no vanilla double-draw, and confirmed silent vanilla fallback when the catalog is renamed.
- G7 is simplified per runtime review: Rendering exposes only exposure, size mode, Angular/Legacy PSF sigma, and Reset. Custom bloom and its second hook are removed; legacy Custom/Off settings migrate to Game. UI scale, extinction, dimming, and detailed GPU controls are removed.
- G8 is implemented and staged for OG runtime verification. The pinned TheStars generator runs deterministically on one cooperative worker with newest-request-wins completion. Catalog disk work uses a separate serialized worker.
- DMUI pages are uncategorized directly under Starry Skies, eliminating duplicate nesting. Rendering, Catalogs, Generator, and a focused Generator preview overlay are registered with `app.open` and `app.togglePreview`.
- Generator exposes all 21 fields, rotation, recipe load/save, New, Generate/Cancel, automatic preview, Revert, and read-only unlock. New starts an empty unprotected Procedural Sky and preserves the previous catalog for Revert. Catalog Save/Save As exists only in Catalogs.
- Generator dialog polling now uses a fixed writable buffer and treats `BUFFER_TOO_SMALL` as pending, fixing the unlock callback failure. Catalogs owns all catalog file operations. Save As opens a filename dialog, validates it, then shows overwrite confirmation. User/Game selection affects browsing only; Save As always targets `Documents/My Games/Fallout4/F4SE/StarrySkies/Catalogs` and writes `.bin` plus `<stem>.recipe.json`. Saved status reports the actual path once.
- Rendering now offers Original and Smooth (quarter resolution). Legacy `SmoothHalf` settings migrate to `SmoothQuarter`; the half-resolution option is removed from the dropdown. Quarter reads actual BrightPass output from logical target `0x44` (resource 159 in `07`); `0x46`/375 is unthresholded extraction input and was the washout source. The private result is resolved back into `0x44` **before** original Blur15, so the original horizontal pass completes the previously oval bloom shape. Same-size output uses `CopyResource`; the original composite remains untouched.
- The pyramid retains the 13-tap filter for 2:1 downsampling but uses four bilinear taps for 1:1 input, eliminating the single-parity checkerboard. Level 0 has zero weight and blurred levels share normalized weight, reducing the hard source dot. Upsampling remains a 3×3 tent.
- OG 2560×1440 EV8 raw-counter measurements from the `06` captures: original extraction/bright/blur/composite work is ~0.602 ms in each frame. Smooth 1/4 adds **0.21356 ms** across 11 pyramid draws (same-size copy has no timestamp result), totaling **0.81516 ms**. Smooth 1/2 adds **0.56640 ms** across 13 pyramid draws plus resolve, totaling **1.16840 ms**. Half therefore adds 0.35284 ms more than quarter and ~2.65× its custom GPU work. These are single-frame GPU measurements, not CPU-hook or averaged performance results.
- User visual review: Smooth 1/4 looks great after the parity fix; Smooth 1/2 looks worse and costs more. Keep this evidence when deciding whether half remains exposed.
- Quarter optimization is confirmed in `StarrySkies_SmoothQuarter_07.rdc`: 10 pyramid draws cost **0.18224 ms**, down from **0.21356 ms** in `06`, with the same six levels and widest glow. Total measured bloom-chain work is **0.80096 ms** in `07`.
- A separate washout experiment is deployed: blurred mip weights now fall off geometrically by 1.5× toward finer levels instead of using equal weights. At six levels the coarsest weight falls from 20% to ~7.6%, retaining the widest glow while reducing full-screen veil. This issue predates the level-0 optimization. Visual review is pending.
- User confirms the bloom is rounded and the washout is fixed; no further capture is needed. Startup settings are now published to the render session on the first star frame, fixing saved exposure/bloom quality being shown in the UI but not applied until a slider moved.
- Full standard suite: **31/31 CTest targets PASS in 12.22 s**, including exact 1:1 impulse-tent, byte-identical same-size resolve, untouched-level-0, geometric-weight, runtime-threshold/scale, two-option UI, and legacy-migration checks. Integration evidence: `INTEGRATION_REPORT_C24B.md` plus the earlier generator reports.
- MO2 deployment is refreshed at `dist/StarrySkies-DEV/` with no Data wrapper. Built/deployed DLL SHA-256: `902b60fe4eeed01e6ea06ba11121917ead90da3301f76f94bb6dd61319a3b614`; deployed exports/version metadata pass.
- C25/C26/C27/C28 are integrated. G8 remains open only for the user's OG runtime checkpoint and any resulting fixes.

## OG runtime checklist

1. Use OG 1.10.163 with Community Shaders off. Confirm RealSky still renders and Rendering EV/PSF edits apply and persist.
2. Open Catalogs: verify game/user roots, Refresh, selection, and Open Folder. Load RealSky and check that the shared preview updates.
3. In Generator, select **New**, set Count to 1,000, and generate. Confirm the empty new catalog becomes a generated sky, then Revert to the previous catalog. Verify the unlock dialog remains usable.
4. In Catalogs, select Save As, edit the filename in the text dialog, and confirm overwrite. Verify the status shows the actual path once, `.bin` and `.recipe.json` exist in the Documents user catalog directory, and the saved catalog reloads after restart.
5. Exercise overwrite, delete, unlock, and revert confirmations. Built-in/protected files must remain unchanged.
6. Open/close the focused preview and verify focus release, resizing, and settings persistence. Inspect F4SE logs for generator initialization, preview publication, worker/thread, or fallback errors.
7. At EV3 and EV8, review Original and Smooth from the same scene. Confirm the washout is gone, bloom is rounded rather than vertically oval, and the dropdown exposes only Original and Smooth. Capture Smooth if further integration or cost investigation is needed.

## Standing constraints

- OG 1.10.163 is the only feature-verified runtime. AE 1.11.240 remains metadata-only; NG unsupported. Community Shaders stays off during baseline testing.
- Strict Core ← Application ← Infrastructure; `src/Composition.cpp` is the only production concrete-infrastructure construction site. Preview publication runs on the engine render thread; workers never touch RenderSession, DMUI, or SettingsService.
- TheStars `1993eafb5f930ba3b36c513d7a7cae8932992e40`; CommonLibF4 AV `e337150ac993daaa9d089fcddf7a6ce9a6bad42f`; DMUI API `acabd633c9d3b9c774247c635b6fe2a22f9807ea`, ABI 2.2.
- Commit and push every verified chunk to private `DGerry83/StarrySkies`. Snapshot this deployable milestone as `VersionBackup/v1` when convenient.
