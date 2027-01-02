# SkyNav — Decision Log

## 2027-01-02 — Branch and workflow

- Created local branch `SkyNav` from `master`.
- Routed the high-level feature vision to FlyByWire DesignSpec refinement.
- Production implementation is not started.

## 2027-01-02 — Evidence-based proposals awaiting approval

| Topic | Proposal | Alternatives considered | Status |
|---|---|---|---|
| Waypoint source | Resolve `PlayerCharacter::playerMapMarker` and copy a bounded snapshot | Pip-Boy Scaleform objects; duplicate custom state | Recommended; game handle is direct evidence |
| Projection | Use current/previous Starry Skies view-projection matrices | `HUDMenuUtils::WorldPtToScreenPt3`; camera-basis-only projection | Recommended; shares motion and post-upscale behavior |
| Render integration | Draw from the shared prepared-frame tail into scene/motion targets | Separate HUD/SWF; PrismaUI; new hook | Recommended for the sky-pass MVP |
| Marker | Local signed-distance ring/center mark with Kartographer CRT treatment | Full-screen Kartographer port; textured icon | Proposed; exact shape pending |
| Label | State-change-generated bitmap glyph atlas and instanced quads | Unity compute queue; Scaleform text; new UI framework | Technique proposed; label content approved below |
| Off-screen behavior | Hide marker and label | Edge-clamped arrow/label | Proposed smallest MVP |
| Area behavior | Show only in the waypoint's worldspace/area | Show across unrelated worldspaces | Proposed; runtime adapter needs verification |
| Failure isolation | Disable only SkyNav on its own failure | Fail the entire star render | Proposed project-safety boundary |
| Persistence | Read game-owned waypoint state; write no save data | SkyNav-specific waypoint file/save record | Proposed |

## 2027-01-02 — User-approved spatial and visibility model

| Topic | Approved decision |
|---|---|
| Spatial model | Use a player-centered virtual dome. Horizontal waypoint offset supplies X/Y; dome intersection height is `sqrt(R² - d²)` for `d <= R`. Near waypoints approach zenith and distant waypoints approach horizon. |
| Radius | Use a generous radius suitable for the intended map; exact value remains to be tuned. |
| Beyond radius | Clamp to the horizon while preserving horizontal bearing. |
| Visibility | Follow the stars' rendering rules, including geometry depth occlusion, cloud occlusion/extinction, sky scheduling/fade, motion, and compatibility behavior. |
| Design intent | Difficult or impossible navigation in some situations is intentional; convenience is not the primary goal. |
| Post-MVP guidance | Consider a mostly overhead guidance marker for occluded waypoints, especially downtown, requiring the player to stop and look up. No post-MVP mechanics are approved yet. |

Marker visuals, in-front/off-viewport behavior, and runtime acceptance details remain open for the applicable design phases.

## 2027-01-02 — Phase 1 intent and scope approved

- **Pitch:** SkyNav projects the Pip-Boy custom waypoint onto a phosphor sky dome for deliberate, immersive navigation.
- **Core experience:** The player looks up and interprets marker bearing/elevation; continuous guidance is outside the core experience.
- **Success coverage:** OG near/distant/beyond-radius placement, movement, removal, save/load, geometry/cloud/weather/motion parity with stars, and user visual approval.
- **MVP scope:** Custom waypoint only. Grids, quest markers, off-screen arrows, and overhead guidance remain deferred.
- **Label:** Include `CUSTOM WAYPOINT` and horizontal distance in whole meters. Use `69.99125` game units per meter and the same horizontal distance that drives dome elevation.
- **Runtime order:** OG 1.10.163 first, then independently verified AE 1.11.240.
- **UI:** Add a SkyNav on/off toggle under Starry Skies → Rendering in DMUI. Persist it through existing settings infrastructure; exact default and strings remain for later phases.
- **Persistence:** The game remains the sole owner of waypoint state. SkyNav writes no save-game data; only its UI preference uses Starry Skies settings.

