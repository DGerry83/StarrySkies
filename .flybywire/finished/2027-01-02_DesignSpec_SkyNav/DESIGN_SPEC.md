# Design Specification: SkyNav

## 1. Overview

### 1.1 Project Name
SkyNav, a feature within Starry Skies.

### 1.2 One-Sentence Pitch
SkyNav projects the player's Pip-Boy custom waypoint onto a phosphor sky dome for deliberate, immersive navigation.

### 1.3 Target Platform & Runtime
- Platform: Windows 10/11 x64, Steam Fallout 4 with D3D11.
- Runtime: native C++23 F4SE plugin using the engine-owned D3D11 immediate context.
- Version constraints: OG 1.10.163 and AE 1.11.240 only; NG and MS Store/Game Pass are unsupported.
- Development order: a complete OG MVP first, followed by independently mapped and verified AE support.
- UI: Dear Modding UI raw C ABI 2.x is optional; its absence removes only the settings checkbox.

### 1.4 Distribution
SkyNav ships inside the normal Starry Skies DLL and single-root `StarrySkies/` package. Required additions are `StarrySkies/Fonts/AcPlus_Rainbow100_re_66.ttf`, updated `Interface/Translations/StarrySkies_en.txt`, and the Rainbow 100, stb_truetype, and CinematicShaders license notices under `licenses/`. The existing packager verifies the expanded required-file inventory and source/asset hashes. No separate plugin or SkyNav download is used.

---

## 2. Design Intent

### 2.1 Core Experience
The player places a custom waypoint on the Pip-Boy map, then looks up and interprets the resulting marker's bearing and elevation. A nearby waypoint approaches the zenith; a distant waypoint approaches the horizon. Reading the display deliberately requires unobstructed sky and may be difficult or impossible in dense geometry, interiors, or unsuitable weather. Continuous convenience guidance is not the goal.

### 2.2 Success Criteria
- Near, distant, zero-distance, and beyond-radius waypoints have the specified elevation and bearing on OG.
- Placement, movement, removal, save/load, area changes, and the DMUI toggle update the overlay correctly.
- Marker and label follow star geometry occlusion, cloud extinction, sky scheduling/fade, HDR, motion, and upscaling behavior.
- The overlay shows `CUSTOM WAYPOINT` and actual horizontal distance in whole meters.
- The approved Seafoam/phosphor presentation remains legible and receives the user's visual approval.
- SkyNav failures remain feature-local and never trigger vanilla star fallback or a duplicate star draw.
- Automated tests, the complete standard build/test suite, OG runtime acceptance, independent AE verification, and package/license checks pass before their respective support or release claims.

### 2.3 Inspiration & References
- CinematicShaders Kartographer at `C:/Users/Matt/source/repos/CinematicShaders`, especially `Core/KartographerMath.cs`, `Core/KartographerSelector.cs`, and `NativePlugin/shaders/KartographerPS.hlsl`.
- Visual references: `screenshots/KartographerTarget.png` and `screenshots/KartographerCatalog.png` in that checkout.
- Starry Skies' validated camera, HDR, depth, motion, and optional Community Shaders post-upscale pipeline.
- DEC Rainbow 100 from The Ultimate Oldschool PC Font Pack: https://int10h.org/oldschool-pc-fonts/readme/ and https://int10h.org/oldschool-pc-fonts/fontlist/?4#subs-dec-rainbow100.
- OG custom-waypoint evidence in CommonLibF4 AV and the local `f4_decomp` checkout, as documented in `RESEARCH_NOTES.md`.

---

## 3. Scope

### 3.1 In Scope
- Reading the existing game-owned custom map waypoint and its worldspace/cell.
- A player-centered virtual dome with an initial 750,000-game-unit radius and horizon clamping.
- One procedural marker and a two-line waypoint/distance label.
- Kartographer-inspired Seafoam color, chromatic separation, RGB phosphor triads, saturation, and vignette.
- Shared star visibility, depth, cloud, fade, motion-vector, immediate, and supported post-upscale rendering.
- A persisted SkyNav on/off checkbox under Starry Skies → Rendering.
- OG-first development, independent AE verification, compatibility testing, packaging, attribution, and documentation.

