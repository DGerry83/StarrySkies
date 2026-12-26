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
