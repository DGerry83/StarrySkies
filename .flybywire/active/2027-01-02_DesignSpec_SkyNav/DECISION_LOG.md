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