### 3.2 Out of Scope
- Grids, star selection, quest/location/power-armor markers, and general navigation instruments.
- Off-screen arrows, viewport-edge guidance, x-ray visibility, and an always-on HUD injection path.
- Post-MVP overhead guidance for occluded waypoints.
- Editable waypoint names, bearing readouts, thousands separators, arbitrary user fonts, and additional visual/settings controls.
- Flicker, type-on text, blinking, pulses, random animation, audio, and haptics.
- RTL-specific layout and additional accessibility presets in the MVP.
- NG support, save-game edits, a second D3D device, deferred D3D contexts, Papyrus frame loops, new ESP/SWF assets, or runtime downloads.

### 3.3 Minimum Viable Product (MVP)
On OG 1.10.163, one enabled SkyNav overlay reads the current custom waypoint, maps its horizontal position onto the virtual dome, and renders the approved marker plus `CUSTOM WAYPOINT` and whole-meter horizontal distance. It follows all star visibility and motion rules, hides when behind/off-screen or in another area, and responds to waypoint and toggle changes. The DMUI checkbox persists through existing settings. The feature has bounded cost, zero steady-state allocation, isolated failure behavior, final assets, and successful OG functional/visual verification.

### 3.4 Deferred / Future Work
- AE support remains a separate verified milestone after the OG MVP; no AE claim is made before that work.
- Mostly overhead guidance markers may point toward occluded waypoints in later versions, particularly for downtown navigation requiring the player to stop and look up.
- Other waypoint types, off-screen guidance, editable labels, bearing information, visual customization, animation, and broader localization/accessibility behavior remain future decisions.
- Public release is provisionally Starry Skies 1.2.0 after the currently unpublished 1.1.0, subject to its existing publication gate.

---

## 4. Technical Architecture

### 4.1 Technology Stack
| Layer | Technology | Purpose |
|---|---|---|
| Core | C++23 value types and existing project math | Dome/distance math, validation, projection, visibility, motion history, and state rules |
| Application | C++23 SkyNavSession and abstract interfaces | Frame orchestration, waypoint snapshots, backend boundary, and settings publication |
| Native host | Existing F4SE + pinned CommonLibF4 AV | Player/waypoint access and engine lifecycle |
| Rendering | Engine-owned D3D11 immediate context and embedded HLSL 5.0 | Native SDF marker, instanced glyphs, scene color, depth, and motion |
| Text | stb_truetype 1.26 and fixed Rainbow 100 TTF | Trusted font rasterization, atlas generation, layout, and measurement |
| UI | Existing DMUI raw C ABI presenter/view | Passive Rendering-page checkbox |
| Persistence | Existing versioned JSON repository and atomic save worker | Optional `skynav.enabled` setting |
| Compatibility | Existing immediate and CS post-upscale frame paths | Shared rendering without a second device or context |

### 4.2 Data Sources
- `RE::PlayerCharacter::GetSingleton()` supplies player position and current area.
- `PlayerCharacter::playerMapMarker` is resolved once per eligible rendered frame into a ref-counted `TESObjectREFR`; its position and parent-cell/worldspace identity are copied into a bounded snapshot.
- Existing `EngineFrame` data supplies current/previous unjittered view-projection matrices, camera basis, viewport, scene/motion/depth targets, sky fade, and available cloud transmittance.
- `SettingsService` supplies the enabled preference. The fixed font is read from the approved packaged path during text initialization.
- Pip-Boy Scaleform objects are not read. No new event subscription is required for the MVP.

### 4.3 Update Cadence & Performance
- Resolve waypoint state and calculate dome projection once per eligible rendered frame.
- Apply placement, removal, area, and toggle changes on the next eligible frame.
- Rebuild distance text only when the displayed whole-meter integer changes and at most 10 times per second.
- Marker and glyph positions update every rendered frame without rebuilding the atlas.
- Maximum content is one marker, one two-line label, and 64 glyph instances, with at most two additional visible draw calls.
- Steady-state frame processing and rendering allocate zero heap memory. Font/atlas and text-buffer work occurs only during initialization, resource recreation, or an approved content update.
- There is no numerical FPS target before measurement. Record actual OG marker/text cost and test context in `docs/PERFORMANCE.md`.

### 4.4 Persistence
`skynav.enabled` is an optional additive field in the existing schema-version-1 `settings.json`; absence means On. The default is On, and Reset to Defaults restores On. Existing validation, 500 ms debounce, atomic writes, and last-valid-state behavior apply. The game exclusively owns and saves waypoint state. SkyNav adds no save-game or catalog data and reconstructs its display after loading. Without DMUI, the stored or default preference remains effective.

