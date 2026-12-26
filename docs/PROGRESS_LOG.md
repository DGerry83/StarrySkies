# PROGRESS LOG

## 2026-12-26

- Initialized a new Git repository on `master`; subsequently created the private `DGerry83/StarrySkies` GitHub remote and pushed the initial research commit.
- Routed the request through FlyByWire V3 `Router.md` as `NewProject`. `ProjectBootstrap.md` redirected to `DesignSpecRefinement.md` because no design specification exists.
- Created the environment cache and design session under `.flybywire/`.
- Delegated independent, read-only source/asset inventories to secondary-model subagents and reviewed their evidence.
- Verified vanilla `Meshes/Sky/Stars.nif` from `Fallout4 - Meshes.ba2`: three blocks, one 410-vertex/768-triangle spherical `BSTriShape`, and one `BSSkyShaderProperty` using `SkyStars.dds` / `BSSM_SKY_STARS`.
- Found ten vanilla/DLC climate references to `Sky/Stars.nif` and documented the star-rotation game settings.
- Inventoried TheStars at commit `1993eafb5f930ba3b36c513d7a7cae8932992e40`, including STRC catalogs, Gaussian splats, EV/bloom/HDR controls, generator/persistence/tests, active optimization work, and data licenses.
- Opened and analyzed `D:/FalloutRenderDocDumps/ReflectedLightLogClamp/Fallout4_Reflected Light.rdc` through RenderDoc MCP.
- Confirmed the cloudy frame has no 2,304-index indexed star draw, so it cannot provide star cost or star-pixel history. A clear-night capture is required.
- Confirmed 4K `R11G11B10_FLOAT` scene color and mapped quarter-resolution threshold bloom (`0.2` threshold, 15-tap extraction and blur), scene-plus-bloom tonemapping, depth-dependent post processing, and color LUT stages.
- Recorded the initial integration direction: linear HDR into the game post chain with TheStars' own bloom/ACES/sRGB disabled for the first comparison.
- Reached the native-research boundary: OG Ghidra access must be requested before evaluating engine/property replacement further. No Ghidra operations were performed.
- Verification: research only; no build, runtime, or in-game tests apply. No binary originals were modified or extracted.
- Created and pushed the private `DGerry83/StarrySkies` GitHub remote, then recorded the remote in project documentation (`8acf117`).
- Analyzed `D:/FalloutRenderDocDumps/StarsVisible.rdc`: event 15746 is the sole 2,304-index star draw and sole user of the 2048² BC3 star texture.
- Verified star render state: `R11G11B10_FLOAT` scene color, `R16G16_FLOAT` motion vectors, `SRC_ALPHA + ONE` blending, `LESS_EQUAL` depth testing without writes, and back-face culling.
- Decoded the star shaders: texture × vertex color, capture-specific combined RGB scale `4.5`, source-alpha contribution, and current/previous motion-vector output.
- Used direct RenderDoc counter inspection to establish `CounterUnit.Seconds` and repeated star timings of 12.72, 9.84, 15.92, and 11.04 μs. The vanilla star draw is effectively free; shared post-processing is not reclaimed star budget.
- Confirmed intermediate float readback/coverage results are invalid on this host and documented that limitation instead of using them for HDR conclusions.
- Verified OG program identity with Ghidra MCP, then used read-only memory plus LLVM disassembly where Ghidra function bodies were missing/one byte.
- Traced OG climate/NIF scheduling and `BSSkyShaderProperty::GetRenderPasses`: sky type `5` selects technique `3` and reaches `BSSkyShader::SetupGeometry`.
- Selected a leading architecture for design review: keep vanilla `Stars.nif` as scheduler, replace only type-5 geometry dispatch with catalog splats at candidate `0x14287ede0`, and skip `BSStarrySkiesProperty` for the baseline.
- Added `RENDERER_EVIDENCE.md` and reproducible `inspect_clear_capture.py`; updated design decisions and handoff. No implementation or runtime hook was created.
- Completed DesignSpec Phase 1 with the user: OG 1.10.163 + AE 1.11.240 only, GPL-3.0, save-game-independent settings/catalog persistence, vanilla fallback, optional DMUI, full generator parity, measurement-first performance evaluation, and zero-configuration RealSky as the default experience.
- Deferred final default/expanded catalog and Tycho-2 packaging until just before Nexus release.
- Completed DesignSpec Phase 2: one C++23 OG+AE F4SE DLL with project-owned metadata, pinned TheStars source-tree integration, raw DMUI C ABI, STRC/JSON schemas, render-thread GPU ownership, background generation, opt-in diagnostics, and atomic last-valid persistence.
- Verified DMUI ABI 2.2 capabilities/lifecycle and the absence of a host file-picker; path-picker presentation is deferred to the detailed UI phase.
- Confirmed Community Shaders is not a dependency and remains an optional future compatibility target.
- Added `ARCHITECTURE_RESEARCH.md` with exact DMUI/AV pins, AV OG+AE metadata pitfalls, TheStars owner-thread/source-integration contracts, and compatibility boundaries.
- Completed DesignSpec Phase 3: automatic RealSky activation, explicit renderer/catalog/generator/UI states, FO4 sky rotation and fade preservation, edge/failure behavior, and deterministic newest-request-wins generation.
- Confirmed bloom ownership: Game mode renders before game bloom extraction; later Custom/Off modes inject after extraction and before tonemapping to avoid double bloom. The second hook site remains an implementation-time verification task.
- Confirmed empty valid catalogs intentionally render no stars, while missing/invalid catalogs and renderer/device failures restore vanilla stars.
- Completed DesignSpec Phase 4: DMUI-native category/pages, focused game-sky preview with resizable right controls, in-DMUI catalog browsing, generated preview/Revert/Save As, immediate settings, native semantic styling, accessible scaling/input, confirmations, and translation keys.
- Generator path selection is now settled on an in-DMUI browser; saves are restricted to the confirmed Documents catalog directory.
- Completed DesignSpec Phase 5 and added `CONTENT_INVENTORY.md` with exact shipping assets and all page/control/status/confirmation/error/diagnostic strings.
- Corrected the generator inventory to 20 editable fields plus `generation.algorithmVersion` based on `SettingDescriptor.cpp`, `recipe.schema.json`, and `default.recipe.json`; no placeholder assets ship.
