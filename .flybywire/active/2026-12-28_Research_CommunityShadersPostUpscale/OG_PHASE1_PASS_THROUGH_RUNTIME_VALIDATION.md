# OG Phase 1 Pass-Through Runtime Validation

## Date: 2026-12-30
## Gate: G7 — OG CS off/unscaled/available-provider runtime pass-through
## Verdict: PASS

The user completed the requested configuration tests and reported that every configuration worked and the retained FSR output looked the same as before. That is the expected Phase 1 result: the hook is a pass-through and deferred star rendering remains disabled.

User report preserved verbatim:

> Testing done - the only log you'll have are the most recent ones from the launch where I tested FSR upscaling enabled, tried different modes etc - looked the same as before.  All configurations worked.

## Configuration matrix

| Configuration | Result | Evidence boundary |
|---|---|---|
| OG, CS off | PASS | User runtime test; earlier log not retained |
| OG, CS on, upscaling off | PASS | User runtime test; earlier log not retained |
| OG, available FSR, requested FG-off matrix | PASS | User reports all requested configurations worked; earlier logs not retained |
| OG, retained FSR mode-switching launch | PASS | User visual review plus preserved Starry Skies/CS logs; this launch had FG eligible/active |
| OG, DLSS | Not available in retained session | CS reports AMD Radeon RX 6750 XT, DLSS feature missing/unavailable; FSR resident, active, and supported |

The retained FSR launch is direct chain/stability evidence. It is not represented as an FG-off log. The FG-off cases are accepted from the user's completed test report, with the stated absence of earlier logs. DLSS was not an available provider on this runtime, satisfying the frozen gate's available-provider wording without claiming DLSS execution.

## Tested artifact

- Runtime: OG 1.10.163.
- DLL: `dist/StarrySkies-DEV/F4SE/Plugins/StarrySkies.dll`.
- SHA-256: `8cc9ef7cfffff55c034b0cc1b966711f7cbc14f85964d04b217b58595c64e8bc`.
- CS runtime package in the retained log: `FO4CommunityShaders-v0.6.1-dev.300`.
- Adapter: AMD Radeon RX 6750 XT; output 2560×1440 in the recorded first frame.
- Catalog: 400,000 stars.

## Native installation and chain evidence

Starry Skies log lines 3–4:

```text
[PostUpscale] OG pass-through installed callSite=0x7FF68D6B71AF original=0x7FF68D639E70 foreign=false branchIsland=0x7FF60D6C0000
[PassThrough] type-5 hook installed for runtime family 0
```

The live OG base is `0x7FF68AE60000`: `base + 0x28571AF = 0x7FF68D6B71AF` and `base + 0x27D9E70 = 0x7FF68D639E70`. The DLL used the branch-island path and saved the expected engine target.

CS log lines 151–154:

```text
DrawWorld::Render_UI -> ImageSpaceManager::RenderEffectRange target 0x7ff60d6c0000 is already hooked by StarrySkies.dll. Chaining anyway
Hook installed on DrawWorld::Render_UI resolve call (pre-interface boundary)
[cs.feature.upscaling] Installed hooks
Temporal request frozen: SR=3 eligible=true, FG=1 eligible=true, HDR=false
```

The address CS identifies as Starry Skies exactly matches the Starry Skies branch island. This directly establishes installation order and CS's saved-target chaining at the intended call site.

## Invocation, ordering, and thread evidence

Starry Skies log line 142:

```text
[PostUpscale] first invocation sequence=1 thread=17252 caller=0x7FFE399AB5D5 continuation=false engineText=false
```

This proves that the Starry Skies detour was reached through a foreign caller rather than the original engine continuation. Combined with CS's explicit chain record and the CS thunk's source order (`ResolveSceneBeforeImagespace()` before saved `func`), this establishes `CS resolve → Starry Skies pass-through → original imagespace` for the running chain.

The same thread `17252` appears for:

- post-upscale installation and first invocation;
- first type-5 dispatch and first eligible star pass;
- valid first frame/target snapshot;
- successful 400,000-star catalog draw.

The first post-upscale invocation occurs at 10:31:40.912. The successful catalog draw follows at 10:31:41.721 with `catalogStars=400000 instances=400000 didDraw=true uploaded=true`.

There is one known initial catalog render retry at 10:31:40.921, followed by the successful 400,000-star draw. No persistent Starry Skies fallback or post-upscale install/invocation failure appears in the retained log.

## Bounded diagnostics and visual result

- Exactly one `[PostUpscale] first invocation` record appears in the complete retained Starry Skies log.
- No `[PostUpscale] caller changed` flood, install failure, shutdown failure, or retained-chain error appears.
- The user tried multiple FSR modes and reports the output looked the same as before.
- All tested configurations worked, satisfying the pass-through visual/stability gate. No improved post-upscale star quality is claimed in Phase 1.

## Preserved raw logs

| File | SHA-256 |
|---|---|
| `OG_PHASE1_FSR_STARRYSKIES.log` | `1f6f8e923918774197c5e441a5a9e5a0ed7030f2fd3e0b20584f6627796e1be0` |
| `OG_PHASE1_FSR_COMMUNITY_SHADERS.log` | `f021b0f2717421a48bf14bc1149022d0ca4805124deb206b1ce5164be5f22868` |

The CS log also records FSR upscaling resource/shader initialization and clean game quitting. Its unrelated feature warnings are not attributed to Starry Skies.

## Final Phase 1 gate result

- G1–G6 and G8: PASS per `PHASE1_IMPLEMENTATION_REPORT.md`.
- G7: PASS per the user configuration review and retained chain/thread/FSR evidence above.
- **Phase 1 session verdict: CONTINUE.**
- Next gated work: Phase 2 pending-frame and output/render-size selection policy, with deferred rendering still disabled. Approval to enter Phase 2 is a separate checkpoint.
