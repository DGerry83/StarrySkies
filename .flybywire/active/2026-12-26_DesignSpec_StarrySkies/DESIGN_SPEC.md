# Design Specification: Starry Skies

## 1. Overview

### 1.1 Project Name
Starry Skies.

### 1.2 One-Sentence Pitch
A Fallout 4 mod that replaces the vanilla textured star dome with real-time catalog-driven Gaussian star splats, with optional in-game rendering controls and procedural catalog authoring.

### 1.3 Target Platform & Runtime
- Platform: Windows 10/11 x64, Steam Fallout 4 with D3D11.
- Runtime: native C++23 F4SE plugin using an immediate D3D11 context.
- Release versions: OG Fallout 4 **1.10.163** and AE **1.11.240** only. NG 1.10.984 is unsupported; no MS Store/Game Pass support.
- UI: Dear Modding UI raw C ABI 2.x; optional at runtime.
- MVP runtime: OG 1.10.163. AE is a later verified milestone.

### 1.4 Distribution
`StarrySkies-<version>-win-x64.zip` with exactly one top-level `StarrySkies/` folder for MO2 or manual installation. Required package files are the native DLL, built-in RealSky and expanded 250k/400k catalogs, schemas, English translations, README, licenses/notices, and changelog. PDBs, logs, captures, test output, and diagnostic DLLs are excluded.

---

## 2. Design Intent

### 2.1 Core Experience
RealSky works with zero configuration: the player sees a real-time catalog-rendered sky that respects Fallout 4 weather, visibility, skyline occlusion, HDR bloom, tonemapping, and camera motion. Advanced users can later adjust exposure, PSF size, bloom, attenuation, and rotation, then author and save deterministic catalogs without leaving the game.

### 2.2 Success Criteria
- The vanilla sphere is not double-drawn; RealSky renders from catalog data with correct orientation and color.
- Skyline objects occlude stars, and current/previous transforms produce correct motion vectors.
- Game bloom is preserved by default; Custom and Off never apply two bloom pipelines to stars.
- Vanilla rendering resumes on unsupported runtime, initialization/device failure, or missing/invalid required catalog.
- Settings, generated catalogs, and recipes persist atomically without save-game changes.
- Generator output is deterministic and matches the pinned TheStars implementation for equivalent recipes.
- OG and AE claims are verified separately. CS-off behavior is hardened before optional CS-on testing.
- Matched captures and the user's in-game artistic review approve the result. Early performance data is informational, with no preset target.

### 2.3 Inspiration & References
- TheStars engine/library: https://github.com/DGerry83/TheStars
- Vanilla `Meshes/Sky/Stars.nif`, `BSSkyShaderProperty`, and climate records.
- Captures `D:/FalloutRenderDocDumps/StarsVisible.rdc` and `D:/FalloutRenderDocDumps/ReflectedLightLogClamp/Fallout4_Reflected Light.rdc`.
- OG native analysis of `Fallout4.exe.unpacked.exe`, SHA-256 `9a147a35686691ac6c52c2b3bc24027fc26119c2eb77716e10900af29a61609e`.
- DMUI: https://github.com/Dear-Modding-FO4/DearModdingUI and its API repository.
- Community Shaders: https://github.com/northaxosky/fallout4-community-shaders
- Evidence artifacts: `RENDERER_EVIDENCE.md`, `ARCHITECTURE_RESEARCH.md`, and `ARCHITECTURE_JUSTIFICATION.md` in this session.

---

## 3. Scope

### 3.1 In Scope
- STRC v4–v6 catalog reading and v6 writing, with RealSky as the default.
- Gaussian point-source splats, exposure, angular/legacy PSF sizing, rotation, and flat attenuation controls.
- Vanilla NIF/climate scheduling and fade, astronomical sidereal sky rotation, skyline depth, and motion-vector generation.
- Game, Custom, and Off bloom modes, with tonemapping/output fixed to Off/Linear internally.
- OG and AE native renderer integration with explicit loader metadata and fallback behavior.
- Optional DMUI rendering settings, catalog management, diagnostics, and full procedural generator UI.
- Atomic JSON settings/recipes and STRC user catalogs with read-only protection.
- Informational GPU/CPU/count/overdraw diagnostics and matched visual/capture verification.
- Optional CS/upscaler compatibility documentation after baseline hardening.

### 3.2 Out of Scope
- NG, MS Store/Game Pass, and any unverified runtime claims.
- Replacing `BSSkyShaderProperty` or shipping a custom NIF/property/ESP for the baseline.
- A second D3D device, deferred-context rendering, Papyrus frame loops, or runtime catalog downloads.
- A physical atmosphere, sun, planet, or wavelength/airmass extinction simulation in the initial milestones.
- Exposing ACES/sRGB output controls or making depth/motion vectors optional.
- Native DMUI file-picker dialogs; an in-DMUI browser is used instead.
- Mandatory CS or upscaler compatibility fixes, or CS interop patches without direct evidence.
- Placeholder art, new fonts/icons/sounds/SWF/Papyrus scripts, or save-game edits.
- Numeric performance targets before in-game measurements exist.

### 3.3 Minimum Viable Product (MVP)
Version `0.1.0`, on OG 1.10.163, is a complete basic rendering experience:

- Automatic RealSky loading and type-5 render-pass replacement with no vanilla double-draw.
- Linear HDR Gaussian splats using the validated sidereal rotation, engine fade, depth, and motion-vector behavior.
- Game bloom only, with TheStars' internal bloom, ACES, and sRGB disabled.
- Vanilla fallback and detailed diagnostics, without DMUI, custom bloom, generator UI, or AE claims.
- Initial OG hook/thread/state verification, basic state-restoration checks, matched captures, and artistic review.

