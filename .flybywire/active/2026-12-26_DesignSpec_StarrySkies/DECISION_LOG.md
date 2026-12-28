# Starry Skies — Decision Log

## Confirmed scope and process decisions

| ID | Decision | Source / rationale |
|---|---|---|
| D001 | Target OG Fallout 4 1.10.163 first; resolve AE afterward. Request the executable/tab before every Ghidra context or switch. | User requirement. |
| D002 | Investigate vanilla NIF/property and at least one outdoor RenderDoc frame before renderer implementation. | User requirement; prevents choosing an integration strategy without pipeline evidence. |
| D003 | Priority order: catalog loading/basic rendering, then Dear Modding UI rendering settings, then full catalog generator UI. | User requirement. |
| D004 | Develop and harden with Community Shaders off; test CS on later. Upscaling status is documented but does not block release. | User requirement. |
| D005 | Use TheStars as the engine/library source, but select an explicit stable pin after its active performance work rather than assume a moving HEAD. | User note plus verified active optimization session. |
| D006 | Use Dear Modding UI for in-game settings and generator presentation. | User requirement. |
| D007 | Initialize Git immediately and commit/push after each completed chunk. Secondary-model subagents handle independent, verifiable research inventories. | User requirement; local Git initialized and private `DGerry83/StarrySkies` remote configured. |
| D008 | Release runtime matrix is OG 1.10.163 and AE 1.11.240 only; NG is unsupported. | Phase 1 user confirmation. |
| D009 | Project license is GPL-3.0, with TheStars and applicable data notices. | Phase 1 user confirmation; DMUI API licensing reviewed. |
| D010 | Store settings and user catalogs outside save games in the confirmed F4SE/StarrySkies Documents paths. | Phase 1 user confirmation; supports safe installation/update/removal without save-data edits. |
| D011 | Fall back to vanilla stars on renderer/plugin/catalog initialization failure. Missing DMUI disables only custom UI. | Phase 1 user confirmation. |
| D012 | Target full current TheStars generator parity, including all 21 editable generation fields plus `generation.algorithmVersion`, deterministic recipes, worker cancellation, read-only protection, STRC and JSON recipes. | Phase 1 user confirmation; count corrected against canonical source in Phase 5. |
| D013 | Early performance measurements are informational; establish numeric targets after in-game evidence. | Phase 1 user confirmation. |
| D014 | Defer final default/expanded catalog packaging and Tycho-2 inclusion until just before Nexus release. | Phase 1 user confirmation; noncommercial distribution is acceptable in principle. |
| D015 | RealSky must work with zero configuration; advanced controls and generator are optional. | Phase 1 user confirmation. |
| D016 | Build one C++23 F4SE DLL with AV, NG disabled, project-owned OG+AE Query/Load/Version metadata, and no Preload. | Phase 2 user confirmation; upstream metadata pitfalls documented in `ARCHITECTURE_RESEARCH.md`. |
| D017 | Use raw DMUI C ABI 2.x without host-DLL linking or ImGui compilation; register at `PostPostLoad`. Path-picker presentation is deferred to the UI phase. | Phase 2 user confirmation. |
| D018 | Use STRC v4–v6 read/v6 write and versioned JSON settings/recipes. Retain vanilla NIF; no baseline ESP/custom property. | Phase 2 user confirmation. |
| D019 | F4SE, Address Library, and a valid catalog are runtime requirements. DMUI is optional. Community Shaders is not a dependency, only a later compatibility target. | Phase 2 user confirmation. |
| D020 | Validate catalogs off the render thread and perform GPU upload/render resource operations only on the render thread. | Phase 2 user confirmation and TheStars owner-thread contract. |
| D021 | Use type-5 native render-pass replacement with on-demand settings and background generation; no Papyrus frame loop. OG `0x14287ede0` remains subject to verification, with filtered D3D11 fallback. | Phase 2 user confirmation. |
| D022 | Make detailed GPU diagnostics opt-in; early metrics are informational. | Phase 2 user confirmation. |
| D023 | Use atomic versioned persistence and preserve last-valid settings/catalogs on invalid input. Device/renderer failure restores vanilla stars without a second device. | Phase 2 user confirmation. |
| D024 | Initialize RealSky automatically and replace geometry only when the engine schedules the vanilla star pass. | Phase 3 user confirmation. |
| D025 | Use explicit renderer/catalog/generator/DMUI state machines; device loss enters vanilla fallback. | Phase 3 user confirmation. |
| D026 | Apply catalog rotation followed by FO4 sky transform; preserve current/previous transforms and engine `kBlendColor` fade. No initial physical extinction model. | Phase 3 user confirmation. |
| D027 | Default to Game bloom. Custom/Off settings use a second injection after game bloom extraction and before tonemapping; Custom uses linear TheStars bloom without double bloom. | Phase 3 user confirmation; second hook site remains an implementation-time capture verification task. |
| D028 | Empty valid catalogs intentionally render no stars; missing/invalid catalogs invoke vanilla fallback. Preserve the previous ready catalog during loads and save failures. | Phase 3 user confirmation. |
| D029 | Unsupported runtimes never install hooks. Errors go to the Starry Skies log and DMUI diagnostics when available. | Phase 3 user confirmation. |
| D030 | Rendering has no per-frame randomness; generation is seeded/deterministic with newest-request-wins cancellation/publication. | Phase 3 user confirmation. |
| D031 | Expose `Rendering`, `Catalogs`, `Generator`, and `Diagnostics` in a DMUI category with no default custom hotkey. | Phase 4 user confirmation. |
| D032 | Use host modal pages and a focused game-sky preview with a 420 px right panel (320–520 resizable), 24 px margins/status, and in-DMUI catalog browsing. | Phase 4 user confirmation. |
| D033 | Generated results preview automatically; Revert restores the previous catalog and Save As writes the new one. Save only under the Documents catalog directory. | Phase 4 user confirmation. |
| D034 | Use native DMUI palette/typography/navigation and semantic status roles, with 32 px rows, 8 px spacing, 4 px rounding, and 1 px borders. No independent ImGui windows or custom SWF. | Phase 4 user confirmation. |
| D035 | Apply rendering changes immediately and generation progress once per UI frame; no custom animation or audio/haptics. | Phase 4 user confirmation. |
| D036 | Require confirmation for overwrite, unlock, delete, and reset-to-defaults; preserve active data on cancel/failure. | Phase 4 user confirmation. |
| D037 | Support DMUI input methods and 100/125/150/200% scaling, wrapped/scrolling content, and text/icon status rather than color alone. | Phase 4 user confirmation. |
| D038 | Ship English initially with DMUI translation keys for every user-facing string and longer-language tolerance. | Phase 4 user confirmation. |
| D039 | Ship the native DLL, RealSky, schemas, English translations, embedded shaders, notices, and documentation; no new NIF/texture/icon/font/sound/SWF/script/ESP. | Phase 5 user confirmation. |
| D040 | Use pinned TheStars code/catalog and adapted shaders with required attribution; expanded catalog packaging remains deferred. | Phase 5 user confirmation. |
| D041 | Ship no placeholder assets; development uses the deterministic default recipe and failures use vanilla stars. | Phase 5 user confirmation. |
| D042 | Use `CONTENT_INVENTORY.md` for all user-facing strings, including 21 editable generation fields plus `generation.algorithmVersion`. | Phase 5 user confirmation. |
| D043 | Use concise technical language with accurate bloom/extinction tooltips and no lore/alarmist wording. | Phase 5 user confirmation. |
| D044 | Use the exact rendering/UI/diagnostic defaults and ranges in `CONFIGURATION_SPEC.md`; depth and motion vectors remain mandatory. | Phase 6 user confirmation. |
| D045 | Persist settings/current recipe in `settings.json`, rotation in STRC, and sidecars as `<CatalogName>.recipe.json`; use atomic 500 ms-debounced writes and shutdown flush. | Phase 6 user confirmation. |
| D046 | Preserve unknown future schemas without overwriting; known migrations create `.bak`; invalid input preserves last-valid state. | Phase 6 user confirmation. |
| D047 | Distribute a versioned `Data/`-root zip with required docs/notices/source location and no diagnostic artifacts. Expanded catalogs remain a pre-Nexus decision. | Phase 6 user confirmation. |
| D048 | Maintain OG/AE, CS, and upscaler status matrices without requiring CS or blocking release on upscalers. | Phase 6 user confirmation. |
| D049 | Use milestones `0.1.0` rendering, `0.2.0` settings, `0.3.0` generator, and `1.0.0` after OG/AE verification. | Phase 6 user confirmation. |
| D050 | Ship installation/settings/generator/compatibility/troubleshooting/build/changelog documentation with in-UI help. | Phase 6 user confirmation. |
| D051 | Use only plugin, state machine, repository, pipeline, and MVP patterns with demonstrated needs. | Phase 7 user confirmation; details in `ARCHITECTURE_JUSTIFICATION.md`. |
| D052 | Assign domain logic to Core, use cases/interfaces to Application, and engine/UI/rendering/persistence to Infrastructure. | Phase 7 user confirmation. |
| D053 | Enforce Core ← Application ← Infrastructure dependencies and `Composition.cpp` as sole concrete construction root. | Phase 7 user confirmation. |
| D054 | Prevent renderer god classes, service locators, callback-heavy flow, magic values, leaky engine/UI abstractions, and premature optimization. | Phase 7 user confirmation. |
| D055 | Return to `ProjectBootstrap.md` after design-spec synthesis and approval. | Phase 7 user confirmation. |
| D056 | `DESIGN_SPEC.md` is approved and is the authoritative input to ProjectBootstrap. | User approval on 2026-12-26. |
| D057 | Bundle RealSky 109k and expanded 250k/400k catalogs with all required HYG, Tycho-2, and dependency notices. | User release-packaging approval on 2026-12-28. |
| D058 | Set the fresh default catalog to expanded 250k, exposure to 5.0 EV, Legacy sigma to 0.5 px, and bloom to SmoothQuarter; existing saved settings retain precedence. | User release-default approval on 2026-12-28. |
| D059 | Require Dear Modding UI 0.2.5 or newer for the optional UI. | User runtime-tested minimum on 2026-12-28. |
| D060 | Prepare the 1.0.0 release with the upscaling limitation documented and post-upscale drawing deferred to separate investigation. | User compatibility decision on 2026-12-28. |
| D061 | Package the release as exactly one top-level `StarrySkies/` folder, matching the verified NaNBuster/MO2 deployment convention, and replace the published 1.0.0 asset. | User packaging correction on 2026-12-28. |

