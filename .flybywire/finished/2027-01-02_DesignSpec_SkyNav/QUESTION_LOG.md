# SkyNav — Question Log

## Phase 0 — Onboarding & Local Research

No user questions were asked before local research.

Resolved from the request and project documentation:

- **Name:** SkyNav.
- **Reference:** CinematicShaders Kartographer, especially its CRT/phosphor rendering.
- **Initial exclusions:** grid and other advanced Kartographer features.
- **MVP capability:** marker and label for the player's existing Pip-Boy custom map waypoint.
- **Project/runtime direction:** native Starry Skies feature branch; project policy is OG first and AE independently verified later.
- **Waypoint ownership:** use the game-owned `PlayerCharacter::playerMapMarker`; no duplicate persistence is proposed.

Initially proposed Phase 1 intent/scope questions:

1. Confirm the one-sentence experience: SkyNav is a restrained retro-navigation overlay that marks the direction of the player's custom waypoint against the sky.
2. Confirm the primary interaction and success scenario: place, move, remove, and save/load a custom waypoint and see the overlay respond correctly.
3. Confirm whether following the existing star pass (including its interior/weather visibility) is acceptable for the MVP.
4. Confirm that grid, star selection, general quest markers, edge arrows, and advanced navigation instruments remain deferred.
5. Confirm the preferred depth/weather behavior: depth-occluded and sky-faded overlay, or always-readable navigation overlay.
6. Confirm the initial label: fixed `CUSTOM WAYPOINT`, with distance/bearing deferred unless requested.
7. Confirm OG-first development with AE support claimed only after separate verification.
8. Confirm that the game remains the sole owner of waypoint persistence and SkyNav writes no save-game data.

Phase 1 proposed defaults were reviewed below.

## Pre-Phase 1 clarification

**User:** The intended position is on a player-centered virtual dome. Project vertically from the waypoint's ground position to the dome, making nearer waypoints higher in the sky. Use a generous radius and horizon clamping for waypoints beyond it.

**Recorded answer:** Approved. This replaces the earlier direct-ground-position projection proposal with distance-to-elevation dome mapping.

**User:** Follow all the stars' rendering rules, including geometry blocking and cloud occlusion/extinction. Difficult or impossible navigation in some situations is intended. A mostly overhead guidance marker for occluded waypoints may be considered after the MVP.

**Recorded answer:** Approved for MVP visibility and design intent. Overhead guidance is explicitly post-MVP.

## Phase 1 — Intent & Scope Clarification

1. **Identity / pitch:** Approved the proposed SkyNav phosphor-dome navigation pitch and deliberate, immersive audience/experience.
2. **Core intent:** Approved looking up and interpreting bearing/elevation rather than receiving continuous guidance.
3. **Success criteria:** Approved OG near/distant/beyond-radius placement, movement, removal, save/load, star-identical geometry/cloud/weather/motion behavior, and user visual approval.
4. **Scope boundaries:** Approved custom waypoint only; grids, quest markers, off-screen arrows, and overhead guidance are deferred.
5. **MVP label:** Modified. Include distance in meters as well as `CUSTOM WAYPOINT`. Research confirmed `69.99125` game units per meter. Use horizontal distance in whole meters, matching the dome calculation; exact layout comes in Phase 4.
6. **Platform:** Approved OG 1.10.163 first and independently verified AE 1.11.240 afterward.
7. **Activation / UI:** Modified. Add a SkyNav on/off toggle under Starry Skies → Rendering in DMUI. Use the existing persisted-settings path; default and exact strings remain open.
8. **Persistence / lifecycle:** Approved game-owned waypoint state with no SkyNav save-game data. The DMUI preference persists in Starry Skies settings, outside save games.

Phase 1 is complete. Phase 2 technical architecture and integration awaits user approval.

## Phase 2 — Technical Architecture & Integration