### 3.4 Deferred / Future Work
- `0.2.0`: DMUI rendering settings and Custom/Off bloom injection after game bloom extraction.
- `0.3.0`: full generator/catalog UI and recipe workflows.
- `1.0.0`: verified OG and AE functionality and documented compatibility status.
- Later: optional physical extinction research, CS-on interop if justified, and upscaler-specific improvements if needed.
- Release decision: bundle expanded 250k/400k catalogs and require Dear Modding UI 0.2.5 or newer for the optional UI.

---

## 4. Technical Architecture

### 4.1 Technology Stack
| Layer | Technology | Purpose |
|---|---|---|
| Core | C++ domain models and TheStars Core | Catalogs, settings, validation, generation, PSF/projection/motion math, state rules |
| Application | C++ use cases, presenters, service interfaces | Render sessions, catalog/settings workflows, generation jobs, diagnostics |
| Native host | F4SE + LucaDotGit/CommonLibF4 AV, one C++23 DLL | OG/AE lifecycle, Address Library IDs, render-pass interception |
| Rendering | D3D11 immediate context and adapted TheStars HLSL | Gaussian splats, linear HDR, depth, motion vectors, custom bloom |
| UI | Dear Modding UI raw C ABI 2.x | Optional native settings/catalog/generator/diagnostics pages |
| Persistence | STRC v6 and versioned JSON | Catalogs, settings, deterministic recipes, atomic saves |
| Build | CMake 4.3+, vcpkg, MSVC or clang-cl | Reproducible pinned native builds and metadata/export checks |
| Source integration | TheStars `add_subdirectory` at a later stable pin | Reuse source-tree-only STRC/JSON infrastructure |

### 4.2 Data Sources
- `Data/StarrySkies/Catalogs/RealSky.bin`: loaded at initialization; if absent/invalid, vanilla fallback.
- User STRC catalogs and recipe JSON: loaded on demand from `Documents/My Games/Fallout4/F4SE/StarrySkies/Catalogs/`.
- `settings.json`: read at startup and after validated external edits only when explicitly requested; no runtime downloads.
- Engine `BSRenderPass`, property, geometry, transforms, target bindings, and scheduling: consumed only when the engine schedules stars.
- Validation occurs off the render thread; GPU upload and render calls occur only on the immediate-context owner thread. The previous ready catalog remains active during loads.

### 4.3 Update Cadence & Performance
- Rendering runs only during the engine's scheduled star pass, not on a Papyrus timer.
- Settings apply on demand; disk writes are debounced by 500 ms and flushed on clean shutdown away from the render hot path.
- Generation uses background workers with newest-request-wins cancellation and publication.
- GPU diagnostics are opt-in; measurements include pass GPU time, hook CPU time, catalog/visible counts, PSF/overdraw indicators, resolution, and compatibility state.
- The vanilla star draw measured approximately 10–16 μs. No new numeric performance target is set before in-game evidence; optimization is measurement-driven.
- No unbounded logging, allocation, file I/O, JSON processing, or UI work is allowed in the render hook.

### 4.4 Persistence
- `Documents/My Games/Fallout4/F4SE/StarrySkies/settings.json`: rendering settings, active catalog path, UI state, diagnostics preference, and current generator recipe.
- `Documents/My Games/Fallout4/F4SE/StarrySkies/Catalogs/`: user STRC catalogs and `<CatalogName>.recipe.json` sidecars.
- Rotation is catalog metadata in STRC. Save-game data is never modified.
- Writes are atomic. Unknown future schemas are preserved without overwrite; known migrations create `.bak`. Invalid input preserves the last valid in-memory state, and startup uses defaults without immediately rewriting the invalid source.

### 4.5 Pattern Selection
| Problem / Concern | Selected Pattern | Justification ("Use When" match) |
|---|---|---|
| F4SE-hosted lifecycle | Plugin architecture | The game loads a native plugin with load/enable/fallback transitions |
| Renderer/catalog/generator/UI modes | State machine | Each has explicit states, entry conditions, and transitions |
| Catalogs/settings/recipes | Repository | Persistent entities need load/save/query/delete and test substitution |
| Validation/upload/render/bloom stages | Pipeline | Ordered stages have defined inputs, outputs, and skip rules |
| Settings/generator UI | MVP | Presenters are testable and DMUI views remain passive |
| Construction | Composition root | Complex native dependencies require one explicit wiring point |

No ECS, internal event bus, command history, global service container, or generic factory framework is introduced.

---

## 5. Mechanics & Behavior

### 5.1 Activation & Triggers
F4SE loads the plugin and project-owned metadata. Initialization loads RealSky automatically. The hook acts only when the engine schedules the vanilla type-5 star pass; interiors or weather that suppress it require no separate visibility path. Unsupported runtimes never install hooks. DMUI registration occurs at `PostPostLoad` and is independent of rendering.

### 5.2 State Machine
- Renderer: `Initializing` → `Active`; any initialization/device failure → `VanillaFallback`; unsupported version → `UnsupportedRuntime` with no hooks.
- Catalog: `Loading` → `Ready` or `Failed`; previous `Ready` data stays active during loading/failure.
- Generator: `Idle` → `Generating` → `Idle` on current success, `Cancelling` on supersession/cancel, `Saving` after a result, and `Error` on failure. Late results never publish.
- DMUI: `Unavailable` → `Registering` → `Ready`; absence/ABI failure disables only custom UI.
- Device recovery requires a valid renderer on the engine's device; Starry Skies never creates a second device.