### 4.5 Pattern Selection
| Problem / Concern | Selected Pattern | Justification ("Use When" match) |
|---|---|---|
| F4SE-hosted lifecycle | Plugin / Mod Architecture | The host drives load, enable, render, disable, and unload |
| Disabled/waiting/ready/fault behavior | State Machine | Distinct behavioral modes require explicit transitions; a small enum is sufficient |
| Validation through rendering | Pipeline | Ordered validation, dome, projection, and draw stages can skip output |
| Rendering-page checkbox | Model-View-Presenter | Existing presenter owns testable logic and the DMUI view remains passive |
| Persistent toggle | Repository / Data Access | Existing settings repository centralizes validated reads/writes and test substitution |

Frame processing uses direct calls. No event bus, ECS, command history, factory framework, or new singleton is introduced.

---

## 5. Mechanics & Behavior

### 5.1 Activation & Triggers
SkyNav is active when enabled and the engine supplies an eligible star-render frame. It is independent of catalog star count. Valid waypoint placement produces output automatically; movement, removal, save/load, area changes, and setting changes affect subsequent eligible frames. Rendering occurs after stars in the shared prepared-frame tail so immediate and supported post-upscale paths use the same Application session.

### 5.2 State Machine
- `Disabled`: the user setting is off. Enabling enters `WaitingForWaypoint` or `Ready` according to current waypoint validity.
- `WaitingForWaypoint`: enabled, but no valid same-area waypoint is available. Valid waypoint arrival enters `Ready`; disabling enters `Disabled`.
- `Ready`: a valid waypoint exists. Each projection determines whether output is visible. Loss of valid/same-area state enters `WaitingForWaypoint`; disabling enters `Disabled`.
- `Faulted`: SkyNav initialization or rendering failed. The fault is latched to prevent per-frame retries, stars remain operational, and the state persists until renderer/session teardown or deliberate reinitialization.

Behind-camera, off-screen, and depth/cloud-hidden output does not require additional session states.

### 5.3 Core Algorithms
- Subtract player X/Y from waypoint X/Y using wide intermediate arithmetic. Terrain and waypoint ground height do not affect dome placement.
- Let `d` be horizontal distance and `R` the initial 750,000-unit radius. When `d <= R`, dome height is `sqrt(R² - d²)`. When `d > R`, preserve horizontal bearing, clamp its length to `R`, and use zero height.
- Normalize the resulting X/Y/height vector to obtain the sky direction. At zero horizontal distance, the direction is directly overhead.
- Display actual unclamped horizontal distance divided by 69.99125 game units per meter, rounded to the nearest whole meter. Clamping never changes the displayed distance.
- Transform the current dome direction with the current view-projection matrix and the cached previous dome direction with the previous matrix. Use the existing Starry Skies matrix and current-minus-previous motion convention.
- Cache each rendered dome direction for the next frame. Reset motion history on initial enable, a different waypoint, or an area change; first/new placement uses zero relative motion.
- Reject behind-camera, outside-viewport, non-finite, and invalid projection results. Both marker and label are suppressed together.
- Render at the established far-depth overlay convention with depth testing and no depth writes. Apply cloud transmittance and engine sky fade to marker and glyphs. Depth, cloud, bloom, tonemapping, and output conversion remain owned by the shared star/game path.

### 5.4 Edge Cases & Failure Modes
- Zero horizontal distance produces a zenith marker and `0 M`.
- Beyond-radius waypoints remain on the horizon with their actual distance text.
- Missing/unresolved waypoint or player state, invalid coordinates, and area mismatch produce no output and no warning spam.
- Behind-camera or outside-viewport waypoints produce no marker or label; no edge indicator is drawn.
- Resolution and upscaling changes recalculate projection without rebuilding the font atlas.
- Missing DMUI removes only the checkbox and retains stored/default behavior.
- Missing font or initialization/render failure logs its bounded message and enters `Faulted`, disabling only SkyNav.
- Normal absence and hidden states do not log warnings. SkyNav failures never cause vanilla star fallback or a second star draw.

---

## 6. User Experience & Interface

### 6.1 Access Method
SkyNav operates automatically when enabled. The `SkyNav` checkbox appears on Starry Skies → Rendering after Bloom Quality and before Diagnostic Logging. There is no hotkey, separate page, notification, or confirmation dialog.

### 6.2 Layout & Positioning
- Center the marker on the projected dome direction.
- At 1080p, place the label 20 px below-right by default. Flip it left and/or above near boundaries, then clamp the complete label inside a 16 px safe margin.
- Use two bare, left-aligned lines: `CUSTOM WAYPOINT`, then the distance formatted as `{distance} M`. No info box or backplate is drawn.
- Draw after stars within the shared pass. Geometry and clouds affect marker and text; later game HUD and menus retain their normal order.

