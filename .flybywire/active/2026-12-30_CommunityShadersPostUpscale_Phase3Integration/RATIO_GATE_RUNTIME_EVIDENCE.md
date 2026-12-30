# Phase 3 Ratio-Gate Runtime Evidence

## Date: 2026-12-30
## Result: Heading/flicker correction PASS; Smooth bloom and CS-off parity pending

User report:

> Heading and rapid flickering resolved.  I *think* the soft bloom path might not be working at all but that's harder to tell.  I will have to test back-to-back against a load without CS to test rendering parity overall though.

The ratio-matched world-view correction is accepted by the user for heading and rapid flickering. Phase 3 is still not promoted because cloud ordering and rendering parity remain open.

## Preserved logs

- `OG_PHASE3_RATIO_GATE_SUCCESS_STARRYSKIES.log`
- `OG_PHASE3_RATIO_GATE_SUCCESS_COMMUNITY_SHADERS.log`
- Tested DLL SHA-256: `2e8ded9cb45e05e5a12eea5a12719bd9f2f50d1343fa1547ca257b304cdfe9ad`.

## Direct runtime evidence

The unit-ratio secondary view was rejected as intended:

```text
ratio-mismatched star pass kept immediate ... cached=1024x1024 output=2560x1440 ratios=1x1
```

Successful world deferral began with non-unit matching ratios:

```text
deferred scheduled ... cached=853x480 output=2560x1440 ratios=0.33320314x0.33333334
deferred rendered ... mode=1 cached=853x480 active=2560x1440 ... format=26 ... format=34 ... viewport=2560x1440 ... didDraw=true
```

Later transitions include `1706×960` and `1505×847` cached world extents. The last transition record reports:

```text
scheduled=1398 deferred=1398 succeeded=1398 failed=0 stale=0 cancelled=0 latch=false
```

Thus the run demonstrates sustained exactly-once scheduled/deferred accounting, full-size scene/motion/depth output, changing camera-correct world views, and no failure/stale/latch. The user independently confirms heading and rapid flickering are resolved.

The CS startup line reports `SR=0` and `FG eligible=false`; FSR is resident/active/supported, and later non-unit ratios plus successful deferred output prove that upscaling was subsequently active during the tested world frames. FG remained ineligible/off.

## Smooth bloom evidence boundary

No `[Bloom] smooth pyramid failed` or `smooth resolve failed` message appears. However, Phase 3 logs successful pyramid execution only indirectly through the absence of errors; there is no Smooth success counter/log. Therefore:

- Smooth execution is **not proven** by this log.
- A Smooth failure is **not established** either.
- User visual A/B against CS-off is required before changing bloom code.

The deferred star draw occurs before the original imagespace chain, and the refreshed `LastStarFrame` is full-size. SmoothQuarter still consumes logical BrightPass target `0x44` before original Blur15. This is the intended ordering, pending visual confirmation.

## Matched parity protocol

Use the same save, camera, game time, weather, catalog, exposure, size mode/sigma, and output resolution for CS-off native and FSR deferred runs. Compare Original and Smooth at EV5 and EV8, including stationary and slow camera motion. Keep the cloud issue separate by using a clear-sky scene for bloom parity.

If Smooth differs or appears absent, preserve both logs and the exact settings/scene. A bounded Smooth success/resolve diagnostic can then be added to distinguish non-invocation from a visually equivalent pipeline.