### 5.3 Core Algorithms
- Apparent flux is `10^(-0.4 × apparentMagnitude) × 2^Exposure` multiplied by linear catalog color.
- Gaussian PSF is `exp(-0.5 × radius² / sigma²) / (2π sigma²)`. Angular sigma converts arcminutes through target height/FOV; legacy sigma is fixed in pixels. Shared shader clamp is 0.5–100 px, with a 3.5-sigma quad half-extent.
- Apply catalog metadata rotation first, then Starry Skies' sidereal transform. Use `Calendar.GetDaysPassed()` without adding hour again, a `0.997269566`-day period, and the Fenway celestial pole `[0, cos(42.34553°), sin(42.34553°)]`. Preserve current and previous transforms for motion vectors; reconstruct previous time from the vanilla angular delta with its 2× time-of-day factor removed.
- Use `LESS_EQUAL` depth testing with depth writes disabled. Use `SRC_ALPHA + ONE`, or `ONE + ONE` when visibility is already multiplied into RGB.
- Motion vectors are current-minus-previous projected XY scaled by `(-0.5, +0.5)` in the confirmed R16G16 target convention.
- Game mode renders before game bloom extraction. Custom/Off renders after extraction and before tonemapping; Custom applies linear TheStars bloom, avoiding double bloom.
- Extinction and dimming are flat `1/(1 + strength)` multipliers for strength > 0, not physical simulations.
- Behind-camera stars are culled. Settings are validated/clamped and non-finite inputs rejected.
- Generation uses the recipe seed, deterministic ordering, and all 21 editable fields plus `generation.algorithmVersion`.

### 5.4 Edge Cases & Failure Modes
- Empty valid catalog: intentionally no stars. Missing/invalid required catalog: vanilla fallback.
- Loading never clears the previous ready catalog before replacement is valid.
- Unsupported runtime: no hook installation. Device/renderer failure: vanilla fallback without another device.
- Invalid settings/recipes: retain last-valid state and report field/path details.
- Save errors: active catalog remains active and the failure is not reported as success.
- Protected/bundled/unsaved catalog deletion is refused. Overwrite, unlock, delete, reset, and preview revert require confirmation.
- Missing DMUI: file-based rendering continues without custom UI. Errors go to the Starry Skies log and DMUI diagnostics when available.

---

## 6. User Experience & Interface

### 6.1 Access Method
DMUI `Starry Skies` category with `Rendering`, `Catalogs`, `Generator`, and `Diagnostics`. Actions open the category and toggle the preview workspace; no custom hotkey is assigned by default. The in-DMUI browser opens user/game catalog roots; saves are restricted to the Documents catalog directory.

### 6.2 Layout & Positioning
- Standard pages use DMUI's host-owned modal navigation and z-order.
- Focused preview places a right-anchored 420 px control panel, resizable 320–520 px, with 24 px outer margins. The actual game sky remains the preview on the left.
- A 24 px bottom status bar reports progress/results. Content scrolls when vertical space is insufficient.
- Generated results preview automatically; `Revert` restores the previous catalog and `Save As` writes the result.
- Generator section order: catalog, rendering, rotation, main generation, advanced generation, galactic structure.

### 6.3 Visual Design System
| Element | Color | Size/Shape | Font | Effects |
|---|---|---|---|---|
| Host modal/pages | DMUI host palette | Responsive host navigation | Host default, nominal 16 px at 100% | Native host chrome and focus |
| Focused control panel | Host panel/background role | 420 px wide, 320–520 resizable, right anchored, 24 px margins | Host default | 1 px host border, scrolling |
| Settings rows | Host primary/muted text | 32 px height, 8 px base spacing, 4 px rounding | Host default | Native hover/active/disabled |
| Status bar | Host semantic roles with text/icon | 24 px height | Host default | No color-only status |
| Generator sections | Host primary/accent roles | Remaining workspace height, ordered collapsible groups | Host default | Native expand/collapse |
| Generation progress | Host accent and text | Available panel width, determinate when known | Host default | Update once per UI frame |
| Notifications | Host success/warning/error/info roles with text/icon | DMUI native toast placement | Host default | DMUI native duration/queue |
| Disabled/unavailable controls | Host muted role | Normal control dimensions | Host default | No custom animation |

### 6.4 Animation & Timing
No custom animation or flashing. Rendering changes apply immediately. Generation progress updates once per UI frame without blocking the sky. DMUI supplies native menu transitions and busy/disabled states.

### 6.5 Audio Feedback
None. No audio or haptics.

### 6.6 Accessibility
Support DMUI keyboard, mouse, and gamepad navigation and 100%, 125%, 150%, and 200% scaling. Long labels wrap and panels scroll. Status uses text/icons as well as color. English ships initially with DMUI-compatible translation keys for every string, tolerance for longer translations, and no initial RTL-specific requirement.

---

## 7. Content & Strings

