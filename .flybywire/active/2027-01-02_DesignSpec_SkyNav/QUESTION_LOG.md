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

Pending Phase 1 intent/scope questions:

1. Confirm the one-sentence experience: SkyNav is a restrained retro-navigation overlay that marks the direction of the player's custom waypoint against the sky.
2. Confirm the primary interaction and success scenario: place, move, remove, and save/load a custom waypoint and see the overlay respond correctly.
3. Confirm whether following the existing star pass (including its interior/weather visibility) is acceptable for the MVP.
4. Confirm that grid, star selection, general quest markers, edge arrows, and advanced navigation instruments remain deferred.
5. Confirm the preferred depth/weather behavior: depth-occluded and sky-faded overlay, or always-readable navigation overlay.
6. Confirm the initial label: fixed `CUSTOM WAYPOINT`, with distance/bearing deferred unless requested.
7. Confirm OG-first development with AE support claimed only after separate verification.
8. Confirm that the game remains the sole owner of waypoint persistence and SkyNav writes no save-game data.

Answers: pending user review after Phase 0 approval.

## Pre-Phase 1 clarification

**User:** The intended position is on a player-centered virtual dome. Project vertically from the waypoint's ground position to the dome, making nearer waypoints higher in the sky. Use a generous radius and horizon clamping for waypoints beyond it.

**Recorded answer:** Approved. This replaces the earlier direct-ground-position projection proposal with distance-to-elevation dome mapping.

**User:** Follow all the stars' rendering rules, including geometry blocking and cloud occlusion/extinction. Difficult or impossible navigation in some situations is intended. A mostly overhead guidance marker for occluded waypoints may be considered after the MVP.

**Recorded answer:** Approved for MVP visibility and design intent. Overhead guidance is explicitly post-MVP.
