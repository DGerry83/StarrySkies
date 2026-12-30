# Frozen Gates: Community Shaders Post-Upscale Phase 3 Integration
## Date Frozen: 2026-12-30T10:56:22-05:00
## Session: `.flybywire/active/2026-12-30_CommunityShadersPostUpscale_Phase3Integration`
## Frozen By: User approval to proceed; implementation lead recorded the criteria

**GATES.md is frozen.**

| Gate ID | Criterion | Evidence Required | Verdict |
|---------|-----------|-------------------|---------|
| G1 | Deferred scheduling requires OG, ready hook/callback, observed CS, valid prepared frame, active published catalog, nonzero engine frame/thread, output extent, current render extent no larger than and smaller in at least one axis than output, and no latch/shutdown; every other case preserves immediate rendering/fallback | Coordinator tests and Composition source audit | PENDING |
| G2 | An armed frame owns only value data, consumes vanilla only for armed/already-pending scheduling, and produces exactly one deferred render attempt; same-frame reschedule/repeated callback causes no double draw; stale and never-completed pending are cleared | Fake hook/reader/backend integration tests and counters | PENDING |
| G3 | Callback refreshes current logical views/resolution before rendering, verifies recorded thread, updates `LastStarFrame`, calls the same prepared-frame render tail as immediate mode, and records output/fallback dimensions, ratios, actual formats/extents, and viewport | Source audit, focused tests, and bounded OG runtime logs | PENDING |
| G4 | Wrong-thread, refresh, or render failure clears pending and permanently latches deferral off for the session; later eligible frames render immediately, no saved pass is replayed, and shutdown clears pending/disables callbacks before hook/backend teardown | Failure/latch/shutdown tests and runtime/source audit | PENDING |
| G5 | Diagnostics use fixed counters and bounded one-shot/transition logs with scheduled/deferred frame identity, thread, dimensions, selected mode, success/failure/stale/cancelled counts, and latch state; zero steady-state coordinator allocation and no recurring readback or per-frame formatted logging | Allocation/integration tests and source/runtime log audit | PENDING |
| G6 | Standard RelWithDebInfo build, exports/OG/AE metadata verifier, and complete CTest suite pass; `D3D11StarRenderer`, shaders, public settings/schemas/translations/catalogs, and CS remain unchanged | Raw build/verifier/CTest output and scoped diff | PENDING |
| G7 | Built/staged DLLs match and staged verifier passes; OG FSR FG-off runtime logs show one output-size MRT star draw at the post-resolve/pre-imagespace seam with valid targets/thread and no duplicate/stale/latch, while CS-off/unscaled immediate rendering remains functional | Hash/verifier output, preserved logs, and user runtime checkpoint | PENDING |

**Session Verdict**: PENDING — final verdicts are recorded separately without editing these frozen criteria.