## Research-direction decisions (not implementation approval)

| ID | Current direction | Evidence and remaining gate |
|---|---|---|
| D100 | Reuse the vanilla NIF as the loading/scheduling anchor, not as catalog-splat geometry. | OG climate code loads it; type-5 scheduling explains clear/cloudy draw presence. Its sphere cannot represent independent stars. |
| D101 | Lead with type-5 star-pass suppression and instanced catalog rendering at OG geometry-dispatch candidate `0x14287ede0`. | The site receives the complete render pass between sky shader setup and cleanup. Hook bytes/thread/state remain implementation gates. |
| D102 | Do not implement `BSStarrySkiesProperty` in the baseline. | A runtime subclass is plausible but cannot replace the sphere by itself, requires another draw hook, and adds ownership/stream/clone/compatibility surface without a demonstrated benefit. |
| D103 | Baseline output should be linear HDR with TheStars ACES/sRGB and internal bloom disabled, with skyline depth testing and motion vectors from the first renderable milestone. | The game threshold-extracts, blurs, adds bloom, tonemaps, and applies LUTs. Vanilla uses `SRC_ALPHA + ONE`, `LESS_EQUAL` without depth writes, and an `R16G16_FLOAT` motion target. |
| D104 | First integration should preserve engine star visibility/fade behavior before adding any new extinction model. | OG scheduling and `kBlendColor` handling are verified; TheStars only has manual flat preview attenuation. |
| D105 | Do not adopt TheStars' desktop ImGui frontend for the in-game UI. | The requested UI framework is DMUI; reusable generator/application logic is independent of that frontend. |

## Alternatives still open

1. **Reuse vanilla NIF and property, replace only shader behavior:** useful for scheduling but insufficient by itself for per-star geometry. Evaluate whether a hook can substitute vertex/index/instance data safely.
2. **Runtime `BSStarrySkiesProperty` attached after NIF load:** may isolate third-party `BSSkyShaderProperty` patches while retaining engine sky handling. Requires vtable, cloning, destruction, texture setup, pass-selection, and lifetime evidence.
3. **Serialized custom property in a replacement NIF:** requires engine NiRTTI/object-creation registration and stream compatibility; currently least supported by evidence.
4. **Property-independent renderer hook:** suppress the vanilla star draw and render directly into the identified HDR target. Potentially smallest isolation boundary; exact hook and state restoration remain native research tasks.
5. **Bloom ownership:** game-only bloom for baseline; TheStars-only or hybrid bloom only after matched A/B captures and artistic review.
6. **Visibility/extinction ownership:** engine fade/weather first; optional angular/atmospheric model later if captures and in-game review justify it.

No implementation, hook site, property layout, or runtime support claim is approved by this log.