### 7.1 User-Facing String Table
| Context | String ID | English Text | Notes |
|---|---|---|---|
| Application | `app.name` | Starry Skies | Category/title |
| Application | `app.open` | Open Starry Skies | Action |
| Application | `app.togglePreview` | Toggle Preview | Action |
| Application | `app.version` | Version {version} | Substitution |
| Application | `app.repository` | Project repository | About |
| Application | `app.licenses` | View licenses and attribution | About |
| Navigation | `page.rendering` | Rendering | Page |
| Navigation | `page.catalogs` | Catalogs | Page |
| Navigation | `page.generator` | Generator | Page |
| Navigation | `page.diagnostics` | Diagnostics | Page |
| Common | `common.close` | Close | Button |
| Common | `common.cancel` | Cancel | Button |
| Common | `common.open` | Open | Button |
| Common | `common.overwrite` | Overwrite | Button |
| Common | `common.revert` | Revert | Button |
| Common | `common.resetDefaults` | Reset to Defaults | Button |
| Common | `common.resetStats` | Reset Statistics | Button |
| Common | `common.openLogFolder` | Open Log Folder | External directory |
| Common | `common.fileName` | File name | Input |
| Common | `common.directory` | Directory | Browser |
| Common | `common.userCatalogs` | User Catalogs | Browser root |
| Common | `common.gameCatalogs` | Game Catalogs | Browser root |
| Common | `common.notApplicable` | Not applicable | Empty/disabled value |
| Rendering | `render.section` | RENDERING | Section |
| Rendering | `render.starSizeMode` | Star Size Mode | Combo |
| Rendering | `render.sizeAngular` | Angular (arcminutes) | Option |
| Rendering | `render.sizeLegacy` | Legacy (pixels) | Option/default |
| Rendering | `render.starSoftness` | Star Softness | Slider |
| Rendering | `render.starSoftnessTip` | Gaussian PSF kernel width in arcminutes or pixels; this is not a physical stellar disk size. | Tooltip |
| Rendering | `render.exposure` | Exposure | Slider |
| Rendering | `render.exposureTip` | Exposure in EV stops. | Tooltip |
| Rendering | `render.bloomMode` | Bloom Mode | Combo |
| Rendering | `render.bloomGame` | Game | Option/default |
| Rendering | `render.bloomCustom` | Custom | Option |
| Rendering | `render.bloomOff` | Off | Option |
| Rendering | `render.bloomModeTip` | Game uses the existing game bloom chain. Custom uses star-only linear bloom after game bloom extraction. Off prevents bloom on stars. | Tooltip |
| Rendering | `render.customBloomPipeline` | Custom Bloom Pipeline | Combo, Custom only |
| Rendering | `render.bloomClassic` | Classic (Spiky) | Option |
| Rendering | `render.bloomSoft` | Soft HDR | Option/default |
| Rendering | `render.bloomThreshold` | Bloom Threshold | Slider, Custom only |
| Rendering | `render.bloomThresholdTip` | Custom-mode HDR values above this threshold contribute to bloom. Game mode uses the game's threshold. | Tooltip |
| Rendering | `render.bloomIntensity` | Bloom Intensity | Slider, Custom only |
| Rendering | `render.bloomIntensityTip` | Custom-mode bloom contribution strength. Game mode uses the game's intensity. | Tooltip |
| Rendering | `render.extinction` | Atmospheric Extinction | Slider |
| Rendering | `render.extinctionTip` | Flat manual attenuation; no physical atmosphere is simulated. Off disables the effect. | Tooltip |
| Rendering | `render.dimming` | Glare / Planetary Dimming | Slider |
| Rendering | `render.dimmingTip` | Flat manual attenuation; no sun or planet is simulated. Off disables the effect. | Tooltip |
| Rendering | `render.rotationSection` | CATALOG ROTATION | Section |
| Rendering | `render.rotationX` | Rotation X (Tilt) | Slider |
| Rendering | `render.rotationY` | Rotation Y (Yaw) | Slider |
| Rendering | `render.rotationZ` | Rotation Z (Roll) | Slider |
| Rendering | `render.rotationTip` | Align catalog directions before applying the game's sky rotation. | Tooltip |
| Catalog | `catalog.section` | Star Catalog | Section |
| Catalog | `catalog.active` | Active Catalog | Label |
| Catalog | `catalog.none` | (None) | Empty value |
| Catalog | `catalog.displayName` | Display Name | Input |
| Catalog | `catalog.fileName` | Filename | Label |
| Catalog | `catalog.defaultFileName` | MyStarfield | Default basename |
| Catalog | `catalog.defaultDisplayName` | Procedural Sky | Default generated name |
| Catalog | `catalog.readOnly` | Read-Only Protection | Toggle |
| Catalog | `catalog.readOnlyPrefix` | [RO]  | Prefix includes trailing space |
| Catalog | `catalog.save` | Save | Button |
| Catalog | `catalog.saveAs` | Save As... | Button |
| Catalog | `catalog.saveAsTitle` | Save Catalog As | Browser title |
| Catalog | `catalog.new` | New | Button |
| Catalog | `catalog.load` | Load | Button |
| Catalog | `catalog.loadTitle` | Open Catalog | Browser title |
| Catalog | `catalog.openFolder` | Open Folder | Browser |
| Catalog | `catalog.delete` | Delete Catalog | Button |
| Catalog | `catalog.unlock` | Unlock for Editing | Button |
| Catalog | `catalog.loadRecipe` | Load Generation Recipe... | Button |
| Catalog | `catalog.saveRecipe` | Save Generation Recipe | Button |
| Catalog | `catalog.recipeSaveTitle` | Save Generation Recipe | Browser title |
| Catalog | `catalog.revertPreview` | Revert to Previous Catalog | Button |
| Catalog | `catalog.unsaved` | Unsaved | State label |
| Catalog | `catalog.readOnlyTip` | Protected catalogs require explicit unlock before editing or overwriting. | Tooltip |
| Generation | `section.mainGeneration` | MAIN GENERATION | Section |
| Generation | `section.advancedGeneration` | ADVANCED GENERATION | Section |
| Generation | `section.galacticStructure` | GALACTIC STRUCTURE | Section |
| Generation | `generation.seed` | Catalog Seed | Input |
| Generation | `generation.seedTip` | Random seed for deterministic star placement. | Tooltip |
| Generation | `generation.randomizeSeed` | Randomize Seed | Button |
| Generation | `generation.size` | Catalog Size | Slider |
| Generation | `generation.sizeTip` | Number of stars to generate. | Tooltip |
| Generation | `generation.minMagnitude` | Min Magnitude | Slider |
| Generation | `generation.maxMagnitude` | Max Magnitude | Slider |
| Generation | `generation.magnitudeTip` | Apparent visual magnitude; lower values are brighter. | Shared tooltip |
| Generation | `generation.heroCount` | Hero Star Count | Slider |
| Generation | `generation.heroCountTip` | Number of prominent bright stars. | Tooltip |
| Generation | `generation.mainSequence` | Main Sequence Strength | Slider |
| Generation | `generation.mainSequenceTip` | 0.0=Unconstrained, 1.0=Strict magnitude/temperature correlation. | Tooltip |
| Generation | `generation.redGiant` | Red Giant Frequency | Slider |
| Generation | `generation.redGiantTip` | Frequency of red-giant stars from 0 (none) to 1 (maximum). | Tooltip |
| Generation | `generation.colorSaturation` | Color Saturation | Slider |
| Generation | `generation.colorSaturationTip` | 0.5=Realistic, 1.0=Natural, 2.0=Vivid, 4.0=Hyper-saturated. | Tooltip |
| Generation | `generation.magnitudeBias` | Brightness Distribution | Slider |
| Generation | `generation.magnitudeBiasTip` | Controls the distribution of apparent visual magnitudes. | Tooltip |
| Generation | `generation.populationBias` | Stellar Population | Slider |
| Generation | `generation.populationBiasTip` | Shift toward older/red or younger/blue stars. | Tooltip |
| Generation | `generation.clustering` | Star Clustering | Slider |
| Generation | `generation.clusteringTip` | Strength of hierarchical spatial clustering. | Tooltip |
| Generation | `generation.discFlatness` | Disc Flatness | Slider |
| Generation | `generation.discFalloff` | Disc Falloff | Slider |
| Generation | `generation.bandBoost` | Band Boost | Slider |
| Generation | `generation.bandSharpness` | Band Sharpness | Slider |
| Generation | `generation.bulgeIntensity` | Bulge Intensity | Slider |
| Generation | `generation.bulgeWidth` | Bulge Width | Slider |
| Generation | `generation.bulgeHeight` | Bulge Height | Slider |
| Generation | `generation.bulgeSoftness` | Bulge Softness | Slider |
| Generation | `generation.bulgeNoiseScale` | Bulge Noise Scale | Slider |
| Generation | `generation.bulgeNoiseStrength` | Bulge Noise Strength | Slider |
| Generation | `generation.galacticTip` | Controls deterministic galactic distribution and shape. | Shared tooltip |
| Generation | `generation.generate` | Generate Catalog | Button |
| Generation | `generation.generating` | Generating... | State |
| Generation | `generation.cancel` | Cancel | Button |
| Diagnostics | `diagnostics.logging` | Diagnostic Logging | Toggle, default off |
| Diagnostics | `diagnostics.loggingTip` | Write verbose hook, frame, and periodic diagnostics logs. Warnings and errors are always recorded. | Tooltip |
| Diagnostics | `diagnostics.gpuTimings` | GPU Timings | Toggle |
| Diagnostics | `diagnostics.catalogStars` | Catalog Stars | Value |
| Diagnostics | `diagnostics.visibleStars` | Visible Stars | Value, shown only when current |
| Diagnostics | `diagnostics.frameTime` | Frame Time | Value |
| Diagnostics | `diagnostics.starSplat` | Star Splat | Pass |
| Diagnostics | `diagnostics.bloomPrefilter` | Bloom Prefilter | Pass |
| Diagnostics | `diagnostics.horizontalBlur` | Horizontal Blur | Pass |
| Diagnostics | `diagnostics.verticalBlur` | Vertical Blur | Pass |
| Diagnostics | `diagnostics.composite` | Composite | Pass |
| Diagnostics | `diagnostics.resolution` | Resolution | Value |
| Diagnostics | `diagnostics.communityShaders` | Community Shaders | Status |
| Diagnostics | `diagnostics.upscaler` | Upscaler | Status |
| Diagnostics | `diagnostics.runtime` | Runtime | Value |
| Diagnostics | `diagnostics.rendererState` | Renderer State | Value |
| Diagnostics | `diagnostics.catalogState` | Catalog State | Value |
| Diagnostics | `diagnostics.enabled` | Enabled | State |
| Diagnostics | `diagnostics.disabled` | Disabled | State |
| Diagnostics | `diagnostics.notMeasured` | Not measured | State |
| Diagnostics | `diagnostics.stale` | Stale | State |

