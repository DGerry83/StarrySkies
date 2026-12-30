# Changelog

## 1.1.0 — Unreleased; publication blocked pending Community Shaders

### Added

- Optional Community Shaders celestial-composition consumer for OG post-upscale rendering. With a compatible CS build, stars render at output resolution with active-rectangle cloud transmittance, crisp FSR output, correct cloud occlusion, existing motion vectors, and no duplicate inner-hook draw.
- Default-off **Diagnostic Logging** checkbox on the Rendering page and `diagnostics.logging` setting. It controls verbose hook/frame messages and periodic `StarrySkiesDiagnostics.log` writes; warnings and errors remain enabled.

### Changed

- Community Shaders remains optional and no CS code or runtime dependency is added to Starry Skies. Without CS, with upscaling off, or with an older CS build that lacks the version-1 callback exports, Starry Skies retains its normal immediate rendering path.
- Updated the settings schema and English translation asset to 171 strings.

### Verification

- OG user testing confirms crisp stars and correct cloud extinction/occlusion with upscaling off and across tested FSR modes. Runtime logs recorded **1,546 scheduled/deferred/succeeded frames with zero failure, stale, cancellation, or fallback latch**.
- Focused celestial ABI and real-WARP cloud-composition tests cover mask attenuation, active-rectangle scaling, state restoration, lifetime validation, and zero steady-state allocation.
- Final 1.1.0.0 build/export/metadata verification, 171-string translation validation, and **38/38 CTest targets PASS in 12.54 s**. Focused settings/UI suites cover default-off logging, schema round-trips, checkbox dispatch, runtime callbacks, reset preservation, and restart persistence.

### Release status

- **Do not publish Starry Skies 1.1.0 until the Community Shaders PR is merged and the corresponding update is released on Nexus.** The current public CS release does not contain the required interop, so the full crisp post-upscale fix is unavailable with that release. Starry Skies 1.1.0 detects older CS builds and preserves pre-upscale rendering rather than requiring CS.

## 1.0.1 — 2026-12-29

### Fixed

- Fixed a loading-screen access violation on the first eligible star pass in 1.0.0. The reported crash was localized through the exact release DLL/PDB to VS shader class-instance cleanup in a one-time D3D11 frame-reader diagnostic.
- Removed that redundant release diagnostic and simplified shared VS/PS shader and class-instance capture to one query per stage while preserving full D3D state restoration, reference ownership, and existing fallback behavior.

### Verification

- New regression check failed against the old two-query implementation at the intended expectation; final real-WARP state-scope coverage passes **308 checks** with zero steady-state allocations and reference mismatches.
- Full standard build and **34/34 CTest targets pass**, plus Query + Load + Version and packed OG/AE `PluginVersionData` verification for 1.0.1.0.
- OG and AE development deployments render 400,000 stars through the fixed code path. User testing passed repeated save/loading transitions, settings, and Original/Smooth bloom on both runtimes; OG testing included Faster Shadows.
- The reporter's exact intermittent loading-screen state was not locally reproduced. The reported Starry Skies call path is removed and the fixed builds passed the OG/AE regression matrix.

### Known limitation

- FSR/DLSS upscaling still produces poor starfield reconstruction. Post-upscale rendering has an approved research roadmap, but that work is shelved and is not included in this hotfix.

## 1.0.0 — 2026-12-28

### Added and changed

