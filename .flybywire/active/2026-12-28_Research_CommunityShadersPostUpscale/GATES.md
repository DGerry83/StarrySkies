# Frozen Gates: Community Shaders Post-Upscale Phase 1
## Date Frozen: 2026-12-30T10:00:12-05:00
## Session: `.flybywire/active/2026-12-28_Research_CommunityShadersPostUpscale`
## Frozen By: User approval to proceed; implementation lead recorded the criteria

**GATES.md is frozen.**

| Gate ID | Criterion | Evidence Required | Verdict |
|---------|-----------|-------------------|---------|
| G1 | The implementation uses only the Phase 0 OG site: call RVA `0x28571AF`, target RVA `0x27D9E70`, exact original bytes `E8 BC 2C F8 FF`, five-argument `void` forwarding, and OG-only admission; AE/NG perform no native operation | Static assertions and focused RuntimeSupport/PostUpscaleRenderHook tests | PENDING |
| G2 | Installation accepts the exact engine call or a validated executable foreign target outside engine `.text`; direct rel32 and in-range absolute-jump island paths succeed; malformed/wrong/nonexecutable targets and every allocation/read/write/protect/flush failure fail closed with tested rollback and resource cleanup/retry | Focused test output and scoped source audit | PENDING |
| G3 | The actual detour forwards all five arguments and invokes the saved original/foreign target exactly once, with optional callback-before-original ordering and zero steady-state allocation | Focused pass-through and allocation-loop tests | PENDING |
| G4 | Owned-outer shutdown restores exact original bytes/protection and releases owned memory; later-CS-wrapper shutdown preserves the foreign patch, retains a working pass-through, suppresses stale callbacks/diagnostics, rejects registration, never frees retained memory, and is idempotent | Focused lifecycle/chain tests and scoped source audit | PENDING |
| G5 | Composition registers before installation, installs during plugin load before CS `PostPostLoad`, logs at most four bounded invocation/caller transitions, performs no deferred rendering, and shuts down the new hook before type-5/backend teardown | Composition source audit and runtime logs | PENDING |
| G6 | Standard RelWithDebInfo build, post-build COFF exports/OG/AE metadata verifier, and complete CTest suite pass on the deliverable | Build, verifier, and CTest raw results | PENDING |
| G7 | OG runtime pass-through preserves imagespace output with CS off, CS on/upscaling off, and available CS FSR/DLSS; bounded logs establish caller/thread behavior and CS resolve → Starry Skies pass-through → original imagespace ordering without fallback or repeated log flooding | User runtime review plus preserved Starry Skies/CS logs; RenderDoc optional | PENDING |
| G8 | Phase 1 changes no public settings, persistence/catalog schemas, translations, shaders, pending-frame policy, or deferred star scheduling; unrelated worktree files remain untouched | Scoped diff/status audit | PENDING |

**Session Verdict**: PENDING — recorded in a separate Phase 1 report after all gates have evidence; frozen criteria/verdicts in this file are not edited.