### 7.2 Notifications & Feedback Messages
| Trigger | Message |
|---|---|
| Idle | `status.ready`: Ready |
| No active catalog | `status.noCatalog`: No catalog loaded |
| Empty valid catalog | `status.emptyCatalog`: Empty catalog |
| Catalog load starts | `status.loadingCatalog`: Loading catalog... |
| Catalog save starts | `status.savingCatalog`: Saving catalog... |
| Recipe changed | `status.generationPending`: Generation settings changed. Generate to apply them. |
| Load succeeds | `status.catalogLoaded`: Loaded {name} ({count} stars). |
| Catalog save succeeds | `status.catalogSaved`: Catalog saved to {path}. |
| Recipe save succeeds | `status.recipeSaved`: Generation recipe saved to {path}. |
| Generation succeeds | `status.generationComplete`: Generated {count} stars in {milliseconds} ms. |
| Generation is cancelled | `status.generationCancelled`: Generation cancelled. |
| Preview reverts | `status.reverted`: Reverted to the previous catalog. |
| Defaults reset | `status.defaultsReset`: Rendering settings reset to defaults. |
| DMUI unavailable | `status.dmuiUnavailable`: Dear Modding UI is unavailable. Using file-based configuration. |
| Vanilla fallback | `status.vanillaFallback`: Starry Skies is disabled; using vanilla stars. |
| Unlock confirmation | `confirm.unlock`: Unlock {name} for editing? Changes affect the saved catalog only when you save. |
| Delete confirmation | `confirm.delete`: Delete {name}? This permanently deletes the catalog file. |
| Overwrite confirmation | `confirm.overwrite`: Overwrite existing files? |
| Reset confirmation | `confirm.resetDefaults`: Reset all rendering settings to their defaults? |
| Revert confirmation | `confirm.revert`: Discard this preview and restore the previous catalog? |
| Validation error | `error.invalidSettings`: Invalid settings: {details} |
| Catalog load error | `error.catalogLoad`: Failed to load catalog {path}: {error} |
| Catalog save error | `error.catalogSave`: Failed to save catalog {path}: {error} |
| Recipe load error | `error.recipeLoad`: Failed to load generation recipe {path}: {error} |
| Recipe save error | `error.recipeSave`: Failed to save generation recipe {path}: {error} |
| Settings error | `error.settings`: Settings could not be read or saved: {error} |
| RealSky missing | `error.realSkyMissing`: The default 250k catalog is missing. Restore Data/StarrySkies/Catalogs/hyg_v42_tycho2_250k.bin or select another catalog. |
| Device loss | `error.deviceRemoved`: The graphics device was lost. Starry Skies has switched to vanilla stars. |
| Unsupported runtime | `error.unsupportedRuntime`: Starry Skies supports Fallout 4 1.10.163 and 1.11.240. This runtime is unsupported; no hooks were installed. |
| Protected edit | `error.readOnly`: Catalog is read-only; unlock before editing generation settings. |
| Invalid save root | `error.saveLocation`: Catalogs must be saved under the Starry Skies user catalog directory. |
| Missing filename | `error.fileNameRequired`: Enter a file name. |
| Wrong extension | `error.fileExtension`: Choose a {extension} file. |
| Missing directory | `error.directoryMissing`: The selected directory does not exist. |
| Generation error | `error.generation`: Generation failed: {error} |

