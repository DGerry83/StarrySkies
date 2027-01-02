# SkyNav — Phase 0 Research Notes

Date: 2027-01-02
Branch: `SkyNav`
Classification: `DesignSpec`; selected FlyByWire `DesignSpecRefinement.md` because the feature vision needs technical and UX refinement before implementation.

## Original request

> I'd like to start a feature branch for a feature I want to experiment with. Call it SkyNav - the details need to be refined still, but it will be roughly based on the "Kartographer" feature from "C:\Users\Matt\source\repos\CinematicShaders" (which is where the stars themselves originate from). For now I'm not thinking about the grid or any fancy features, I would like the rendering to be done the same way though re: the green phosphor etc. The MVP is going to involve drawing a marker and label for the custom map waypoint the player can place on their pip-boy map. How we will draw it and the logic for that is something I need to work out with you based on what's viable.

## Available APIs / capabilities

### Custom waypoint source

- The pinned CommonLibF4 AV checkout exposes `RE::PlayerCharacter::GetSingleton()` and `PlayerCharacter::playerMapMarker`, an `ObjectRefHandle` at offset `0xBC4` (`include/RE/P/PlayerCharacter.hpp:139,249`).
- `ObjectRefHandle::get()` resolves the handle to a ref-counted `NiPointer<TESObjectREFR>` (`include/RE/B/BSPointerHandle.hpp:109,326-337`). `TESObjectREFR::GetPosition()` supplies the waypoint world position (`include/RE/T/TESObjectREFR.hpp:345`).
- The OG decompilation confirms that `SetCustomMapMarkerCommand` converts Pip-Boy coordinates to world coordinates and calls `SetPlayerMapMarker(position, area)` (`f4_decomp/src/f4staging/f4blk_1409f0000_a_f4.cpp:97-115`). The selected area is the relevant worldspace or parent cell.
- OG `PlayerCharacter::SaveGame` resolves the same handle and serializes both the marker position and its worldspace/parent cell (`f4_decomp/src/f4global/f4g_140ea75b0.cpp:643-668,710-716`). SkyNav can therefore consume game-owned waypoint state rather than duplicating it.
- `CustomMarkerUpdate::Event` is an empty change notification with an AV event-source accessor (`include/RE/C/CustomMarkerUpdate_Event.hpp`). A render-pass snapshot is sufficient for the MVP; event subscription is an optional optimization, not a prerequisite.
- Cross-worldspace display can be gated by comparing the marker's parent-cell/worldspace identity with the player's current area. The exact CommonLib adapter and unresolved-reference behavior need OG runtime verification.

### Existing Starry Skies frame data and rendering

- `EngineFrameReader` already captures current and previous unjittered view-projection matrices, camera basis, viewport, scene color, motion, and depth (`src/Infrastructure/F4SE/EngineFrameReader.cpp:119-195`).
- `EngineFrame` carries all of those values through immediate and supported Community Shaders post-upscale paths (`src/Application/Rendering/RenderFrame.h:72-93`).
- The existing star shader demonstrates the engine's row/matrix convention, behind-camera rejection, pixel projection, and current-minus-previous motion calculation (`shaders/StarSplat.vert.hlsl:67-97`).
- The current renderer uses the engine-owned immediate D3D11 context, a scoped state restore, additive HDR scene output, motion-vector output, and far-depth `LESS_EQUAL` testing (`src/Infrastructure/Rendering/D3D11StarRenderer.cpp:497-711`).
- `RE::HUDMenuUtils::WorldPtToScreenPt3` exists with an AV mapping, but it targets HUD screen coordinates. Reusing Starry Skies' matrices is the stronger option because the same data also supplies previous-frame motion and the post-upscale output dimensions.

## UI / rendering / I/O options

| Option | Viability | Assessment |
|---|---|---|
| Native marker and text in the Starry Skies sky pass | High, subject to OG runtime proof | Recommended. Reuses validated frame data, HDR composition, depth, motion vectors, state restoration, and CS post-upscale integration. |
| Scaleform/HUDMenu SWF | Technically possible | Requires a custom SWF and a separate HUD lifecycle/projection path. It does not directly reuse Kartographer's shader treatment and is a poor fit for this MVP. |
| PrismaUI | Technically possible | Adds a large optional UI dependency for one marker and label; unnecessary for the requested native visual treatment. |
| Direct port of Kartographer's Unity/native text queue | Reusable algorithms, unsuitable host glue | The bitmap font/atlas and SDF/phosphor logic are useful. Unity `RenderTexture`, `ComputeBuffer`, `GL.IssuePluginEvent`, and the native dispatch queue must not be transplanted into Fallout's render hook. |

