# Starry Skies — Question Log

## Original design ask (verbatim)

> This is a brand new project for a Fallout 4 mod called Starry Skies. The mod will be adapted from The Stars ( https://github.com/DGerry83/TheStars - my own project), a star rendering engine/library that renders the sky in real time from a catalog as a set of gaussian splats(simple gaussian psf) instead of from a texture. The purpose here is to provide a complete replacement of the vanilla star dome. In order of priority we want the basic rendering and catalog loading, and then we want a UI(using Dear Modding UI) that allows players to customize the rendering options(EV, bloom amount etc), and then we want the full generator UI that allows players to author and save brand new star catalogs from scratch.
>
> The project needs to start out with investigating the vanilla Stars.nif and BSSkyShaderProperty - we need to know if we can and should re-use the exiting nif and apply our shader math or replace the stars.nif entirely. We also need to evaluate if we can completely replace BSSkyShaderProperty instead of re-writing it IE replace it with BSStarrySkiesProperty so that any mod modifying BSSkyShaderProperty can't interfere with us. For this we can use a combination of examining the base game files(the nif and any textures or shader code), RE against the executable where necessary, and renderdoc captures detailing the exact pipeline in action.
>
> For implementing this in fallout 4, we should be especially careful about any potenial existing bloom that might be applied to the stars, or via HDR lighting in the dedicated lighting passes. Before doing anything we should examine at least one dedicated outdoor RenderDoc capture with the sky and some skyline objects and the horizon visible. We need to A) inventory the passes required to draw the existing stars, and how much it costs. and B) what passes directly impact the stars IE any HDR bloom lighting passes or blur passes.
>
> (A) will tell us what kind of budget the vanilla game used on the stars, so that if we can effectively turn the vanilla stars and their shader off and save that much time then our budget for the new stars has at least that much time before we start impacting performance beyond vanilla. We need to know what RT's we're dealing with, what bit depth the pipeline is operating at, etc.
>
> (B) will tell us if we need to adjust our own bloom passes, if we need or should adjust/alter our tonemapping pass, or consider anything extra like atmospheric extinction, whether the stars should be visible at a given time of day or if we should rely on extinction cutting out the stars at noon, whether the HDR values from the stars can survive through downstream passes the way they do in KSP and what effect this has(whether that's true or not) on the overall rendering results.
>
> Some aspects both of these will need to be validated in-game by my eyes just artistically based on how it looks, and we will want follow-up renderdoc captures to compare and see exactly what the renderer is doing with the star pass.
>
> When Ghidra is needed for doing RE, you must stop and request access to the MCP. You will need to specify which EXE you want(OG or AE, with OG being the primary dev target and AE being resolved after), and if you want to switch from one to the other you will again need to stop at ask for the tab in Ghidra to be swapped.
>
> During development we need to consider Community Shaders (https://github.com/northaxosky/fallout4-community-shaders) - mainly we should prefer not to conflict with it if at all possible, and we should test running alongside it but not as a primary goal(should test with CS off until that regime is well hardened). The stars may not work well with upscaling(FSR or DLSS). This isn't something that should block release or that we necessarily need to "fix", merely we need to be aware of the status re: integrating with Community Shaders so we can advise users on it. Note: I can talk to the Community Shaders devs directly, and they've already accepted two PR's from me - so we can possibly get some interop/compatibility patches, but I would prefer to keep that as a last resort and only if we can keep it very simply.
>
> As a final note, TheStars is still under active development - currently performance optimizations. It is unlikely we will need to start pulling code from it before that work is finished, but you should be aware that the repo will be getting commits while you work.

## Additional capture input (verbatim)

> "D:\FalloutRenderDocDumps\ReflectedLightLogClamp\Fallout4_Reflected Light.rdc" <---that will hopefully suffice, it has a good amount of sky visible but it's also completely occluded by clouds. If you need a clear view, I will have to create it and you'll have to pause and wait until I'm done.

Result: analyzed. The frame lacks the vanilla star draw, so a clear-night capture is required.

## Phase 1 — Intent and scope answers already supplied

1. **Identity:** Starry Skies, a Fallout 4 mod for players who want a real-time catalog-driven replacement for the vanilla star dome. Audience detail beyond mod users is not yet specified.
2. **Core intent:** Render stars from catalog data as Gaussian PSF splats; later let players tune rendering and author/save original catalogs in-game.
3. **Success criteria:** Complete vanilla star-dome replacement; measured pass/cost/HDR behavior; in-game artistic approval; matched follow-up captures; later functional settings and generator UIs. Numeric release/performance criteria remain to be refined.
4. **Scope:** Vanilla star replacement, catalog loading/rendering, DMUI rendering settings, then full in-game generator and catalog saving. Native integration and OG/AE research are in scope.
5. **MVP:** Basic catalog loading and rendering first. Settings UI second. Generator UI third.
6. **Platform:** Windows Fallout 4, native rendering integration implied by D3D11/TheStars/F4SE context; OG 1.10.163 primary and AE afterward. NG support is not claimed by the user request.
7. **Compatibility:** Avoid CS conflicts where practical; baseline with CS off and test CS on later. Document FSR/DLSS status without making it a release blocker. Minimal CS interop is a last resort.
8. **Persistence:** Authored catalogs must be saved. Exact rendering-settings persistence, paths, save-game behavior, and migration rules are pending.

## Open input needed before further technical architecture

- Clear-night capture resolved with `D:/FalloutRenderDocDumps/StarsVisible.rdc`; direct star and post-pass evidence is in `RENDERER_EVIDENCE.md`.
- OG analysis resolved with the user's unpacked OG tab and MCP. Initial native scheduling/property/render-dispatch findings are in `RENDERER_EVIDENCE.md`.
- Git remote resolved: private `https://github.com/DGerry83/StarrySkies`, with per-chunk pushes to `origin/master`.

## Phase 1 — User resolutions (2026-12-26)

1. **Catalog packaging:** Shipping noncommercial Tycho-2 catalogs is acceptable in principle because releases are noncommercial. Alternatives are linking users to TheStars downloads or shipping the Nexus package with only original HYG attribution. Final packaging decision is deferred until just before Nexus release.
2. **Performance:** No target at this stage. Early measurements are informative; choose budgets after seeing the implementation in-game.
3. **Runtime matrix:** OG 1.10.163 and AE 1.11.240 only. NG is explicitly unsupported.
4. **License:** GPL-3.0 confirmed for the project, with TheStars and applicable data notices.
5. **Persistence:** Confirmed `Documents/My Games/Fallout4/F4SE/StarrySkies/settings.json` and `.../Catalogs/` for user catalogs and recipe sidecars. No save-game data changes.
6. **Failure behavior:** Vanilla-star fallback on plugin/renderer/catalog initialization failure. Missing DMUI disables only the custom UI; file-based rendering continues.
7. **Generator:** Full TheStars generator parity: 20 editable generation fields plus `generation.algorithmVersion`, deterministic recipes, background generation/cancellation, read-only protection, STRC and JSON recipe saving. Count corrected against canonical source in Phase 5.
8. **Audience:** RealSky works well with zero configuration. Advanced settings and generator are optional; no additional audience/accessibility requirements.

## Phase 2 — User resolutions (2026-12-26)

9. **Implementation:** Confirmed one C++23 F4SE DLL with AV, NG disabled, pinned TheStars source-tree integration, project-owned OG+AE metadata, and no Preload.
10. **UI:** Raw DMUI C ABI confirmed. Generator path-picker presentation (in-DMUI browser versus OS adapter) is deferred to the detailed UI phase.
11. **Data/records:** Confirmed STRC v4–v6 read/v6 write, versioned JSON settings/recipes, vanilla NIF retention, and no baseline ESP/custom property.
12. **Dependencies:** Confirmed F4SE/Address Library/catalog requirements and build dependencies. Community Shaders is not a dependency; optional future compatibility/interoperability is desired.
13. **Data flow:** Confirmed installed default catalog, Documents user catalogs, off-render-thread validation, and render-thread GPU uploads.
14. **Execution:** Confirmed type-5 native render hook, on-demand settings, background generation/cancellation, and no Papyrus loop. OG dispatch candidate subject to verification, with filtered D3D11 fallback.
15. **Instrumentation:** Confirmed informational timing/count/overdraw diagnostics with opt-in detailed GPU profiling.
16. **Persistence/failure:** Confirmed atomic versioned writes, last-valid settings/catalog preservation, and vanilla fallback on device/renderer failure.

## Phase 3 — User resolutions (2026-12-26)

17. **Activation:** Automatic F4SE/RealSky initialization; replace geometry only when the engine schedules the vanilla star pass.
18. **States:** Renderer `Initializing/Active/VanillaFallback/UnsupportedRuntime`; catalog `Loading/Ready/Failed`; generator `Idle/Generating/Cancelling/Saving/Error`; independent DMUI `Unavailable/Registering/Ready`.
19. **Entities:** Confirmed separation of catalog/storage/settings/camera transforms/render interception/GPU rendering/generation/persistence from UI.
20. **Calculations:** Apply catalog rotation then FO4 sky transform; preserve current/previous transforms and engine fade; no initial physical extinction. Default Game bloom, with later Custom/Off injection after game bloom extraction and before tonemapping to avoid double bloom.
21. **Edges:** Culling, validation and non-finite rejection confirmed. Empty valid catalog means no stars; missing/invalid catalog means vanilla fallback. Preserve previous ready catalog during loading.
22. **Failures:** No hooks on unsupported runtimes, vanilla on renderer/device failure, active catalog retained on save failure, DMUI isolated to UI, detailed log/diagnostics.
23. **Determinism:** No per-frame randomness; seeded deterministic generation and newest-request-wins publication/cancellation.

## Phase 4 — User resolutions (2026-12-26)

24. **Access:** DMUI `Starry Skies` category with `Rendering`, `Catalogs`, `Generator`, and `Diagnostics`; actions for category and preview, no default custom hotkey.
25. **Layout/files:** Host modal pages plus focused game-sky preview; right control panel 420 px (320–520), 24 px margins/status; in-DMUI browser; generated preview with Revert and Save As.
26. **Visual direction:** Native DMUI theme/navigation/tooltips, no independent ImGui windows, custom SWF, or separate theme.
27. **Styling:** Host 16 px nominal font, 32 px rows, 8 px spacing, 4 px rounding, 1 px borders, semantic status colors with text/icons, TheStars section ordering.
28. **Updates:** Immediate settings, per-frame generation progress, native transitions and disabled states, no custom animation.
29. **Feedback:** Status/notifications, log/DMUI diagnostics, overwrite/unlock/delete/reset confirmations, no audio/haptics.
30. **Accessibility:** DMUI input methods and 100/125/150/200% scaling, wrapping/scrolling, no flashing or color-only status.
31. **Localization:** English initially with DMUI-compatible translation keys for every string, longer-language tolerance, no initial RTL requirement.

## Phase 5 — User resolutions (2026-12-26)

32. **Assets:** Confirmed native DLL, RealSky, recipe/settings schemas, English translations, embedded shaders, licenses/notices, and documentation; no new NIF/texture/icon/font/sound/SWF/script/ESP.
33. **Sources:** Pinned TheStars code/catalog with HYG attribution, adapted shaders, DMUI visual assets; expanded catalog packaging remains deferred.
34. **Placeholders:** None ship; deterministic default recipe during development and vanilla fallback on failure.
35. **Strings:** Full `CONTENT_INVENTORY.md` confirmed, with 20 editable generation fields plus `generation.algorithmVersion`.
36. **Tone:** Concise technical language with accurate bloom/extinction tooltips and no lore/alarmist wording.

## Phase 6 — User resolutions (2026-12-26)

37. **Settings:** Exact defaults/ranges in `CONFIGURATION_SPEC.md` confirmed. Tonemapping/output fixed Off/Linear; depth and motion vectors mandatory.
38. **Persistence:** Rendering/UI/diagnostics/active path/current recipe in `settings.json`; rotation in STRC; `<CatalogName>.recipe.json`; atomic 500 ms debounce and shutdown flush; future-schema preservation and `.bak` migrations.
39. **Distribution:** Versioned `Data/`-root zip with docs/notices/source location; no PDB/log/capture/diagnostic binaries; expanded catalogs decided before Nexus release.
40. **Compatibility:** OG/AE, CS off/on, and FSR/DLSS status matrix; CS optional, no unproven interop patch, upscaler limits nonblocking, DMUI optional.
41. **Versions:** `0.1.0` rendering, `0.2.0` settings UI, `0.3.0` generator, `1.0.0` after OG/AE verification; schema changes documented.
42. **Documentation:** Install/requirements/defaults/compatibility/settings/generator/data licenses/troubleshooting/build/changelog plus tooltips and Diagnostics.

## Phase 7 — User resolution (2026-12-26)

43. **Patterns:** Confirmed plugin, state machine, repository, pipeline, and MVP only; no ECS/event bus/command history/service container.
44. **Layers:** Confirmed Core domain logic, Application use cases/interfaces, Infrastructure engine/UI/rendering/persistence/composition.
45. **Dependencies:** Confirmed strict Core ← Application ← Infrastructure direction and sole `Composition.cpp` construction root.
46. **Anti-patterns:** Confirmed component splitting, direct calls, narrow adapters, declarative settings, measurement-first optimization, and no service locator/domain globals.
47. **Next workflow:** Return to `ProjectBootstrap.md` after `DESIGN_SPEC.md` synthesis and approval.

All question phases are resolved. Remaining work is synthesis, user review, and ProjectBootstrap.
