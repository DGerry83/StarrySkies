# Investigation Log: SkyNav Custom-Waypoint Sky Overlay
## Date: 2027-01-02
## Status: Scope Checked
## Type: Feature

### Symptom / Scope Profile
- **Primary Goal:** Implement the approved SkyNav MVP: a native phosphor marker and two-line waypoint/whole-meter-distance label driven by the existing Pip-Boy custom waypoint and player-centered virtual dome.
- **Approved Design:** `.flybywire/finished/2027-01-02_DesignSpec_SkyNav/DESIGN_SPEC.md`.
- **Error Messages:** No existing error is being investigated.
- **Reproduction Steps:** Not applicable to this feature. Acceptance scenarios are defined by SN-AC01–SN-AC22 in the approved specification.
- **Conditions Required:** OG 1.10.163 first; enabled `skynav.enabled`; valid same-area custom waypoint; eligible Starry Skies frame. DMUI, Community Shaders, and upscalers follow their approved optional/compatibility behavior.
- **Scope Boundaries:** Custom waypoint only. Grid, other marker types, off-screen guidance, post-MVP overhead guidance, additional controls, save-game edits, and unsupported runtimes are excluded.
- **Success Criteria:** Approved dome math, actual horizontal distance, shared visibility/motion behavior, visual constants, persistence, bounded performance, isolated failures, OG artistic/runtime approval, and separately verified AE/release compatibility.

### Root-Cause Analysis
Not applicable. This is a new feature with an approved design rather than a defect investigation.

### Data Loss / Risk Assessment
- **Corruption Risk:** No new save-game state is written. The additive optional settings field uses existing validation, last-valid-state, debounce, and atomic-write behavior.
- **Change Risk Level:** **High** because native waypoint access and new draws execute inside the shared render pipeline, despite the feature's small user-facing scope.
- **Blast Radius:** Core/Application feature additions; CommonLibF4 waypoint adapter; D3D11 marker/text renderer; shared prepared-frame tail; existing Rendering presenter/view; settings/schema/translations; build/package/license documentation.

### Obvious Architectural Risks
| Risk | Level | Required Control |
|---|---|---|
| Waypoint reference resolution, area identity, or lifetime on the eligible render thread | High | OG runtime gate covering distant/unloaded references, movement, area changes, removal, and save/load before relying on the adapter |
| Scene/motion/depth state or draw integration breaks stars | High | Shared prepared-frame integration, existing state scope, exactly-once draw tests, and feature-local failure propagation rules |
| Incorrect previous-direction/motion handling causes TAA/upscaler artifacts | High | Cached-direction tests, history resets, motion-target capture, and immediate/post-upscale verification |
| Text rasterization or distance updates allocate in the render hot path | Medium | Initialization/content-change-only work, 10 Hz cap, fixed buffers, and allocation-instrumented tests |
| Partial font/renderer initialization leaks resources or repeatedly retries | Medium | Complete release paths and latched `Faulted` state without star fallback |
| Font/source licensing is incomplete | Medium | Required full notices, copied-file hashes, package audit, GitHub documentation, and user-managed Nexus attribution |
| OG evidence is incorrectly reused for AE | High | Independent AE mapping and runtime verification only after the OG MVP |

### Fix / Feature Candidates
- **Candidate 1 — Shared native sky-pass renderer (selected):** Reuse validated Starry Skies matrices, targets, visibility, motion, and compatibility paths. **Pros:** closest Kartographer visual match, coherent motion/upscaling, no UI framework dependency. **Cons:** highest native integration/testing burden.
- **Candidate 2 — Scaleform/HUD overlay:** Draw through game UI. **Pros:** established text widgets. **Cons:** custom SWF/lifecycle and a separate projection path; weaker fit for the approved phosphor and shared-visibility design.
- **Candidate 3 — Direct ground-position projection:** Project the actual waypoint position. **Pros:** simplest math. **Cons:** does not provide the user's approved near-overhead/far-horizon dome experience; superseded by the dome model.

### Phase 0 Decision
Proceed with Candidate 1 under the approved specification. Phase 1 must produce a complete impact analysis, planning worksheet, architecture contract, sequential milestones, and frozen acceptance gates before implementation.
