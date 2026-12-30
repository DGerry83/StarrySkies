# Community Shaders Upscaling Follow-Up

## Status

**Phase 3 technical/runtime gates and the option-1 cloud visual gate pass.** CS owns a generic callback and vanilla-cloud transmittance mask with no Starry Skies code or dependency. Starry Skies dynamically registers, consumes the pending frame in the outer callback, applies active-rectangle cloud attenuation, and prevents the inner hook from double drawing. Full CS verification and Starry Skies **38/38** suites pass, including focused ABI and real-WARP cloud cases. Runtime logs show **1546 scheduled/deferred/succeeded with zero failure/stale/cancel/latch**; user confirms crisp stars and correct cloud extinction/occlusion with upscaling off and across tested modes. Both MO2 development deployments are staged. CS commit `90f300e479c3c710b4f3b7fc1d65ac535fe2dda0` is pushed to DGFork for owner discussion; no upstream PR has been opened. Starry Skies 1.1.0 adds default-off diagnostic logging and remains unpublished until the CS PR merges and its update reaches Nexus.

OG Ghidra identity/bytes and the machine-matched F4 decompilation establish call site VA `0x1428571AF` (RVA `0x28571AF`), bytes `E8 BC 2C F8 FF`, target `0x1427D9E70`, and the five-argument `void` Microsoft x64 signature. The updated CS checkout at `4868b3d932fd77df94de10aef9d3072b7045e491` retains the post-resolve saved-target call and foreign-hook chaining. Thread identity, live chain order, target views, output dimensions, and exactly-once behavior remain runtime gates. Evidence: `.flybywire/active/2026-12-28_Research_CommunityShadersPostUpscale/OG_POST_UPSCALE_NATIVE_EVIDENCE.md`.

Research artifacts: `.flybywire/active/2026-12-28_Research_CommunityShadersPostUpscale/` (`DISCOVERY_REPORT.md`, `RESEARCH_SYNTHESIS.md`, `OPTIONS_ANALYSIS.md`, `ARCHITECTURAL_CONSTRAINTS.md`, `IMPLEMENTATION_ROADMAP.md`, and `OG_POST_UPSCALE_NATIVE_EVIDENCE.md`). The original research examined CS `9e7422aeac53bd62abe56ca378fcf46ab2ac0a98`; Phase 0 revalidated the critical anchor, thunk, resolver, lifecycle, and trampoline behavior at updated revision `4868b3d932fd77df94de10aef9d3072b7045e491`.

## Runtime evidence

- OG 1.10.163 + Community Shaders: ordinary star rendering, controls, and frame generation work. Upscaling functions but produces a visibly low-resolution/poorly reconstructed starfield.
- AE 1.11.240 + Community Shaders: user reports the same results. Everything tested works except upscaled visual quality.
- Baseline OG/AE rendering without Community Shaders remains verified and is the release reference.
- FSR/DLSS RenderDoc captures are unavailable. CS explicitly warns that upscaling/FG captures may be incompatible, so RenderDoc is optional rather than a validation gate.

## Source-derived candidate

1. Install the Starry Skies wrapper during plugin load. CS installs temporal hooks later at `PostPostLoad` and chains through the prior call target, producing `ResolveSceneBeforeImagespace → Starry Skies → original RenderEffectRange`.
2. At that seam, CS publishes full-size linear pre-tonemap `R11G11B10_FLOAT` scene color and resolves full-extent main depth and motion targets. Reuse the existing depth-tested scene+motion splat renderer with refreshed logical views and output dimensions.
3. The seam remains before vanilla/Smooth bloom, tonemapping, LUT, ReShade, and UI. Late star vectors do not affect the SR resolve that has already completed.
4. CS captures FG shared depth/motion before SR but HUD-less color after imagespace. FG coherence therefore needs separate visual evaluation and may require a minimal late shared-input refresh in CS.
5. Validate through CS frozen input/output/FG previews, telemetry, bounded Starry Skies runtime diagnostics, matched visual A/B tests, and asynchronous GPU timing. Targeted user-triggered readback is reserved for unresolved questions.

## Remaining verification questions

1. Verify OG and AE call-site bytes, signature, thread, foreign-hook chain, and chain-aware shutdown in the correct native analysis contexts.
2. Prove exactly-once pending-frame behavior, output/render-size selection, target formats, viewport, and render-thread identity at runtime.
3. Compare skyline occlusion and halos with CS's bilinear-upscaled depth; test static and moving cameras.
4. Test FSR and DLSS separately, including provider/spatial fallback, resolution transitions, Original/Smooth bloom, and representative catalogs.
5. Evaluate FG with CS HUD-less/conditioned-motion/final previews. Discuss a small versioned CS interop change only if direct evidence requires explicit late shared depth/motion ordering.
6. Measure output-size GPU cost and keep the existing immediate path for CS-off/unscaled rendering and unsupported configurations.

## Release guidance

Document that upscaled starfield quality is currently poor on OG and AE with Community Shaders. Frame generation and the other tested Community Shaders features are compatible. Upscaling quality is a known limitation, not a release blocker.