Underlying validation errors retain their specific field/path messages when substituted for `{error}` or `{details}`.

### 7.3 Voice / Tone Guidelines
Concise technical player-facing language. Keep TheStars catalog terminology, use Game/Custom/Off for bloom ownership, and explain physical versus flat attenuation accurately. No lore roleplay, jokes, alarmism, or claims that flat attenuation simulates an atmosphere. Errors identify operation, path/field where available, and resulting fallback.

---

## 8. Assets

### 8.1 Asset Inventory
| Asset ID | Type | File Path | Source | Format | Status |
|---|---|---|---|---|---|
| `SS_Plugin` | Native DLL | `Data/F4SE/Plugins/StarrySkies.dll` | New plus pinned TheStars/AV code | x64 DLL | Required |
| `SS_RealSky` | Catalog | `Data/StarrySkies/Catalogs/RealSky.bin` | TheStars/HYG | STRC | Required; CC BY-SA 4.0 |
| `SS_DefaultRecipe` | Configuration | `Data/StarrySkies/Config/default.recipe.json` | TheStars | JSON schema/algorithm v1 | Required |
| `SS_RecipeSchema` | Schema | `Data/StarrySkies/Config/recipe.schema.json` | TheStars | JSON Schema | Required |
| `SS_SettingsSchema` | Schema | `Data/StarrySkies/Config/settings.schema.json` | New | JSON Schema v1 | Required |
| `SS_English` | Translations | `Data/Interface/Translations/StarrySkies_en.txt` | New | DMUI translation keys | Required |
| `SS_License` | License | `LICENSE` | New | GPL-3.0 text | Required |
| `SS_Notices` | Notices | `THIRD_PARTY_NOTICES.md` | Dependency inventory | Markdown | Required |
| `SS_DataLicense` | Data notices | `DATA_LICENSE.txt` | TheStars/catalog sources | Text | Required |
| `SS_Readme` | Documentation | `README.md` | New | Markdown | Required |
| `SS_Changelog` | Documentation | `CHANGELOG.md` | New | Markdown | Required |
| `SS_Shaders` | Shader bytecode | Embedded in DLL | Adapted TheStars HLSL | Compiled at build time | Required; no loose pack |
| `SS_ExpandedCatalogs` | Bundled expanded catalogs | `Data/StarrySkies/Catalogs` | TheStars HYG/Tycho-2 | STRC | Required; upstream notices included |
| `SS_UserCatalogs` | User content | Documents catalog directory | Player-generated | STRC + JSON | Not shipped |

No new NIF, texture, icon, font, sound, music, cursor, SWF, MCM config, Papyrus script, or ESP is required. Vanilla `Stars.nif` is a game asset and is not redistributed. DMUI provides theme/navigation/icons.

### 8.2 Placeholder Policy
No placeholder assets ship. Development may use the deterministic default procedural recipe, and failures use vanilla stars instead of temporary art. Runtime/default assets must be final and attributed before release.

---

## 9. Configuration

