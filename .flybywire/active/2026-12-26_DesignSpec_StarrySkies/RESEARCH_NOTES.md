# Starry Skies — Phase 0 Research Notes

Date: 2026-12-26  
Workflow: FlyByWire V3 `DesignSpecRefinement.md`, Phase 0  
Status: Initial local, clear-night RenderDoc, and OG native research complete. See `RENDERER_EVIDENCE.md` for the integration recommendation and remaining runtime gates.

## 1. Evidence summary

- Vanilla `Sky/Stars.nif` is a textured, inward-facing spherical shell, not per-star geometry. Its single `BSTriShape` has 410 vertices and 768 triangles (2,304 indices), and its single `BSSkyShaderProperty` identifies `BSSM_SKY_STARS` and `textures/sky/SkyStars.dds`.
- Ten vanilla/DLC climate records reference `Sky/Stars.nif`. Retaining those references would preserve climate loading and provide a candidate lifecycle/scheduling anchor; the shell geometry itself does not represent catalog stars.
- The supplied cloudy RenderDoc capture contains no matching 2,304-index indexed star draw. It cannot establish the vanilla star GPU cost or a star-pixel history.
- That capture does establish a 3840×2160 `R11G11B10_FLOAT` scene-color pipeline, quarter-resolution thresholded bloom, and downstream tonemapping/color processing. A first integration comparison should inject linear HDR before those passes, with TheStars' own tonemapping, sRGB transform, and bloom disabled.
- A serialized native `BSStarrySkiesProperty` cannot yet be justified. OG engine analysis must establish NIF object creation/RTTI registration, `BSSkyShaderProperty::GetRenderPasses`, texture setup, sky visibility/fade, and render-thread lifecycle before choosing property replacement versus draw replacement.
- TheStars commit `1993eafb5f930ba3b36c513d7a7cae8932992e40` has the required catalog, Gaussian splat, exposure, bloom, HDR, procedural generation, persistence, and test building blocks. Its renderer is actively being optimized; Starry Skies should select a later explicit source pin rather than track a moving branch.

## 2. Vanilla star asset inventory

### Ground truth

- Game: `C:/Program Files (x86)/Steam/steamapps/common/Fallout 4/Fallout4.exe`, version 1.10.163.0 (OG).
- Mesh archive: `C:/Program Files (x86)/Steam/steamapps/common/Fallout 4/Data/Fallout4 - Meshes.ba2`.
- Entry: `Meshes/Sky/Stars.nif`; 14,959 bytes uncompressed.
- Decompressed NIF SHA-256: `807b86297e7b5965ec21512622fa1a9a64aacc24878c1a39f34f735660832515`.
- Texture: `Textures/Sky/SkyStars.DDS` in `Fallout4 - Textures2.ba2`; 2048×2048, 12 mips, BC3.
- Parser cross-check: local xEdit NIF/BA2 layouts in `C:/Users/Matt/source/repos/tes5edit/Core/wbDataFormatNif.pas` and `wbBSArchive.pas`; complete NIF byte consumption verified.

### NIF structure and geometry

| Item | Confirmed value |
|---|---|
| Blocks | `NiNode` `SkyrimStars`, `BSTriShape` `SkyrimStars:0`, `BSSkyShaderProperty` |
| Geometry | 410 vertices, 768 triangles, 2,304 u16 indices, no degenerate triangles |
| Vertex stride | 24 bytes |
| Attributes | half-float position and UV, normal, tangent, bitangent data, uniform white RGBA |
| Shape | Closed two-chart spherical shell, radius approximately 16; inward normals and winding |
| UVs | U `[-0.954590, 2.955078]`; V `[-1.955078, 1.955078]`; 24 duplicated seam positions |
| Skinning/instancing | None |
| Property texture | `textures/sky/SkyStars.dds` |
| Sky object type | `5` / `BSSM_SKY_STARS` |
| Shader flags | Flags 1 `0x80000000`; flags 2 `0x00000021` |
| Material file | None; no `Materials/Sky` material exists in the vanilla material archive |

