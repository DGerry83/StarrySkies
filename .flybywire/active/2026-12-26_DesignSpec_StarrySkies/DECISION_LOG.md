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

## Research-direction decisions (not implementation approval)

| ID | Current direction | Evidence and remaining gate |
|---|---|---|
| D100 | Treat the vanilla NIF as a possible loading/scheduling anchor, not as reusable catalog-splat geometry. | Its 410-vertex/768-triangle sphere only maps a texture. Native lifecycle and draw scheduling remain to be verified. |
| D101 | Lead with vanilla star-draw suppression plus an instanced catalog draw in the appropriate sky/HDR interval. | Matches TheStars' existing instanced renderer and avoids forcing catalog data into a sphere. Must be validated against OG engine and clear-capture evidence. |
| D102 | Do not serialize a custom `BSStarrySkiesProperty` until native object creation/RTTI/stream behavior is understood. | Unknown engine registration and virtual behavior make a serialized subclass high-risk. A runtime-only property remains an alternative if it buys useful engine integration. |
| D103 | Baseline output should be linear HDR with TheStars ACES/sRGB and internal bloom disabled. | The game already threshold-extracts, blurs, adds bloom, tonemaps, and applies color LUTs downstream. A/B captures will decide later optional internal-bloom behavior. |
| D104 | First integration should preserve engine star visibility/fade behavior before adding any new extinction model. | Runtime fade fields exist; physical atmospheric behavior is not yet established. TheStars only has manual flat preview attenuation. |
| D105 | Do not adopt TheStars' desktop ImGui frontend for the in-game UI. | The requested UI framework is DMUI; reusable generator/application logic is independent of that frontend. |

## Alternatives still open

1. **Reuse vanilla NIF and property, replace only shader behavior:** useful for scheduling but insufficient by itself for per-star geometry. Evaluate whether a hook can substitute vertex/index/instance data safely.
2. **Runtime `BSStarrySkiesProperty` attached after NIF load:** may isolate third-party `BSSkyShaderProperty` patches while retaining engine sky handling. Requires vtable, cloning, destruction, texture setup, pass-selection, and lifetime evidence.
3. **Serialized custom property in a replacement NIF:** requires engine NiRTTI/object-creation registration and stream compatibility; currently least supported by evidence.
4. **Property-independent renderer hook:** suppress the vanilla star draw and render directly into the identified HDR target. Potentially smallest isolation boundary; exact hook and state restoration remain native research tasks.
5. **Bloom ownership:** game-only bloom for baseline; TheStars-only or hybrid bloom only after matched A/B captures and artistic review.
6. **Visibility/extinction ownership:** engine fade/weather first; optional angular/atmospheric model later if captures and in-game review justify it.

No implementation, hook site, property layout, or runtime support claim is approved by this log.
