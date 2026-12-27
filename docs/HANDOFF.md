# HANDOFF — Starry Skies

## Current state (2026-12-27)

- G1–G6 are complete. RealSky renders 109,400 catalog stars in OG with skyline depth, motion vectors, no vanilla double-draw, and confirmed silent vanilla fallback when the catalog is renamed.
- G7 runtime review is resolved by C24A: the Rendering page now contains only exposure, size mode, Angular/Legacy PSF sigma, and Reset to Defaults. Custom bloom, its second injection hook, UI scale, extinction, dimming, and detailed GPU controls are removed. Legacy Custom/Off settings migrate to Game with the normal 500 ms save worker. Commit `13df736`; 23/23 tests passed.
- C25 background generation is integrated and pushed as `2c482fc`: pinned TheStars deterministic generator, exact recipe/catalog conversion, one persistent cooperative worker, newest-request-wins queue, and owner-thread completion pump. Full suite passed 25/25.
- C26 shared workflows are integrated and pushed as `78a5509`: all 21 generation fields, background catalog load/save/enumerate/delete, automatic preview/revert, rotation, recipe sidecars, root/protection policy, shared CatalogBrowserPresenter facade, and recipe/active-path persistence. Full suite passed **27/27 in 8.79 s**.
- C27 DMUI Catalogs view and C28 full Generator view/preview handoff are being implemented against the committed presenter API. No generator runtime deployment has been staged yet.

## Next implementation steps

1. Integrate C27/C28 views and bridge actions/overlay into `Composition`, with one `PostPostLoad(pages, actions)` registration.
2. Register the Documents `StarrySkies/Catalogs` root as `FileRootKind::UserCatalog` in filesystem, atomic writer, and CatalogSaver; retain the game catalog root as read-only BuiltIn.
3. Consume CatalogPreviewHandoff Show/Revert requests on the engine render thread, updating both RenderSession and the active published catalog. Pump GeneratorPresenter on that thread; never call it from generation/catalog workers.
4. Load a valid persisted ActiveCatalogPath at startup, otherwise RealSky. Preserve vanilla fallback until a valid catalog is available.
5. Run full build/CTest and generator parity/persistence gates, deploy to `dist/StarrySkies-DEV`, verify the deployed DLL, commit/push, and stop for OG runtime testing.

## Runtime support and constraints

- OG 1.10.163 is the only feature-verified runtime. AE 1.11.240 remains metadata-only; NG unsupported. Community Shaders stays off during baseline testing.
- Strict Core ← Application ← Infrastructure; `src/Composition.cpp` is the only production concrete-infrastructure construction site. DMUI callback storage remains alive through process exit.
- User catalog writes go only to `Documents/My Games/Fallout4/F4SE/StarrySkies/Catalogs`. Generated `.bin` files receive a `<stem>.recipe.json` sidecar. Protected/built-in files cannot be overwritten or deleted.
- TheStars `1993eafb5f930ba3b36c513d7a7cae8932992e40`; CommonLibF4 AV `e337150ac993daaa9d089fcddf7a6ce9a6bad42f`; DMUI API `acabd633c9d3b9c774247c635b6fe2a22f9807ea`, ABI 2.2.
- Commit and push every verified chunk to private `DGerry83/StarrySkies`. Snapshot deployable milestones into the next `VersionBackup/v<N>` (v1 is the first).