Implication for design research: the NIF can remain a loading/lifecycle anchor, but direct Gaussian catalog rendering requires replacement geometry/draw submission. Applying new shader math to the existing 410-vertex sphere would still render a texture-mapped shell rather than catalog splats.

### Climate references

`Sky/Stars.nif` is referenced by these ten `CLMT` records in the pre-serialized vanilla trees at `C:/Users/Matt/source/repos/FO4-Extracted_Vanilla_Items`:

- `DefaultClimate` — `00015F:Fallout4.esm`
- `ClearClimate` — `1CFDB5:Fallout4.esm`
- `DefaultClimateBackup` — `1C245C:Fallout4.esm`
- `DiamondCityClimate` — `001170:Fallout4.esm`
- `DiamondCityPastelClimate` — `00116F:Fallout4.esm`
- `GoodneighborClimate` — `115C69:Fallout4.esm`
- `SanctuaryHillsWorldClimate` — `12A18D:Fallout4.esm`
- `DLC03FarHarborClimate` — `0074ED:DLCCoast.esm`
- `DLC03AcadiaClimate` — `045AB1:DLCCoast.esm`
- `DLC04DefaultClimate` — `00AB03:DLCNukaWorld.esm`

Relevant star rotation settings in `Fallout4.esm/GameSettings`:

- `fStarsRotateDays` = `1.0027`
- `fStarsRotateXAxis` = `-0.09`
- `fStarsRotateYAxis` = `0.35`
- `fStarsRotateZAxis` = `1`

### Runtime class evidence available without Ghidra

Community Shaders' CommonLibF4 header `extern/CommonLibF4/include/RE/B/BSSkyShaderProperty.h` describes a `0xB0`-byte class with:

- `kBlendColor` at `0x70` (alpha documented as object fade)
- three `NiTexture` pointers at `0x80`
- `fadeValue` at `0xA0`
- `starsIndex` at `0xA4`
- `isFirstTextureSpecial` at `0xA6`
- `skyObjectType` at `0xA8`

Local symbol data names `LoadBinary`, `SaveBinary`, `PostLinkObject`, `SetTexture`, `ForEachTexture`, `GetRenderPasses`, `CreateObject`, and `BSShaderData::SetupTexturesSkyShader`. These are leads for OG verification, not proof of call shapes or hook sites.

## 3. RenderDoc — supplied cloudy capture

Capture: `D:/FalloutRenderDocDumps/ReflectedLightLogClamp/Fallout4_Reflected Light.rdc`  
API: D3D11  
Resolution: 3840×2160  
Actions: 1,955 total; 1,789 draws; 431 textures; 1,213 buffers  
Capture mod configuration: not established; do not treat its timings or output as a clean-vanilla reference.

### Star-draw verdict

- `Stars.nif` contains 2,304 indices.
- No `DrawIndexed` action with 2,304 indices exists anywhere in this capture.
- The sky-region indexed draws include 3,450; 4,248; 6,144; 1,470; 3,822; and 3,840 indices, but not 2,304.
- Events 18050–18090 bind the same 512×512 BC3 texture and sky shader rather than the 2048×2048 star texture.
- Conclusion: the vanilla star draw is absent in this cloudy frame. A clear-night capture is required for A (star draw/pass cost) and star-specific B (pixel history/HDR survival).

### Render-target and post-processing evidence