### Recommended native drawing model

1. Resolve `playerMapMarker` into a ref-counted reference and copy its position/area into a bounded waypoint snapshot.
2. Reject absent, unresolved, non-finite, or different-area waypoints. Hide the complete marker/label unit when the waypoint is behind the camera or outside the viewport for the first MVP.
3. Transform the waypoint world position by the current and previous view-projection matrices. Use the resulting screen positions for the marker and its motion vector. A far-depth overlay can retain normal skyline/terrain depth occlusion without placing geometry at the waypoint itself.
4. Draw a local screen-space signed-distance marker, such as a thin ring with a small center cross. Apply Kartographer-style chromatic separation, RGB phosphor triads, soft saturation, and restrained vignette to marker and glyphs.
5. Render text as instanced glyph quads from a bitmap atlas. Lay out and upload the MVP label only when its displayed content, font size, or renderer resources change; do not run a compute scatter or allocate text resources every frame.
6. Render through the same scene/motion targets as the stars. SkyNav failure should disable only SkyNav and must not make the star renderer report failure or restore the vanilla star draw.

This is an architecture recommendation for review, not an approved implementation contract.

## Kartographer precedents worth reusing

- Projection and selection placement: `CinematicShaders/Core/KartographerMath.cs` and `KartographerSelector.cs:1192-1307`.
- Ring and box signed-distance shapes: `NativePlugin/shaders/KartographerPS.hlsl:131-147,644-714`.
- Final display treatment: per-pixel RGB phosphor triads, `1.4` gain, `tanh` saturation, and vignette at `KartographerPS.hlsl:907-923`.
- Bitmap glyph atlas/layout: `NativePlugin/include/TextSystem.h` and `src/TextSystem.cpp`; the implementation uses `stb_truetype` and caches glyph metrics/atlas updates.
- The reference font is `AcPlus_Rainbow100_re_66.ttf`. CinematicShaders is MIT-licensed; the font is CC BY-SA 4.0. Any copied code, stb code, or font requires the corresponding notices and attribution.
- The user supplied the upstream font documentation at https://int10h.org/oldschool-pc-fonts/readme/. Its Legal Stuff section confirms the TTF remakes are CC BY-SA 4.0 and identifies the preferred attribution as **VileR** with a link to the site. The font list links the DEC Rainbow 100 family at https://int10h.org/oldschool-pc-fonts/fontlist/?4#subs-dec-rainbow100.
- Release requirements approved with Phase 2: include the full applicable license and attribution in the distribution; document it in the GitHub-facing README/notices; include CinematicShaders MIT and stb notices for adapted code; and add the font attribution to the Nexus description. The user will handle the Nexus description text.
- Phase 5 fixed the asset paths, shader inventory, string IDs/text, full license filenames, and requirement to record copied font/header hashes. The runtime atlas is generated rather than shipped; final assets are used from the first prototype.
- Phase 6 selected default-On `skynav.enabled`, initial fixed radius `750,000` units (~10.7 km), schema-v1 optional persistence, same-package distribution, and provisional post-1.1.0 version 1.2.0 subject to the existing publication gate.
- Phase 7 confirmed the pattern catalog's use-when matches, strict layer/dependency direction, Composition ownership, and feature-mode implementation routing after final design approval.

## Compatibility concerns