### 6.3 Visual Design System
All base pixel values apply at 1080p output height and scale by `outputHeight / 1080`, clamped to 0.75–2.0.

| Element | Color | Size/Shape | Font | Effects |
|---|---|---|---|---|
| Waypoint marker | Linear Seafoam `(0.10, 0.90, 0.70)` | 12 px-radius ring, 1.5 px stroke, 2 px center dot | Not applicable | Approximately 3 px soft outer glow |
| Label and distance | Same Seafoam | Two left-aligned lines with 4 px line spacing | Rainbow 100, regular, uppercase, 24 px | Same phosphor/visibility treatment as marker |
| Chromatic separation | RGB channel offsets | Kartographer strength `0.004` | Applied to glyphs | Subtle per-channel separation |
| Phosphor triads | `(1.0,0.3,0.3)`, `(0.3,1.0,0.3)`, `(0.3,0.3,1.0)` | Three-output-pixel period | Applied to all overlay output | `1.4` gain followed by `tanh` saturation |
| Vignette | Multiplicative darkening | Center-relative screen distance | Not applicable | Strength `0.7`, start `1.0`, end `2.2` |
| Composition | Linear HDR | Shared scene/motion targets | Not applicable | Additive output, depth, clouds, fade, bloom, and tonemapping |

### 6.4 Animation & Timing
There is no flicker, type-on effect, blinking cursor, pulse, or transition. Marker/label movement is frame-driven. Distance text changes immediately when its refreshed integer changes. Toggle and waypoint lifecycle changes appear on the next eligible frame.

### 6.5 Audio Feedback
None. No audio or haptics.

### 6.6 Accessibility
The user can disable SkyNav. Textual distance does not rely on color interpretation, and there is no motion-sensitive animation. Output-height scaling yields approximately 18–48 px text across the supported clamp. No separate UI-scale, high-contrast, or motion setting is added in the MVP.

---

## 7. Content & Strings

### 7.1 User-Facing String Table
| Context | String ID | English Text | Notes |
|---|---|---|---|
| Rendering checkbox | `render.skynav` | `SkyNav` | After Bloom Quality |
| Rendering tooltip | `render.skynavTip` | `Show the custom map waypoint on the sky.` | Concise technical description |
| Overlay first line | `skynav.label` | `CUSTOM WAYPOINT` | Uppercase |
| Overlay second line | `skynav.distance` | `{distance} M` | Rounded whole meters; no thousands separator |

Register all four through the existing translation inventory/generator. The native overlay uses English fallback when DMUI translation services are unavailable. The fixed two-line layout remains within 64 glyphs and has no RTL-specific MVP behavior.

### 7.2 Notifications & Feedback Messages
No DMUI notifications are emitted. Overlay appearance/disappearance and the checkbox provide feedback. Bounded native logs are:

| Trigger | Message |
|---|---|
| Font initialization failure | `[SkyNav] Font initialization failed; SkyNav disabled.` |
| Renderer initialization failure | `[SkyNav] Renderer initialization failed; SkyNav disabled.` |
| Rendering failure | `[SkyNav] Rendering failed; SkyNav disabled.` |

### 7.3 Voice / Tone Guidelines
Use minimal, clinical, uppercase overlay text and concise technical DMUI/log language. Avoid lore roleplay, decorative messaging, exclamation marks, and claims that the indicator is a physical object in the game world.

---

## 8. Assets