| Event(s) | Input → output | Confirmed operation |
|---|---|---|
| 17974–18137 | Sky-related geometry → `ResourceId::107` | Scene/sky rendering into 3840×2160 `R11G11B10_FLOAT`; depth is `ResourceId::118` (`D24S8_TYPELESS`) |
| 18764 | `ResourceId::107` → `ResourceId::375` (960×540 R11G11B10) | Four-tap weighted downsample with Inf/NaN sanitization |
| 18777–18827 | 960×540 → 240×135 → 60×34 → 15×9 → 4×3 → 1×1 | Reduction chain ending at `ResourceId::399` |
| 18843 | `ResourceId::375` + 1×1 `ResourceId::399` → `ResourceId::159` (960×540) | Fifteen-tap threshold extraction; subtract threshold `0.2`, clamp at zero, multiply by `1.0`; alpha receives weighted luminance |
| 18857 | `ResourceId::159` → `ResourceId::163` (960×540) | Fifteen-tap weighted blur |
| 18878 | scene `107` + bloom `163` + `399` + `191` → `ResourceId::103` (full resolution R11G11B10) | Adds scene and bloom, applies exposure/depth-related terms and a rational tonemapping curve, then color adjustments |
| 18893–18918 | Full/quarter-resolution post resources | Additional post-processing; not needed for the first star-bloom conclusion and not fully classified |
| 18935 | `103` + `375` + depth `118` → `107` | Depth-dependent interpolation between full and reduced-resolution images |
| 18961 | `107` + four 3D LUTs → `103` | Log/exp gamma 2.2 conversion followed by color LUT blending |
| 18982 | Post resource → `ResourceId::35` | Full-resolution `R8G8B8A8_UNORM` output stage |

Additional observations:

- At event 18137, scene `107` RGB maxima are approximately `(0.0986, 0.1855, 0.3047)`, with no negative, Inf, or NaN values.
- At event 18857, blurred bloom `163` is all zero in this frame.
- Raw constant-buffer reads give threshold/scale `(0.2, 1.0)` at event 18843. The structured cbuffer helper returned zeros and was not used as evidence.
- The MCP pipeline helpers could not read blend/depth/rasterizer state because their RenderDoc Python API calls are incompatible with this capture/host. Clear-capture blend and depth state must be obtained through working RenderDoc views or corrected tooling.
- The timing tool reports real timing support, but no star timing exists in this capture. No performance-budget number is inferred.

### Integration consequences to test

1. Render catalog stars into the game's linear HDR scene target before event-equivalent bloom extraction and tonemapping.
2. For the baseline comparison, set TheStars `ToneMapping::Off`, `OutputTransform::Linear`, and bloom intensity zero. Otherwise its composite would apply a second bloom/tonemap/gamma pipeline.
3. Preserve destination alpha and validate the actual game blend/depth state in the clear capture.
4. Compare star pixels immediately after the star draw, after threshold/blur, after tonemapping, and after final color LUTs. HDR survival must be measured at those points rather than assumed from KSP/TheStars behavior.
5. The frame does not answer atmospheric extinction, daytime visibility, weather fade, or the desired division between engine fade and physical extinction.

## 4. TheStars source snapshot

Repository: `https://github.com/DGerry83/TheStars`  
Snapshot: 2026-12-26T07:53:42-05:00  
Default branch: `main`  
Commit: `1993eafb5f930ba3b36c513d7a7cae8932992e40`  
Local checkout: `C:/Users/Matt/source/repos/TheStars`, clean tracked tree and even with remote at inspection time  
Code license: MIT

### Reusable capabilities confirmed

- STRC binary catalogs: read v4/v5/v6, write v6; 256-byte header and 48-byte records.
- Bundled real and expanded catalogs; HYG CSV conversion and validation tools.
- Gaussian splats: six vertices per star, additive blending, structured-buffer catalog upload, normalized 2D Gaussian PSF.
- Exposure: `exp2(Exposure)`, default `3.0`, canonical range `-2..8`.
- Internal HDR and soft-bloom intermediates: `R11G11B10_FLOAT`.
- Classic and SoftHdr bloom; SoftHdr prefilter/blur/composite with zero-intensity fast path.
- Optional ACES and sRGB output; both can be disabled for linear HDR integration.
- Procedural generation, deterministic recipes, JSON recipe/session persistence, atomic saves, and extensive native/Python tests.
- TheStars itself has no physical atmospheric extinction or time-of-day model; its extinction/dimming controls are flat manual preview multipliers.

### Active development boundary