9. **Implementation layer:** Approved Core dome/distance/projection/validation, Application SkyNav session/backend interface, Infrastructure waypoint/D3D11/DMUI adapters, and Composition-only concrete construction.
10. **UI layer:** Approved native D3D11 SDF marker/instanced glyph rendering with motion output and a DMUI checkbox; no Unity compute queue or intermediate full-screen text texture.
11. **Data/schema:** Approved `SettingsSnapshot::SkyNavEnabled` and `skynav.enabled`, separate from star `RenderSettings`; no catalog/save schema changes.
12. **Dependencies:** Accepted stb_truetype 1.26 and fixed bundled Rainbow 100 font with adapted Kartographer text layout. User explicitly requires appropriate licensing documents with distribution and GitHub page, plus attribution in the Nexus description. User supplied https://int10h.org/oldschool-pc-fonts/readme/ as the font source. Upstream documentation confirms CC BY-SA 4.0 and preferred VileR attribution. No arbitrary user font loading; font failure disables only SkyNav.
13. **Data sources:** Approved player position/area plus per-eligible-frame ref-counted `playerMapMarker` resolution and existing frame matrices/targets; no Scaleform reads.
14. **Update cadence:** Approved per-frame projection, integer-change distance text at most 10 Hz, and next-eligible-frame placement/removal/toggle response.
15. **Performance:** Approved one marker, one two-line label, at most 64 glyphs and two extra visible draws, zero steady-state allocation, and measurement before any numeric FPS target.
16. **Persistence:** Approved existing atomic/debounced settings, game-owned waypoint restoration, and stored/default behavior without DMUI.

Phase 2 is complete. Phase 3 mechanics and behavior awaits user approval.

## Phase 3 — Mechanics & Behavior

17. **Activation/triggers:** Approved enabled-setting plus eligible star frame, automatic waypoint/lifecycle response, and independence from catalog star count.
18. **State machine:** Approved `Disabled`, `WaitingForWaypoint`, `Ready`, and latched `Faulted` states; Ready may draw nothing.
19. **Entities/filtering:** Approved player/current area plus one custom waypoint only; other marker types and areas ignored.
20. **Core calculations:** Approved dome/horizon math, actual horizontal distance text, current/previous projection, cached previous dome direction and motion resets, and depth/cloud/fade/motion on marker and label.
21. **Edge cases:** Approved zero-distance zenith/`0 M`, behind/off-screen hiding, invalid/unavailable suppression, wide arithmetic/finite validation, resize without atlas rebuild, and zero initial/new-waypoint relative motion.
22. **Failure modes:** Approved stored/default state without DMUI, bounded SkyNav-only failure logging/disablement, silent normal absence, and no star fallback/double draw.
23. **Randomness:** Approved fully deterministic MVP without flicker or random animation.

Phase 3 is complete. Phase 4 UX and visual/interface design awaits user approval.

## Phase 4 — User Experience & Interface

24. **Access:** Approved automatic behavior and a SkyNav checkbox after Bloom Quality/before Diagnostic Logging on Starry Skies → Rendering.
25. **Layout:** Approved dome-centered marker, 20 px below-right label, boundary flipping/16 px margin, two left-aligned lines, post-star draw order, and bare text without a backplate.
26. **Visual reference:** Approved KartographerTarget/KartographerCatalog restrained seafoam-green CRT identity.
27. **Exact visuals:** Approved Seafoam `(0.10,0.90,0.70)`, 12 px ring/1.5 px stroke/2 px dot/~3 px glow, 24 px Rainbow 100 with 4 px line spacing, CA `0.004`, RGB phosphor/`1.4`/`tanh`, vignette `0.7/1.0/2.2`, and additive linear HDR with the full star visibility/post path.
28. **Animation:** Approved no flicker/type-on/blinking/pulse/transitions; frame-driven movement and integer text changes only.
29. **Feedback:** Approved overlay/checkbox feedback only; no audio, haptics, notifications, or confirmation.
30. **Accessibility/scaling:** Approved output-height scaling clamped to `0.75–2.0`, approximately 18–48 px text, and no additional MVP settings.
31. **Localization:** Approved translation entries, English native fallback without DMUI translations, fixed two-line/64-glyph layout, and no RTL-specific MVP behavior.