### 9.1 User Settings
| Setting ID | Type | Default | Range | Description |
|---|---|---|---|---|
| `render.exposure` | Slider | `5.0 EV` | `-2.0` to `8.0 EV` | Linear `2^EV` exposure |
| `render.sizeMode` | Combo | `Legacy` | Angular / Legacy | PSF sigma units |
| `render.angularSigma` | Slider | `1.0 arcmin` | `1.0` to `2.0 arcmin` | Angular Gaussian sigma |
| `render.legacyPixelSigma` | Slider | `0.5 px` | `0.5` to `4.0 px` | Fixed-pixel Gaussian sigma |
| `render.bloomMode` | Combo | `Game` | Game / Custom / Off | Bloom ownership/injection |
| `render.customBloomPipeline` | Combo | `SoftHdr` | Classic / Soft HDR | Custom bloom implementation |
| `render.bloomQuality` | Combo | `SmoothQuarter` | Original / SmoothQuarter | Game or custom smooth bloom |
| `render.bloomThreshold` | Slider | `0.08` linear (`8.0` UI) | `0.0` to `0.1` (`0–10` UI) | Custom threshold |
| `render.bloomIntensity` | Slider | `0.5` linear (`1.0` UI) | `0.0` to `2.0` (`0–2` UI) | Custom intensity |
| `render.extinction` | Slider | `0.0` | `0.0` to `2.0` | Flat attenuation |
| `render.dimming` | Slider | `0.0` | `0.0` to `2.0` | Flat attenuation |
| `render.rotationX/Y/Z` | Sliders | Catalog metadata | `0.0` to `360.0°` | Catalog rotation |
| `ui.scale` | Combo | `100%` | `100/125/150/200%` | DMUI scale |
| `diagnostics.detailedGpu` | Toggle | `false` | Boolean | Detailed GPU profiling |
| `diagnostics.logging` | Toggle | `false` | Boolean | Verbose F4SE and periodic diagnostics-file logging; warnings/errors always enabled |
| `catalog.activePath` | Path | Empty = built-in expanded 250k | Valid path or empty | Active catalog |
| `ui.previewState` | State | DMUI default | Valid workspace state | Preview visibility/layout |
| `generator.recipe` | Recipe | TheStars default | Valid schema/algorithm v1 | Current generation draft |

Tonemapping is fixed to Off and output to Linear. Depth and motion vectors are always enabled. Custom threshold/intensity have no effect in Game or Off mode.

### 9.2 Default Presets
**Expanded 250k preset:** built-in `hyg_v42_tycho2_250k.bin`, its metadata rotation, and the defaults above. RealSky 109k and expanded 400k remain bundled alternatives.

**Default generation recipe:** schema v1 / algorithm v1 with:

| Setting | Default | Range / rule |
|---|---:|---|
| `generation.algorithmVersion` | `1` | Fixed at 1 |
| `generation.seed` | `12345` | API `0–2147483647`; UI `0–99999` |
| `generation.count` | `50000` | API `1–500000`; UI `1000–100000` |
| `generation.heroCount` | `128` | `16–1024`, also `<= count/4` |
| `generation.minMagnitude` | `-1.0` | `-2.0–3.0` |
| `generation.maxMagnitude` | `10.0` | `5.0–12.0`; must exceed min by more than 1.17 |
| `generation.mainSequenceStrength` | `0.8` | `0.0–1.0` |
| `generation.redGiantFrequency` | `0.05` | `0.0–1.0` |
| `generation.colorSaturation` | `1.0` | `0.5–4.0` |
| `generation.magnitudeBias` | `0.25` | `0.02–0.5` |
| `generation.populationBias` | `0.0` | `-1.0–1.0` |
| `generation.clustering` | `0.6` | `0.0–1.0` |
| `generation.discFlatness` | `0.85` | `0.0–1.0` |
| `generation.discFalloff` | `3.0` | `0.5–10.0` |
| `generation.bandBoost` | `0.0` | `0.0–10.0` |
| `generation.bandSharpness` | `20.0` | `1.0–50.0` |
| `generation.bulgeIntensity` | `5.0` | `0.0–20.0` |
| `generation.bulgeWidth` | `0.5` | `0.01–1.57` |
| `generation.bulgeHeight` | `0.5` | `0.01–1.0` |
| `generation.bulgeSoftness` | `0.0` | `0.0–1.0` |
| `generation.bulgeNoiseScale` | `20.0` | `0.0–100.0` |
| `generation.bulgeNoiseStrength` | `0.0` | `0.0–1.0` |

---

## 10. Compatibility & Distribution

### 10.1 Hard Dependencies
| Dependency | Version | Purpose |
|---|---|---|
| Fallout 4 | OG 1.10.163 or AE 1.11.240 | Supported game runtime |
| F4SE | Matching 0.6.x for OG, 0.7.x for AE | Plugin loading/messaging |
| Address Library for F4SE Plugins | Database matching the running game | Native address resolution |
| D3D11 immediate context | Engine-owned | Rendering; deferred contexts unsupported |
| Default or user catalog | Valid STRC v4–v6 | Star data; failure activates vanilla fallback |
| TheStars source | Later stable full-commit pin | Catalog/render/generator code; build-time source dependency |
| CommonLibF4 AV | Candidate `e337150ac993daaa9d089fcddf7a6ce9a6bad42f`; final pin verified at bootstrap | Native interfaces/hooks |
| DMUI API headers | `acabd633c9d3b9c774247c635b6fe2a22f9807ea`, ABI 2.2 | Build-time raw C ABI; GPL notice/source compliance |
| Build tools | CMake 4.3+, vcpkg, MSVC or clang-cl | Reproducible builds |
| Build packages | AV fmt/spdlog; TheStars nlohmann/json 3.12.0 | Logging/JSON as applicable, with notices |

