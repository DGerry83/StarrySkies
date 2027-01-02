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
| Label | State-change-generated bitmap glyph atlas and instanced quads | Unity compute queue; Scaleform text; new UI framework | Proposed; font and exact text pending |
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

Marker visuals, label content, in-front/off-viewport behavior, and runtime acceptance details remain open for the applicable design phases.
