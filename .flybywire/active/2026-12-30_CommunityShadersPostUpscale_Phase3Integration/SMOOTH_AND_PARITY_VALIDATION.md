# Phase 3 Smooth Bloom and Rendering Parity Validation

## Date: 2026-12-30
## Result: PASS — user visual acceptance

User confirmation preserved verbatim:

> With a better view and different weather, I can confirm A) soft bloom is working and B) visual parity is good.

This resolves the prior Smooth bloom uncertainty and completes the matched CS-off/FSR rendering-parity review. Together with the sustained ratio-gate log evidence, it closes Phase 3's technical/runtime gates:

- correct camera heading and no rapid flicker;
- ratio-matched world-view scheduling with secondary views immediate;
- exactly-once full-size scene/motion/depth rendering;
- sustained counters with no failure/stale/cancellation/latch;
- Original and Smooth bloom operation;
- user-reviewed visual parity against CS-off rendering.

## Evidence boundary

This is direct user visual acceptance from a better view and different weather. It supersedes the earlier uncertain Smooth observation. No bloom code change is needed.

The previously demonstrated cloud-order issue remains a separate architecture limitation. This confirmation is not interpreted as proof that the alpha-cloud ordering defect is fixed; no cloud-order code changed. Phase 4/promotion remains held until that issue has an approved implementation or documented fallback decision.

## Recommended next decision

The recommended cloud-correct path is a versioned CS pre-cloud resolve/callback:

```text
world sky -> CS resolve -> output-size stars -> output-size clouds -> imagespace
```

It requires guarded later resolve and explicit reactive/FG ordering review. Conservative alternatives are immediate pre-upscale stars for visible clouds or a cloud-aware private composite with a real transmittance source.
