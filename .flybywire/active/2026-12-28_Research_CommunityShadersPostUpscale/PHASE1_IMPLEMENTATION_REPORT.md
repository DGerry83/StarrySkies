# Phase 1 Implementation Report: OG Post-Upscale Pass-Through Hook

## Date: 2026-12-30

## Scope and verdict

Implemented the frozen C01 contract for an OG-only `RenderEffectRange` pass-through. The detour performs bounded diagnostics and invokes the saved original/foreign target exactly once. It does not schedule or render deferred stars, consume the vanilla sphere, access D3D targets, or change public data/settings/shaders.

**Automated implementation gates G1–G6 and scope gate G8: PASS. Runtime gate G7 subsequently passed; see `OG_PHASE1_PASS_THROUGH_RUNTIME_VALIDATION.md`. Phase 1 is complete with session verdict CONTINUE.**

## Implementation evidence

- New `src/Infrastructure/F4SE/PostUpscaleRenderHook.{h,cpp}` uses call RVA `0x28571AF`, original target RVA `0x27D9E70`, exact original bytes `E8 BC 2C F8 FF`, and the verified five-argument `void` ABI.
- `RuntimeSupportResult::CanInstallPostUpscaleHook()` admits only OG 1.10.163 in `Initializing`; AE/NG/other states perform no operation.
- Installation accepts the exact engine target or an executable foreign target outside engine `.text`. Direct rel32 is range-checked; an in-range 14-byte `FF 25` absolute-jump island is allocated/written/flushed when needed.
- Protected call-site writes, instruction-cache flushes, original protection restoration, rollback, failed-free tracking, and retry are implemented.
- Callback/diagnostic registration is allowed only before installation. Terminal shutdown disables callbacks before site inspection.
- Owned-outer shutdown restores the exact original five bytes and protection before freeing an island. A later outer CS/foreign wrapper is preserved; the detour and any island remain as a callback-disabled pass-through for the session.
- `Composition::Initialize` installs during plugin load before CS `PostPostLoad`; install failure leaves existing type-5 rendering active. `Composition::Shutdown` runs the new shutdown before type-5/backend teardown.
- Diagnostics are limited to first invocation and caller changes, hard-capped at four. They report sequence, thread, caller address, whether the caller is the original continuation, and whether it lies in engine `.text`.

## Focused verification

Direct focused result:

```text
PostUpscaleRenderHookTests cases=8 checks=172 failures=0
PASS: PostUpscaleRenderHookTests
```

Coverage includes:

- exact constants, rel32 boundaries, call/island builders;
- OG-only admission, invalid operations, null module base, read/opcode/wrong/nonexecutable-target rejection;
- direct engine and island/foreign installation;
- allocation/range/branch-write/branch-flush/call-protect/call-write/call-flush/protection-restore failures;
- rollback failure, cleanup-free failure, and retry;
- shutdown read/malformed/protect/write/flush/protection/free failures and retry;
- actual detour callback-before-original ordering and full argument forwarding;
- zero heap allocation across 200 steady-state detour calls;
- simulated later-CS-wrapper shutdown preserving its exact patch, retaining original-once forwarding after shutdown, suppressing stale callback/diagnostics, rejecting registration, and idempotent repeated shutdown.

The first focused compile found only a test mock scoping error. The first executable run found two incorrect test boundary values that were actually within rel32 range; both test values were corrected. No production hook defect was implicated by those iterations.

## Standard build and tests

- Standard `cmake --build --preset windows-msvc-release`: PASS with the new DLL and test target.
- Independent `tools/verify_plugin.py`: PASS; exports `F4SEPlugin_Query`, `F4SEPlugin_Load`, `F4SEPlugin_Version`; metadata version `1.0.1.0`; compatible OG `1.10.163` and AE `1.11.240`.
- Full CTest: **35/35 PASS**, zero failures, **11.29 seconds** (CTest-reported total; command wall time 11.458 seconds).
- Scoped `git diff --check`: PASS; only LF/CRLF conversion notices from the existing Git configuration.

## Deployment evidence

- Built DLL: `build/windows-msvc-release/bin/RelWithDebInfo/StarrySkies.dll`
- Staged OG development DLL: `dist/StarrySkies-DEV/F4SE/Plugins/StarrySkies.dll`
- Built/staged SHA-256: `8cc9ef7cfffff55c034b0cc1b966711f7cbc14f85964d04b217b58595c64e8bc`
- Staged DLL exports and packed OG/AE metadata: PASS.

## Frozen gate verdicts

| Gate | Verdict | Evidence |
|---|---|---|
| G1 — exact OG site/ABI/admission | PASS | Static assertions and RuntimeSupport/focused tests |
| G2 — validated install, direct/island, rollback/cleanup | PASS | 172 focused checks and source audit |
| G3 — actual detour forwarding/original-once/zero allocation | PASS | Callable-spy and 200-call allocation loop |
| G4 — owned/chained shutdown safety | PASS | Owned failure/retry and simulated CS-wrapper tests |
| G5 — Composition ordering/bounded diagnostics/no deferred rendering | PASS (static) | Composition/source audit; runtime log portion remains under G7 |
| G6 — standard build/verifier/full CTest | PASS | 35/35 and metadata results above |
| G7 — OG CS off/unscaled/available-provider runtime | PASS | User configuration review plus `OG_PHASE1_PASS_THROUGH_RUNTIME_VALIDATION.md` and preserved FSR logs |
| G8 — scope preservation | PASS | No settings/schema/translation/shader/pending-frame/deferred-render changes; unrelated untracked crash/media paths untouched |

## Runtime closure

The user passed all requested configurations with unchanged pass-through output. Preserved FSR logs establish CS's explicit chain through the exact Starry Skies island, foreign-caller invocation on the eligible render thread, successful 400,000-star rendering, and one bounded diagnostic. The retained launch had FG eligible/active and DLSS unavailable on AMD; earlier requested FG-off cases are accepted from the user's report. See `OG_PHASE1_PASS_THROUGH_RUNTIME_VALIDATION.md` for the evidence boundaries and raw-log hashes.

No post-upscale visual improvement was expected in Phase 1 because deferred star rendering remains disabled until Phases 2–3.
