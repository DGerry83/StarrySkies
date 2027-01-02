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