- Runtime-verified support on both Fallout 4 OG 1.10.163 and AE 1.11.240, including rendering, settings persistence, catalog management/generation, vanilla fallback, and interior/exterior/weather and save/reload transitions. NG and MS Store/Game Pass remain unsupported.
- Corrected Gregorian calendar (`Calendar` year/month/day/hour with leap-year handling) and sidereal rotation alignment and daily motion, with matching previous-frame angular delta for motion vectors; replaces the vanilla sky rotation's double-counted hour and wrong pole.
- Optional Dear Modding UI (minimum host 0.2.5, raw C ABI, not redistributed) Rendering, Catalogs, and Generator pages plus a focused Generator preview overlay and `app.open` / `app.togglePreview` commands. Basic rendering works without DMUI.
- Rendering controls for exposure, Angular/Legacy PSF sizing, Original or Smooth (quarter-resolution) bloom quality, and Reset to Defaults, which resets rendering settings while preserving the selected catalog. Smooth bloom reads BrightPass output and resolves before original Blur15 with a 13-tap downsample / 3×3 tent-upsample pyramid. Custom/Off bloom and half-resolution Smooth are removed; legacy Custom/Off settings migrate to Original and legacy half-resolution settings migrate to Smooth.
- Corrected Smooth bloom input and level-0 filtering (removes washout and checkerboard parity artifacts) and immediate publication of saved settings on the first star frame.
- Catalogs page with a combined Game/Documents selector, immediate load, duplicate-name disambiguation, protected built-ins, and Save As into `Documents/My Games/Fallout4/F4SE/StarrySkies/Catalogs`. Saves write only `.bin` files with no recipe sidecars; existing sidecar files are left untouched. Generator internal settings persist in `settings.json`.
- Deterministic 21-field TheStars generator on a background worker (newest-request-wins), with New (empty unprotected Procedural Sky), Generate/Cancel, automatic preview, Revert, and read-only unlock confirmation.
- Fresh defaults for new settings: `hyg_v42_tycho2_250k.bin`, 5.0 EV exposure, Legacy Gaussian sigma 0.5 px, and Smooth bloom. Existing saved settings take precedence.
- Bundled catalogs: RealSky 109,400 (`RealSky.bin`, HYG CC BY-SA 4.0), expanded 250,000 (`hyg_v42_tycho2_250k.bin`, default), and expanded 400,000 (`hyg_v42_tycho2_400k.bin`). Expanded catalogs combine HYG CC BY-SA 4.0 with Tycho-2 CC BY-NC 3.0 IGO (NonCommercial restriction applies); Astronexus/ESA attribution, CDS VizieR I/259/tyc2, Hog et al. 2000 citations, dependency MIT notices, and upstream data notices are included with the archive.
- Packaged as `StarrySkies-1.0.0-win-x64.zip` with exactly one top-level `StarrySkies/` folder for MO2 and manual installation.

### Verification

- Full standard CTest suite: **34/34 targets pass**, plus COFF export and packed OG/AE `PluginVersionData` checks via `tools/verify_plugin.py`.
- OG and AE runtime testing passed for catalog sizes (109.4k/250k/400k), generation, Original/Smooth bloom, save/reload, fallback/restoration, and world-state transitions.
- Absolute alignment and sidereal/calendar motion validated on both OG and AE (final fresh-start alignment RMS 0.0263° OG and 0.0204° AE against the ≤0.035° gate).
- Community Shaders is not a dependency; normal Community Shaders rendering and frame generation were tested working on both OG and AE.

### Known limitation

- FSR/DLSS upscaling produces poor starfield reconstruction on OG and AE. Deferred to post-release investigation; drawing stars after the upscaler at output resolution remains only a hypothesis to evaluate.

## 0.1.0 — 2026-12-26

### Added

- RealSky rendering with 109,400 catalog stars through one instanced Gaussian MRT draw, linear HDR scene color, and alpha-weighted motion vectors.
- OG 1.10.163 type-5 render-pass replacement with exact runtime/byte/vtable checks, no vanilla double-draw, and original-dispatch fallback on failure.
- Engine sky rotation/fade, camera current/previous transforms, asymmetric FOV support, skyline depth testing with writes disabled, and existing game bloom/post-processing.
- STRC v4–v6 catalog loading, atomic catalog/settings/recipe persistence, and last-valid catalog retention.
- Application/backend/thread orchestration with bounded synchronous publication and valid-empty catalog behavior.
- Bounded structured diagnostics with renderer/catalog states and `StarrySkiesDiagnostics.log`.
- D3D state capture/restoration, device-loss fallback, real-WARP renderer/state tests, and zero steady-state render allocations.
- Query + Load + Version exports and packed OG/AE metadata. AE 1.11.240 renderer mapping and runtime verification remain pending.
- MO2 development deployment and the `StarrySkies-0.1.0-win-x64.zip` package with schemas, 169 English translation IDs, licenses, and data notices.

### Verification

- Standard CTest: 18/18 targets pass.
- RealSky OG runtime: 109,400 instances with valid frame, state, and target diagnostics.
- RenderDoc capture event 12966 confirms the instanced catalog draw with no vanilla textured star sphere double-draw.
- User visual review confirms RealSky output and skyline occlusion.

### Deferred

- DMUI settings, Custom/Off bloom, full generator UI, AE renderer verification, and Community Shaders/upscaler compatibility testing.
- Expanded Tycho-2 catalog packaging decision.