- OG 1.10.163 comes first. AE 1.11.240 needs its own verification; no new native address should be inferred from OG.
- The existing star pass supplies activation and weather/interior scheduling. If SkyNav uses only that pass, it appears only when that pass runs. An always-visible gameplay HUD would require a separately verified injection point and is outside the proposed MVP.
- The marker and label need motion-vector coverage to avoid TAA/upscaler smearing. Screen-space glyph motion should use the waypoint's previous projected position, while text layout remains stable.
- The existing OG CS deferred path refreshes output targets and dimensions before rendering. SkyNav should be called from the shared prepared-frame tail so it works in immediate and deferred paths.
- Depth behavior is a design choice: far-plane depth testing gives terrain/skyline occlusion; disabling depth makes a navigation overlay visible through geometry. This needs user approval and matched runtime captures.
- Cloud attenuation is also a choice. Stars optionally use the CS cloud mask; a readable navigation overlay may intentionally remain unattenuated while retaining engine sky fade.
- Waypoint resolution on the render thread, save/load transitions, worldspace changes, marker removal, and reference lifetime require focused OG tests.
- No Papyrus frame loop, second D3D device, deferred context, new ESP, or duplicated save-game waypoint state is needed by the recommended approach.

## Native interop / hot-path checklist

- Process-global state: proposed rendering uses the existing engine context and no process-global mutations.
- Hot-path allocation: waypoint snapshot, projection, constant updates, and draws should allocate zero in steady state. Text layout/atlas work is state-change-only.
- Resource symmetry: every shader, buffer, atlas view, sampler, and state object needs teardown on normal shutdown and partial initialization failure. Existing `D3D11StateScope` restores borrowed pipeline state on every render exit.

## User decisions following the Phase 0 review

- Use a player-centered virtual dome rather than direct projection of the waypoint's ground position. For dome radius `R` and horizontal waypoint distance `d <= R`, the dome intersection above the waypoint has height `sqrt(R² - d²)`. Near waypoints approach the zenith; distant waypoints approach the horizon.
- Choose a generous radius covering the intended map and clamp beyond-radius waypoints to the horizon while preserving their horizontal bearing. The numeric radius remains a later tuning decision.
- The MVP follows the stars' rendering and visibility rules: geometry blocks the marker/label, clouds occlude/extinguish it, and the existing sky scheduling, fade, motion, and compatibility behavior applies.
- Reduced convenience and situations where navigation is difficult or impossible are intentional.
- Post-MVP guidance markers may point toward an occluded waypoint from a mostly overhead position, especially for downtown navigation requiring the player to stop and look up. Their trigger, appearance, and relationship to the primary occluded marker are deferred.
- The MVP label includes horizontal distance in whole meters alongside `CUSTOM WAYPOINT`. The same horizontal distance drives both text and dome elevation. OG engine code uses `69.99125` game units per meter (`f4_decomp/src/f4staging/f4blk_140830000_e_f2_mhkmaskalign-hkmasktocmpfdat142d08000-nipoint3a-nipoint3copy-nipoint3math-nipoint3ops-nipoint3.cpp:54-69`). Text layout/upload occurs only when the displayed integer changes, with the exact refresh cadence bounded during technical design.
- SkyNav has an on/off checkbox on the existing Starry Skies Rendering DMUI page. It uses the existing presenter/settings repository/save-worker path and persists independently of save games. Its default and exact strings are configuration/content decisions.

## Gaps / decisions requiring user input

- Phase 4 approved the marker/label design: Seafoam linear RGB `(0.10,0.90,0.70)`; 12 px ring/1.5 px stroke/2 px center dot/~3 px glow; 24 px Rainbow 100; 4 px line spacing; Kartographer CA `0.004`, RGB phosphor triads, `1.4` gain, `tanh`, and vignette `0.7/1.0/2.2`. Values are based at 1080p and scale by clamped output-height factor `0.75–2.0`.
- Phase 4 approved two bare left-aligned lines (`CUSTOM WAYPOINT`, `{distance} M`), default 20 px below-right offset, edge flipping and 16 px safe-margin clamping, no animation/audio/haptics, and translation entries with English native-overlay fallback.
- Exact label/distance layout is approved; the bounded 10 Hz refresh cadence for changing whole-meter text was approved in Phase 2.
- Phase 3 approved hiding both marker and label when the waypoint is behind the camera or outside the viewport. Only beyond-radius horizon clamping is used; no viewport-edge guidance exists in the MVP.
- Phase 3 approved deterministic behavior with no random flicker/animation, and explicit `Disabled`, `WaitingForWaypoint`, `Ready`, and `Faulted` states. SkyNav is independent of catalog star count and its failures never trigger vanilla star fallback or a second star draw.
- Save/load acceptance scenarios and final OG/AE support claims for the feature.