### 8.1 Asset Inventory
| Asset ID | Type | File Path | Source | Format | Status |
|---|---|---|---|---|---|
| `SN_Font` | Font | Source `assets/fonts/AcPlus_Rainbow100_re_66.ttf`; package `StarrySkies/Fonts/AcPlus_Rainbow100_re_66.ttf` | VileR / int10h, unchanged | TrueType | Required for SkyNav |
| `SN_Stb` | Vendored source | `external/stb/stb_truetype.h` | Sean Barrett and contributors | stb_truetype 1.26 C header | Required at build |
| `SN_MarkerVS` | Shader source | `shaders/SkyNavMarker.vert.hlsl` | New Starry Skies work | HLSL vs_5_0, embedded | Required |
| `SN_MarkerPS` | Shader source | `shaders/SkyNavMarker.pixel.hlsl` | New Starry Skies work | HLSL ps_5_0, embedded | Required |
| `SN_TextVS` | Shader source | `shaders/SkyNavText.vert.hlsl` | New Starry Skies work | HLSL vs_5_0, embedded | Required |
| `SN_TextPS` | Shader source | `shaders/SkyNavText.pixel.hlsl` | New Starry Skies work | HLSL ps_5_0, embedded | Required |
| `SN_English` | Translations | `assets/translations/StarrySkies_en.txt` | Existing generated asset, extended | DMUI translation text | Required |
| `SN_GlyphAtlas` | Runtime texture | Generated in memory; no shipped file | stb/Rainbow 100 | Initial 1024×1024 R8 coverage atlas | Generated |
| `SN_FontLicense` | License | `licenses/Rainbow100-CC-BY-SA-4.0.txt` | Upstream CC BY-SA 4.0 text | Text | Required in source/package |
| `SN_StbLicense` | License | `licenses/stb_truetype-public-domain.txt` | Upstream stb notice | Text | Required in source/package |
| `SN_CSLicense` | License | `licenses/CinematicShaders-MIT.txt` | CinematicShaders MIT notice | Text | Required in source/package |
| `SN_Readme` | Documentation | `README.md` | Existing document, extended | Markdown | Required attribution/behavior |
| `SN_Notices` | Documentation | `THIRD_PARTY_NOTICES.md` | Existing document, extended | Markdown | Required attribution/licenses |

Record exact copied font/header hashes during implementation. No marker texture, icon, model, sound, SWF, ESP, or Papyrus asset is required.

### 8.2 Placeholder Policy
Use the final font and procedural marker from the first visual prototype. No substitute font, placeholder icon, or temporary text asset is accepted. Missing required assets disable only SkyNav. Visual constant tuning before approval uses the final rendering assets.

---

## 9. Configuration

### 9.1 User Settings
| Setting ID | Type | Default | Range | Description |
|---|---|---|---|---|
| `skynav.enabled` | Toggle | `true` | `true/false` | Enables or disables the complete SkyNav overlay |

The checkbox is hosted under Starry Skies → Rendering. Reset to Defaults restores `true`. Missing settings fields deserialize as `true` under schema version 1.

### 9.2 Default Presets
The single default configuration enables SkyNav and uses a fixed 750,000-game-unit dome radius, approximately 10.7 km, with horizon clamping. The visual constants in Section 6, 69.99125-unit meter conversion, 10 Hz distance-text cap, 64-glyph limit, and two-draw limit are implementation constants rather than user settings. No additional preset is bundled.

---

## 10. Compatibility & Distribution

### 10.1 Hard Dependencies
| Dependency | Version | Purpose |
|---|---|---|
| Fallout 4 | OG 1.10.163; AE 1.11.240 after verification | Engine runtime |
| Matching F4SE and Address Library | Matching the running game | Native loading and mapped engine access |
| CommonLibF4 AV | Existing project pin `e337150ac993daaa9d089fcddf7a6ce9a6bad42f` | Player/waypoint and engine interfaces |
| Engine D3D11 immediate context | Existing Starry Skies renderer | Shared scene, depth, and motion rendering |
| Rainbow 100 font | Fixed bundled `AcPlus_Rainbow100_re_66.ttf` | SkyNav text; failure disables only SkyNav |
| stb_truetype | 1.26, vendored | Build-time font rasterization |
| CinematicShaders source notices | Existing MIT source reference | Attribution for adapted algorithms |

Only the fixed trusted font is loaded; arbitrary user font files are unsupported.

### 10.2 Soft Dependencies
| Dependency | Fallback Behavior |
|---|---|
| Dear Modding UI 0.2.5+ with compatible ABI | Checkbox disappears; stored/default setting remains active |
| Community Shaders | Existing immediate rendering remains; supported callback path uses shared SkyNav rendering |
| FSR/DLSS | Record and verify behavior with stars; no separate SkyNav dependency |

### 10.3 Known Conflicts
Map/HUD mods that preserve the engine's normal custom-waypoint mechanism are expected to remain compatible. Mods replacing that state or altering shared rendering semantics require separate evaluation. No NG support or new compatibility patch is planned.

### 10.4 Environment Guidance
Use the normal Starry Skies installation and existing F4SE/Address Library requirements. There is no plugin load order. Verify OG with Community Shaders off before testing supported CS paths, then independently verify AE and available upscalers. Include all attribution in the package and GitHub documentation and retain the user-managed Nexus description attribution.