One DLL contains project-owned Query + Load + Version metadata with explicit OG/AE entries and no Preload. COFF exports and VersionData must be verified.

### 10.2 Soft Dependencies
| Dependency | Fallback Behavior |
|---|---|
| Dear Modding UI host serving a compatible ABI 2.x | Rendering and file-based configuration continue; custom UI is disabled |
| Community Shaders | Not a dependency. Establish CS-off behavior first, then test CS-on and document status |
| FSR/DLSS | Record behavior/limitations without blocking release |
| Expanded catalogs | Built-in RealSky remains available; links or optional packages decided pre-Nexus |

### 10.3 Known Conflicts
- Incorrect injection can double-bloom or double-tonemap stars. Game/Custom/Off placement is therefore explicit.
- Other renderer/shader mods can still interact at global D3D or post-processing stages even though the vanilla property is not replaced.
- Missing or incorrect motion vectors can cause TAA/upscaler smear or rejection; they are mandatory.
- Unsupported runtime/Address Library IDs can terminate the process at the AV pin; gate lookups by runtime and verify IDs first.
- AV's stock metadata template has OG+AE pitfalls; project-owned metadata is required.
- DMUI has no file picker; the in-DMUI browser is the supported path.

### 10.4 Environment Guidance
Install the matching F4SE and Address Library first, then the zip's `Data/` contents. DMUI is optional and may be installed independently. No ESP or plugin load-order rule applies. Use CS off for the baseline. Do not install expanded catalogs unless their attribution/noncommercial terms are accepted.

### 10.5 Update Path
Versions are `0.1.0` basic rendering, `0.2.0` settings UI, `0.3.0` generator UI, and `1.0.0` after OG/AE verification. Installation/update/removal does not change save games. Schema changes require documented migration/preservation and changelog entries. Unknown future files are preserved; known migrations create `.bak`.

---

## 11. Testing & Acceptance Criteria

| ID | Criterion | Verification Method |
|---|---|---|
| AC01 | DLL metadata and exports are correct for the claimed matrix | COFF exports plus VersionData inspection on OG/AE builds |
| AC02 | RealSky renders automatically with no vanilla double-draw | OG in-game test and matched capture |
| AC03 | Catalog orientation, color, flux, and PSF match the pinned reference | Reference image/math comparisons and catalog validation tests |
| AC04 | Skyline depth, interior/weather scheduling, and fade work | Outdoor/interior/weather tests and depth-state capture |
| AC05 | Current/previous motion vectors are correct | Capture motion target during camera/catalog rotation and compare convention |
| AC06 | Every modified D3D state is restored on success/failure | Debug-layer/state-delta tests, including early returns |
| AC07 | Game bloom is default; Custom/Off do not double-bloom | Matched captures before/after bloom extraction and tonemapping |
| AC08 | Missing/invalid catalog, unsupported runtime, and device failure use vanilla safely | Fault-injection and runtime checks |
| AC09 | Empty valid catalog renders zero stars without invoking fallback | Empty-catalog test |
| AC10 | Settings round-trip, debounce, and unknown-schema preservation work | File tests, restart, invalid/future-schema checks, `.bak` migration checks |
| AC11 | Missing/incompatible DMUI affects only custom UI | Launch without DMUI and with forced ABI mismatch |
| AC12 | All 21 generation fields plus algorithm metadata match TheStars behavior | Descriptor/cross-field/schema and deterministic parity tests |
| AC13 | Newest generation wins; cancellation/late results cannot replace active data | Worker timing/supersession tests |
| AC14 | Read-only, overwrite, delete, save-root, and Revert rules preserve data | UI workflow and filesystem tests |
| AC15 | Atomic STRC/settings/recipe writes and failures preserve last-valid data | Fault-injected write/restart tests |
| AC16 | OG and AE functionality are verified independently | Runtime/feature matrix; AE researched only after explicit tab handoff |
| AC17 | CS-off baseline is hardened; CS-on/upscaler status is documented | Compatibility captures and user guidance review |
| AC18 | Visual quality and HDR survival receive user artistic approval | Matched vanilla/Starry Skies captures and in-game review |
| AC19 | Informational profiling adds no unbounded hot-path allocation/I/O | Code audit, allocation/state tests, profiling-disabled comparison |
| AC20 | Package contents, source availability, and license/data notices are complete | Clean install and archive/source/license audit |
| AC21 | Writes are limited to confirmed settings/catalog paths | Filesystem audit during normal and failure workflows |

No numerical FPS/GPU target is required initially; timing is reported with hardware, resolution, catalog count, PSF, bloom, CS, and upscaler context.

---

## 12. Open Questions / Assumptions
- TheStars' exact integration pin will be selected after its active optimization work, then treated as immutable and regression-tested.
- Expanded 250k/400k catalogs are bundled in the release package.
- The Custom/Off second injection point after game bloom extraction requires capture/native verification before `0.2.0` implementation.
- Minimum Dear Modding UI host version is 0.2.5, based on runtime testing.
- Intermediate HDR readback failed on the current host; implementation verification may require another replay setup or an engine-side diagnostic readback.
- Numeric performance budgets will be chosen after representative in-game measurements.
- The user will perform final artistic evaluation. OG is always researched before AE, and every Ghidra tab switch requires an explicit request and identity check.

---

## 13. Revision History
| Date | Author | Change |
|---|---|---|
| 2026-12-26 | Agent/User | Initial complete specification after renderer investigation and phased approval |