## 2027-01-02 — Phase 2 technical architecture approved

1. **Layering:** Core owns dome/distance/projection/validation; Application owns the SkyNav session/backend boundary; Infrastructure owns waypoint reading, D3D11, and DMUI. Concrete construction remains in `Composition.cpp`.
2. **Rendering/UI:** Native D3D11 SDF marker and instanced glyph quads with motion output; DMUI hosts the checkbox. No Unity compute queue or intermediate full-screen text texture.
3. **Settings:** Add `SettingsSnapshot::SkyNavEnabled` and `skynav.enabled`, separate from star `RenderSettings`. No catalog/save schema changes.
4. **Text dependency:** Adapt Kartographer text layout using its stb_truetype 1.26 header and fixed bundled Rainbow 100 font. No arbitrary user font loading. Font initialization failure disables only SkyNav.
5. **Data:** Read player position/area and resolve `playerMapMarker` to a ref-counted reference once per eligible rendered frame. Use existing matrices/targets; no Pip-Boy Scaleform reads.
6. **Cadence:** Projection every rendered frame; distance text only when the displayed integer changes and at most 10 Hz; placement/removal/toggle applies on the next eligible frame.
7. **Performance bounds:** One marker, one two-line label, at most 64 glyph instances and two additional visible draw calls; zero steady-state heap allocation; measure actual OG cost without a premature FPS target.
8. **Persistence:** Existing atomic/debounced `settings.json`; game-owned waypoint restoration; stored/default setting when DMUI is absent.

### Font attribution and release documentation

- Accepted with the user's explicit licensing requirement. Ship full applicable license documents and attribution with the distribution and GitHub-facing documentation.
- Font: DEC Rainbow 100 / `AcPlus_Rainbow100_re_66.ttf`, upstream author attribution **VileR**, source https://int10h.org/oldschool-pc-fonts/readme/, license CC BY-SA 4.0.
- Include CinematicShaders MIT and stb_truetype public-domain/license notices for adapted source.
- Add font attribution to the Nexus description; the user will make that edit when preparing the release.

## 2027-01-02 — Phase 3 mechanics and behavior approved

- **Activation:** Enabled setting plus an eligible star-render frame; automatic response to waypoint placement/movement/removal, save/load, and setting changes. Independent of catalog star count.
- **States:** `Disabled`, `WaitingForWaypoint`, `Ready`, and latched `Faulted`. Ready projection may legitimately draw nothing.
- **Filtering:** Only the game custom waypoint in the player's current worldspace/cell. Other marker types and other areas are ignored.
- **Dome calculation:** Horizontal offset/distance; height `sqrt(R² - d²)` inside the radius; bearing-preserving horizon clamp outside it. Text always shows actual horizontal distance.
- **Motion:** Project with current/previous matrices and cache the previous dome direction. Reset history on initial enable, different waypoint, or area change; first/new placement starts with zero relative motion.
- **Shared visibility:** Apply depth, cloud extinction, sky fade, and motion output to both marker and label.
- **Edges:** Zero distance is zenith/`0 M`; behind-camera and outside-viewport produce no marker/label; missing/unresolved/invalid/mismatched state produces no output; extreme coordinates use wide arithmetic and finite checks; resize/upscale requires no atlas rebuild.
- **Failure:** Missing DMUI uses stored/default state. Missing font/renderer failure logs a bounded warning and disables only SkyNav. Normal absence/hidden states do not log. No vanilla fallback or duplicate star draw is caused by SkyNav.
- **Determinism:** No randomness, flicker, random animation, or procedural placement in the MVP.

## 2027-01-02 — Phase 4 UX and visual design approved

