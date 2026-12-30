# Frozen Gates: Community Shaders Post-Upscale Phase 2 Policy
## Date Frozen: 2026-12-30T10:43:46-05:00
## Session: `.flybywire/active/2026-12-30_CommunityShadersPostUpscale_Phase2Policy`
## Frozen By: User approval to proceed; implementation lead recorded the criteria

**GATES.md is frozen.**

| Gate ID | Criterion | Evidence Required | Verdict |
|---------|-----------|-------------------|---------|
| G1 | Pending state value-copies `EngineFrame`, stores engine `frameCount` separately from hook sequence and thread ID, arms only valid/current identified frames, consumes at most once, clears on stale/wrong-thread/fallback/shutdown paths, rejects post-shutdown arming, retains no scheduler pointers, and allocates zero in a measured loop | Focused pending tests and source/type audit | PENDING |
| G2 | Resolution policy selects full output only with finite unit ratios and valid matching full-size allocations; scaled finite ratios in `(0,1)` select the truncation-matched cached render viewport; all wrong formats, missing depth, zero/mismatched extents, nonfinite/invalid ratios/viewports, and cached-size mismatches fail closed | Focused resolution matrix | PENDING |
| G3 | Refresh helper validates expected/current engine frame, re-resolves logical scene/motion/depth borrowed views without COM ownership, reads `R11G11B10_FLOAT`/`R16G16_FLOAT`/depth actual texture descriptions, balances temporary COM references, and applies output/fallback state while preserving cached transforms/matrices/sequence | Injected reader tests plus real-WARP description/refcount tests | PENDING |
| G4 | Phase 2 adds no Composition activation, deferred scheduling/draw, vanilla-sphere consumption, D3D global-state mutation, public setting/schema/translation/catalog/shader change, CS modification, or second device/context | Scoped diff/source audit | PENDING |
| G5 | Standard RelWithDebInfo DLL build, exports/OG/AE metadata verifier, focused tests, and complete CTest suite pass on the deliverable | Raw build/verifier/CTest output | PENDING |
| G6 | Built and staged development DLLs match, staged verifier passes, and handoff/progress/roadmap record Phase 2 evidence and disabled-activation boundary | Hash/verifier output and documentation audit | PENDING |

**Session Verdict**: PENDING — final verdicts are recorded in a separate Phase 2 report without editing these frozen criteria.