Phase 4 is complete. Phase 5 content, assets, and strings awaits user approval.

## Phase 5 — Content, Assets & Strings

32. **Asset inventory:** Approved Rainbow 100 TTF, stb_truetype 1.26 header, four embedded SkyNav marker/text shaders, generated translations, three license notices, README/THIRD_PARTY_NOTICES updates, and runtime-generated atlas. No texture/icon/model/sound/SWF/ESP/Papyrus asset.
33. **Asset sources:** Approved VileR/int10h CC BY-SA 4.0 font, Sean Barrett/contributors stb, MIT CinematicShaders algorithms, new Starry Skies shader code, copied-file hashes, packaged/GitHub attribution, and user-handled Nexus attribution.
34. **Placeholder policy:** Approved final assets from the first prototype and SkyNav-only disablement on missing assets.
35. **Strings:** Approved `render.skynav`, `render.skynavTip`, `skynav.label`, `skynav.distance`, and three bounded untranslated failure log messages.
36. **Voice/tone:** Approved minimal clinical uppercase overlay, concise technical DMUI/log language, and no lore/decorative/physical-object claims.

Phase 5 is complete. Phase 6 configuration, compatibility, and distribution awaits user approval.

## Phase 6 — Configuration, Compatibility & Distribution

37. **Settings:** Approved only default-On `skynav.enabled`, Reset to Defaults restoring On, implementation-owned visuals/cadence/performance constants, and initial fixed 750,000-unit/~10.7 km dome radius with horizon clamp.
38. **Settings persistence:** Approved schema-v1 optional additive field, missing-means-On, existing validation/500 ms debounce/atomic writes/last-valid behavior, and no save/catalog changes.
39. **Distribution:** Approved normal DLL/single-root package, `StarrySkies/Fonts/AcPlus_Rainbow100_re_66.ttf`, translations, three license files, and packager inventory/hash updates.
40. **Compatibility:** Approved OG CS-off then CS immediate/post-upscale, independent AE, available FSR/DLSS, optional DMUI, engine-standard map/HUD compatibility, and no NG/new patches.
41. **Versioning:** Approved no public MVP version, provisional 1.2.0 after gated 1.1.0, and safe mid-playthrough add/update/remove.
42. **Documentation:** Approved README, CHANGELOG, FALLBACK_MATRIX, PERFORMANCE, THIRD_PARTY_NOTICES, release notes, and Nexus description updates.

Phase 6 is complete. Phase 7 architecture justification awaits user approval.

## Phase 7 — Architecture Justification

43. **Patterns:** Approved plugin/mod, state machine, pipeline, MVP, and existing repository with explicit use-when matches; no additional architectural patterns.
44. **Layering:** Approved Core math/rules, Application session/snapshots/interfaces/presenter, Infrastructure engine/text/D3D/DMUI adapters, and Composition-owned shared render-tail integration.
45. **Dependencies:** Approved strict Core ← Application ← Infrastructure direction, engine-free Application interfaces, presenter callback publication, and shared immediate/post-upscale session.
46. **Anti-pattern risks:** Approved component splitting, narrow snapshots/interfaces, Composition ownership, named constants, cached buffers, scoped state, complete resource release, latched feature-local faults, and no premature navigation framework.
47. **Next workflow:** Approved `BugfixPlanning.md` feature mode after final design specification approval.

Phase 7 is complete. Phase 8 specification synthesis awaits user approval.

## Phase 8 — Specification Synthesis

All Phase 1–7 answers are incorporated into `DESIGN_SPEC.md`. No additional user question was needed. Mechanical checks confirm all required sections, strings, assets, settings, patterns, and acceptance criteria are present.

The user reviewed and approved the specification and requested feature-mode planning. The design session is complete.