- **Access:** Automatic when enabled; `SkyNav` checkbox after Bloom Quality and before Diagnostic Logging on Starry Skies → Rendering. No hotkey/separate page.
- **Placement:** Marker centered on dome direction; label defaults 20 px below-right at 1080p, flips left/up near boundaries, and clamps within a 16 px safe margin.
- **Label:** Bare, left-aligned `CUSTOM WAYPOINT` and `{distance} M` lines; no info box/backplate.
- **Order:** Draw after stars within the shared pass; geometry/clouds and later game HUD/menus retain normal visibility/order.
- **Reference:** `KartographerTarget.png` and `KartographerCatalog.png`; restrained seafoam-green CRT survey-instrument identity.
- **Marker at 1080p:** Seafoam linear `(0.10,0.90,0.70)`, 12 px ring radius, 1.5 px stroke, 2 px center dot, approximately 3 px soft outer glow.
- **Text at 1080p:** Rainbow 100 regular uppercase 24 px, Seafoam, 4 px line spacing.
- **Effects:** Chromatic separation `0.004`; three-output-pixel RGB phosphor triads `(1,.3,.3)`/`(.3,1,.3)`/`(.3,.3,1)`; `1.4` gain; `tanh`; vignette strength/start/end `0.7/1.0/2.2`; additive linear HDR and the complete star visibility/post path.
- **Animation/feedback:** None beyond frame-driven movement, 10 Hz integer text updates, overlay visibility, and the checkbox. No audio/haptics/notifications/confirmation.
- **Scaling/accessibility:** `outputHeight/1080`, clamped to `0.75–2.0`; approximately 18–48 px text; disable control and textual distance; no separate scale/high-contrast setting.
- **Localization:** Translation entries for toggle/tooltip/label/distance; English native fallback without DMUI translation services; fixed two-line layout within 64 glyphs; no RTL-specific MVP behavior.

## 2027-01-02 — Phase 5 content, assets, and strings approved

### Assets

- `assets/fonts/AcPlus_Rainbow100_re_66.ttf`: unchanged DEC Rainbow 100 font.
- `external/stb/stb_truetype.h`: vendored stb_truetype 1.26.
- New embedded `SkyNavMarker.vert.hlsl`/`.pixel.hlsl` and `SkyNavText.vert.hlsl`/`.pixel.hlsl` shaders.
- Extend `assets/translations/StarrySkies_en.txt` through the existing generator.
- Add `licenses/Rainbow100-CC-BY-SA-4.0.txt`, `licenses/stb_truetype-public-domain.txt`, and `licenses/CinematicShaders-MIT.txt`.
- Update `README.md` and `THIRD_PARTY_NOTICES.md` with attribution/source/license links. Record copied font/header hashes during implementation.
- Runtime-generated atlas; no shipped marker texture/icon/model/sound/SWF/ESP/Papyrus asset.

### Sources and placeholder policy

- DEC Rainbow 100 by VileR, https://int10h.org/oldschool-pc-fonts/readme/, CC BY-SA 4.0; include packaged/GitHub attribution and the user's Nexus attribution.
- stb_truetype by Sean Barrett and contributors; Kartographer algorithms from MIT CinematicShaders; new Starry Skies marker/shader code.
- Use final assets from the first prototype. Missing required assets disable only SkyNav; no substitute font or placeholder icon/text.

### Strings and tone

- `render.skynav` = `SkyNav`.
- `render.skynavTip` = `Show the custom map waypoint on the sky.`
- `skynav.label` = `CUSTOM WAYPOINT`.
- `skynav.distance` = `{distance} M`; rounded whole meters without thousands separators.
- Bounded untranslated logs: `[SkyNav] Font initialization failed; SkyNav disabled.`, `[SkyNav] Renderer initialization failed; SkyNav disabled.`, and `[SkyNav] Rendering failed; SkyNav disabled.`
- Minimal clinical uppercase overlay; concise technical DMUI/log text; no lore roleplay, decorative messaging, exclamation marks, or claims of a physical world object.

## 2027-01-02 — Phase 6 configuration, compatibility, and distribution approved

