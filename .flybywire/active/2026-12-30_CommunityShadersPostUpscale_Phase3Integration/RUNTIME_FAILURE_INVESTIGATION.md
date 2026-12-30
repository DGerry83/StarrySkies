# Phase 3 Runtime Failure Investigation: Secondary Views, Flicker, and Clouds

## Date: 2026-12-30
## Status: Secondary-view correction implemented; cloud ordering blocks Approach A promotion

**Follow-up:** the FG-off/unit-ratio log showed that pre-callback secondary views also need exact live-ratio matching. The current coordinator includes that stronger gate; see `FG_OFF_RATIO1_FOLLOW_UP.md`. The callback-phase-only correction and hash below are historical evidence, not the latest staged DLL.

User report preserved verbatim:

> Several issues.  Stars are drawing on top of the clouds(do we have to move them in the render order as well?), and also the view is "fixed" IE when rotating the camera the same stars remain in view, and on top of that it's flickering very rapidly and I'm not sure what it's flickering between(not sure if off or a different angle of the stars).

The original Phase 3 runtime result is **FAIL** for promotion. The reported DLL is not accepted for Phase 4.

## Preserved evidence

- `OG_PHASE3_FAILURE_STARRYSKIES.log`
- `OG_PHASE3_FAILURE_COMMUNITY_SHADERS.log`
- Reported/staged DLL before this correction: `e1afe4cc8b737925573e3c31e217c4477b0ccb68d9dce7a10810ec05be1ccfcb`

The Starry Skies log has no stale count, wrong-thread event, refresh/render failure, or deferred-disable latch. It proves successful output-size rendering but also exposes incorrect scheduling scope:

```text
engineFrame=48269 ... cached=1706x960 active=2560x1440 ... depthRange=0.01..1 ... succeeded=1 ... stale=0
engineFrame=48270 ... cached=1024x1024 active=2560x1440 ... depthRange=0..1 ... succeeded=2 ... stale=0
```

The first cached extent exactly matches the live pre-upscale ratios (`1706/2560≈0.6664063`, `960/1440≈0.6666667`). The later square `1024×1024` view with a different camera/depth range is not the normal world viewport. Allowing that secondary star pass to arm the global imagespace callback draws its cached camera into the main output. This is consistent with the fixed view and angle/off flickering.

The CS log also records `FG=1 eligible=true` and the D3D12 frame-generation presenter. Thus the retained test was not FG-off. CS source already predicts that late star color without corresponding late shared FG motion can create generated-frame artifacts; this can contribute to flicker independently of the secondary-view defect.

## Secondary-view correction

`PostUpscaleRenderCoordinator` now records the last engine frame that reached the imagespace callback. Scheduling can defer only before that frame's callback. Any star pass after the callback remains immediate, including square/interface/secondary views.

Scheduling-side stale cleanup uses an internal consume helper and does not falsely mark the callback as seen. Public callback consumption marks the seam even when no pending work exists.

Composition also has a one-shot diagnostic:

```text
[PostUpscale] post-seam star pass kept immediate ...
```

Focused regression result:

```text
PostUpscaleRenderCoordinatorTests cases=6 checks=44 failures=0
PASS: PostUpscaleRenderCoordinatorTests
```

New cases prove that a `1024×1024` secondary pass after the world callback stays immediate, creates no pending callback work, and does not prevent the next pre-seam world frame from deferring. An empty callback followed by same-frame scheduling also stays immediate.

Full verification after the correction:

- standard DLL build and independent exports/version verifier: PASS;
- full CTest: **37/37 PASS in 11.98 seconds**;
- corrected built/staged SHA-256: `f926a9cd564174fe960a609b0fec85060b2e2a17c0902273dbaf39e0963e45f7`;
- staged verifier: PASS.

The correction is runtime-pending. FG must be disabled for the next SR isolation test.

## Cloud ordering root cause

Updated CS source explicitly states and implements:

- `RenderHooks.cpp:523-534`: `DrawWorld::Forward` renders sky batch 7, then cloud group 14; the existing `ForwardSkyGroup_Hook` dispatches its post callback **after** that cloud group call.
- `RenderHooks.h:113-114`: `RegisterPostForwardSky` is after all sky and cloud draws in main color, before water/alpha.
- CS's current `ResolveSceneBeforeImagespace` seam is later still, at `DrawWorld::Render_UI -> ImageSpaceManager::RenderEffectRange`.

Therefore the current deferred order is:

```text
world sky/stars -> alpha clouds -> CS resolve -> Starry Skies output-size stars -> imagespace
```

The late stars necessarily replace/add light over cloud-covered pixels. Alpha clouds do not provide the mandatory opaque depth needed for the existing star depth test to reconstruct their transmittance. No D3D depth-state tweak at this seam can restore the earlier cloud blend.

Moving only the star draw before clouds in the original engine order would restore cloud blending but make the stars a pre-upscale input again, defeating the feature's purpose.

## Architecture decision required

### Recommended: versioned CS pre-cloud resolve/callback

Add a minimal CS interop seam after sky batch 7 and before cloud group 14:

```text
world sky -> CS resolve/publication -> output-size Starry Skies -> output-size clouds -> water/alpha -> imagespace
```

The original later resolve must become a guarded no-op after the early resolve. CS reactive/pre-alpha capture and FG shared-input ordering need explicit review because clouds also move after SR. This is a cross-repository, versioned pipeline change and is outside the original Starry Skies-only Approach A approval.

### Alternative: cloud-aware private composite

Keep the current CS seam but render/composite a private star layer with an explicit cloud transmittance/mask. The current engine/CS public surfaces do not expose that mask to Starry Skies. This adds private output resources, composite/motion work, and a new mask source; it is more complex than the direct draw and still needs CS/interop evidence.

### Conservative fallback: immediate rendering for cloudy skies

Use the existing pre-cloud immediate path whenever clouds are visible and reserve deferred rendering for clear skies. This preserves correctness but sacrifices post-upscale quality in cloudy scenes and requires a verified cloud-visibility signal rather than a heuristic.

## Verdict

- Secondary-view/fixed-camera defect: root-caused from direct cached-extent evidence; correction implemented and automated tests pass; runtime retest pending.
- FG-off requirement: retained log violates it; repeat with FG disabled before evaluating remaining flicker.
- Cloud compositing: confirmed architectural blocker for the single-hook Approach A. Do not promote to Phase 4 or claim cloud correctness until a separate approach is approved and validated.