At the snapshot, production code still draws six vertices per star. Four-vertex strip, hot-shader validation reduction, packed GPU records, and GPU visibility compaction are active or proposed optimization work, not committed capabilities to assume. Delay source selection until the user's current optimization work settles, then pin a full commit and run Starry Skies integration tests on that exact pin.

### Data licensing constraints

- TheStars code is MIT.
- HYG-derived catalog data carries CC BY-SA 4.0 attribution/share-alike terms.
- Expanded Tycho-2 rows carry CC BY-NC 3.0 IGO noncommercial terms; expanded catalogs also carry HYG terms.
- Purely procedural catalogs are identified by TheStars as original works when generated without HYG input.
- The default Starry Skies catalog and release package need an explicit data-license decision. Code licensing alone does not clear catalog redistribution.

## 5. Native plugin and UI research

### F4SE / CommonLib

Project guidance selects LucaDotGit/CommonLibF4 AV for one DLL supporting OG/NG/AE, with OG 1.10.163 as the primary development target and AE resolved afterward. Required implementation-time controls include a full commit pin, explicit runtime metadata, Query + Load + Version exports, Address Library verification, license notices, and a runtime/feature test matrix.

The AV reference requires CMake ≥4.3 and C++23; TheStars currently uses CMake ≥3.28 and C++20. The eventual superbuild must reconcile these explicitly and pin all dependencies. No build skeleton is created during design research.

### Dear Modding UI

Local reviewed precedent `FO4_TrueAim` uses DearModdingUI-API's raw C ABI, resolves `DMUI_GetAPI` at runtime, negotiates the ABI, and defers UI initialization to F4SE `PostPostLoad`. Its vendored API headers are GPL-3.0 and its project license reflects that choice. Starry Skies must review the exact DMUI API pin and licensing before selecting the project license and packaging source/headers.

TheStars' standalone Dear ImGui generator UI is a separate desktop presentation layer. The requested in-game UI is Dear Modding UI; generator/application logic can be reused without adopting the standalone Win32/ImGui frontend.

## 6. Compatibility and validation constraints

- Primary development and initial validation: Community Shaders off.
- Later compatibility validation: Community Shaders on; prefer conflict avoidance and minimal interop only if direct evidence requires it.
- Upscaling (FSR/DLSS): record status and advise users; compatibility work is not a release blocker by requirement.
- Baseline captures should identify resolution, game/F4SE versions, weather, time, ENB/CS/upscaler state, and relevant shader/post mods.
- Human artistic review is an acceptance gate in addition to RenderDoc evidence.
- Follow-up captures must compare vanilla stars and Starry Skies at the same viewpoint/time/weather/settings.

## 7. Gaps and required next evidence

1. **Clear-night capture resolved:** `D:/FalloutRenderDocDumps/StarsVisible.rdc` identifies event 15746, its state, render targets, shaders, downstream passes, and an approximately 10–16 μs vanilla-star GPU cost. Intermediate pixel readback is invalid on this host; see `RENDERER_EVIDENCE.md`.
2. **OG initial native analysis resolved:** OG identity was verified and the type-5 render path was traced through `GetRenderPasses`, `BSSkyShader::SetupGeometry`, and geometry-dispatch candidate `0x14287ede0`. Exact hook/thread/runtime verification remains an implementation gate.
3. Native questions: star object lifetime, visibility/fade and rotation, exact star draw scheduling, render-pass selection, property vtable/stream registration, safest suppression point, and render-thread state ownership.
4. Clear-capture questions: exact star event(s), blend/depth state, render targets, real GPU cost, texture bindings, HDR values and downstream pixel history.
5. Product decisions deferred to design phases: default catalog/data-license package, project license, settings ranges/defaults exposed in DMUI, persistence locations/migration, UI layout/strings, release version scheme, and generator scope details.
6. Git remote: resolved as private `https://github.com/DGerry83/StarrySkies`; `master` tracks `origin/master`, and completed chunks are committed and pushed.