- **Only user setting:** `skynav.enabled`, checkbox, default On; Reset to Defaults restores On. Visuals/cadence/performance bounds remain constants.
- **Dome radius:** Initial fixed `750,000` game units, approximately `10.7 km`, with horizon clamp; tune from visual testing without exposing a setting.
- **Persistence:** Settings schema remains version 1; optional missing `skynav.enabled` means On. Existing validation/500 ms debounce/atomic writes/last-valid behavior. No save/catalog persistence changes.
- **Distribution:** Same Starry Skies DLL/package; runtime `StarrySkies/Fonts/AcPlus_Rainbow100_re_66.ttf`; translation and three new license files under the single package root. Update packager inventory/hash checks. No separate plugin/download.
- **Compatibility:** OG CS-off first, then supported CS immediate/post-upscale; independent AE verification; available FSR/DLSS modes; optional DMUI; map/HUD mods compatible when preserving normal engine waypoint state; no NG/new compatibility patches.
- **Versioning:** No public version assignment during branch MVP. Provisionally target 1.2.0 after unpublished 1.1.0, without bypassing its publication gate. Safe mid-playthrough add/update/remove because no save data changes.
- **Documentation:** README feature/toggle/dome/distance/occlusion/font attribution; CHANGELOG feature entry; FALLBACK_MATRIX states; PERFORMANCE measured marker/text cost; THIRD_PARTY_NOTICES attribution; release notes/Nexus at publication.

## 2027-01-02 — Phase 7 architecture justification approved

### Pattern selection

- **Plugin/mod:** F4SE drives load/enable/render/disable/unload.
- **State machine:** Four explicit behavioral modes; small enum/transition rules rather than class-per-state ceremony.
- **Pipeline:** Ordered, skippable validation → dome → projection → marker/text stages.
- **MVP:** Existing RenderingPresenter owns checkbox logic; passive DMUI view remains testable.
- **Repository:** Existing settings repository persists the toggle.
- Direct frame calls; no event bus, ECS, command history, factory framework, or new singleton is justified.

### Layering and dependencies

- Core: dome/distance, validation, projection/visibility, motion history, and state rules using value/math types only.
- Application: SkyNavSession, value snapshots, IWaypointSource/ISkyNavBackend, and RenderingPresenter toggle publication; no F4SE/Windows/DMUI/D3D types.
- Infrastructure: CommonLib waypoint reader, stb/Rainbow text, D3D11 marker/text, DMUI, and frame/target adapters.
- Composition owns concrete components and calls SkyNav from the shared prepared-frame tail after stars. Immediate/post-upscale use the same Application session.
- DMUI view → presenter → callback publication; no Core/Application dependency on concrete engine/renderer/UI classes.

### Anti-pattern safeguards and next workflow

- Separate acquisition, orchestration, marker rendering, and text rasterization; use snapshots/narrow interfaces, Composition ownership, named constants, cached buffers, scoped D3D state, complete partial-init/shutdown releases, and SkyNav-only latched faults.
- No generalized navigation framework before post-MVP requirements exist.
- After design approval, route implementation to `BugfixPlanning.md` in feature mode because this is a feature within the existing codebase.

## 2027-01-02 — Phase 8 specification synthesized

- Wrote `DESIGN_SPEC.md` from the required template with all 13 sections and 38 subsections.
- Included all four user-facing strings, three bounded logs, all approved assets/licenses, the sole user setting and fixed defaults, all five pattern justifications, and 22 acceptance criteria.
- Mechanical verification passed 42 required markers, ordered SN-AC01–SN-AC22 coverage, no unresolved template placeholders, and `git diff --check`.
- The specification is ready for user review. Implementation remains blocked until the user approves the specification and the feature-mode planning workflow begins.

## 2027-01-02 — Design approved

- The user approved `DESIGN_SPEC.md` and explicitly authorized routing into feature-mode planning.
- The design session is complete. Implementation planning continues in `.flybywire/active/2027-01-02_Feature_SkyNav/` using this specification as the approved design authority.
