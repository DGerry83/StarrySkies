# FG-Off / Unit-Ratio Follow-Up Investigation

## Date: 2026-12-30

The user repeated the test with frame generation disabled and reported exactly the same flickering and fixed-heading appearance. The retained log confirms `FG=1 eligible=false`, so FG is not the remaining cause. It also reports `SR=0` and unit dynamic ratios, so that launch does not establish FSR-active behavior.

Raw logs:

- `OG_PHASE3_FG_OFF_RATIO1_STARRYSKIES.log`
- `OG_PHASE3_FG_OFF_RATIO1_COMMUNITY_SHADERS.log`

## New evidence

The corrected post-callback gate was active, but the bad view still armed:

```text
[PostUpscale] deferred scheduled engineFrame=83055 ... cached=1024x1024 output=2560x1440 ratios=1x1
[PostUpscale] deferred rendered engineFrame=83055 ... mode=1 cached=1024x1024 active=2560x1440 ... depthRange=0..1 ... stale=0 ... latch=false
```

This proves the square secondary view can arrive **before** that engine frame's callback. The callback-phase check alone therefore cannot identify the world view. At unit ratios no true world-upscale pass should defer, yet the old extent-only comparison treated `1024×1024 < 2560×1440` as scaled.

## Ratio-matched world-view gate

Scheduling now requires:

1. finite dynamic width/height ratios in `(0,1]`;
2. at least one ratio strictly below `1`;
3. output dimensions scaled by those exact ratios using the shared float-product truncation helper;
4. cached frame dimensions exactly equal to the scaled extents;
5. all prior runtime/hook/catalog/thread/latch/pre-callback conditions.

Examples:

- `2560×1440`, ratios `0.5×0.5`, cached `1280×720`: eligible if other gates pass.
- `2560×1440`, ratios `1×1`, cached `1024×1024`: immediate.
- `2560×1440`, ratios `0.75×0.5`, cached `1280×720`: immediate because width does not match `1920`.

`PostUpscaleResolutionPolicy::TryScaleExtent` is now shared by scheduling and refresh rather than duplicating rounding rules. Composition adds a one-shot `ratio-mismatched star pass kept immediate` diagnostic for runtime proof.

## Verification

- Coordinator: **6 cases, 49 checks, 0 failures**.
- Frame policy/reader: **7 cases, 98 checks, 0 failures**.
- Full CTest: **37/37 PASS in 13.09 seconds**.
- Standard build and independent exports/version verifier: PASS.
- Built/staged SHA-256: `2e8ded9cb45e05e5a12eea5a12719bd9f2f50d1343fa1547ca257b304cdfe9ad`.
- Staged verifier: PASS.

New regressions cover unit-ratio square views, unit-ratio unscaled frames, cached/live-ratio mismatches, zero/nonfinite/greater-than-one ratios, post-callback secondary views, and continued valid scaled-world deferral.

## Remaining checkpoint

Repeat with **FSR explicitly active and FG off**. Expected world scheduling should show non-unit ratios and a matching cached extent; square/unit-ratio secondary views should produce the bounded immediate diagnostic instead of a deferred draw. The cloud-order architecture blocker documented in `RUNTIME_FAILURE_INVESTIGATION.md` remains separate and unresolved.