### 10.5 Update Path
Development remains on the `SkyNav` branch without a public MVP version. Provisional release versioning is 1.2.0 after the currently unpublished 1.1.0, without bypassing its publication gate. Adding, updating, or removing SkyNav is safe mid-playthrough because it changes no save data. Existing settings load with SkyNav On when the optional field is absent.

---

## 11. Testing & Acceptance Criteria
| ID | Criterion | Verification Method |
|---|---|---|
| SN-AC01 | Valid enabled waypoint produces one marker and two-line label | OG focused runtime test and capture |
| SN-AC02 | Zero, near, distant, and beyond-radius positions produce the specified zenith/elevation/horizon and bearing | Core math tests plus OG positioned cases |
| SN-AC03 | Distance uses horizontal units / 69.99125, rounds to whole meters, and remains unclamped | Core conversion tests and in-game comparison |
| SN-AC04 | Placement, movement, removal, and different-waypoint changes apply correctly | OG interaction tests |
| SN-AC05 | Other-area and other marker types never appear | Area/filter tests and runtime transition |
| SN-AC06 | Behind-camera and outside-viewport positions suppress marker and label | Projection tests and camera movement |
| SN-AC07 | Geometry, clouds, and sky fade affect marker and label like stars | Matched OG captures with clear/cloudy and obstructed scenes |
| SN-AC08 | Current/previous projection and motion reset rules prevent smearing/false initial motion | Core/history tests, motion-target capture, camera/player movement |
| SN-AC09 | Approved Seafoam, marker dimensions, typography, phosphor, vignette, scaling, and label edge placement match the design | Automated math/shader checks, matched captures, user artistic review |
| SN-AC10 | Toggle applies on the next eligible frame, persists, resets On, and missing field defaults On | Presenter/repository/schema and restart tests |
| SN-AC11 | Save/load reconstructs the game waypoint and changes no save data | OG save/load test and persistence audit |
| SN-AC12 | Missing DMUI removes only the checkbox | Runtime without DMUI and ABI-mismatch coverage |
| SN-AC13 | Missing font, initialization failure, and render failure latch SkyNav-only `Faulted` behavior | Fault-injection tests and log audit |
| SN-AC14 | Faults never trigger vanilla star fallback or a duplicate star draw | Shared-tail integration tests and capture |
| SN-AC15 | Content never exceeds one marker, two lines, 64 glyphs, or two additional visible draws | Bounded-input tests and D3D call inspection |
| SN-AC16 | Steady-state frame/render processing performs zero heap allocation | Allocation-instrumented repeated-frame tests |
| SN-AC17 | Every modified D3D state and acquired resource is restored/released on success and failure | State-delta, partial-initialization, shutdown, and reference-count tests |
| SN-AC18 | Full standard build, exports/metadata, translations, and all existing/new tests pass | Standard CMake/CTest/verifier/generator commands |
| SN-AC19 | OG MVP functional and visual acceptance passes | User runtime/visual review |
| SN-AC20 | AE behavior is independently verified before an AE claim | AE mapping and matching runtime tests |
| SN-AC21 | Supported CS immediate/post-upscale and available FSR/DLSS paths work with stars | Compatibility runtime matrix and captures |
| SN-AC22 | Package contains required font, translations, and licenses with matching hashes; GitHub documentation and prepared Nexus attribution are complete | Package/archive audit and documentation review |

No numerical FPS target is required. Performance evidence records hardware, resolution, runtime, CS/upscaler state, and actual marker/text cost.

---

## 12. Open Questions / Assumptions
- The 750,000-unit radius is an approved initial value subject to visual tuning, not a permanent measured Commonwealth boundary.
- OG runtime tests must confirm ref-counted custom-waypoint resolution and area access on the eligible render thread, including unloaded/distant references and save/load transitions.
- The engine-evidenced 69.99125 conversion is assumed to apply to the horizontal world units used by the waypoint coordinates.
- Public version 1.2.0 remains provisional and subordinate to the existing 1.1.0 publication gate.
- The user performs final artistic evaluation and supplies the Nexus description attribution.
- Exact copied font/header hashes are recorded during implementation rather than assumed from the source checkout.

---

## 13. Revision History
| Date | Author | Change |
|---|---|---|
| 2027-01-02 | Agent/User | Initial complete SkyNav specification after eight approved design phases |
| 2027-01-02 | User | Approved the complete specification and authorized feature-mode implementation planning |
