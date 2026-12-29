# Phase 2 Progress Log: OG Loading-Screen First-Star-Pass Crash
## Date: 2026-12-29

## Scope

Implement only the frozen contract in `src/Composition.cpp`, `src/Infrastructure/Rendering/D3D11StateScope.cpp`, and `tests/Infrastructure.Tests/D3D11StateScopeTests.cpp`. Preserve public interfaces, persistent schemas, class-instance restoration, and all existing consumers.

## Mandatory Disagreements / Contract Review

No disagreement. The supplied RVA evidence localizes the reported crash before catalog rendering. The contract deliberately does not claim to explain the external origin of the invalid class-instance pointer; it removes the redundant diagnostic and simplifies the shared capture path while preserving state ownership. No Faster Shadows patch or special case is warranted by current evidence.

## Pre-Fix Baseline

- Exact 1.0.0 DLL SHA-256: `75d9618718fb1d9ed7049fcd1c7d9b60b54569bdf4737eec7468ffb23dc431b5`.
- `Infrastructure.D3D11StateScope` pre-fix focused CTest: PASS.
- Supplied crash RVA mapping and disassembly: see `INVESTIGATION_LOG.md`.

## Test-First Reproduction

After adding `TestSingleQueryShaderCapture` without changing production code, focused `Infrastructure.D3D11StateScope` failed as expected:

```text
FAIL: Capture performs exactly one VSGetShader and one PSGetShader
SUMMARY cases=10 checks=352 failures=1 snapshot_size=7984
0% tests passed, 1 tests failed out of 1
```

All other 351 checks passed, including dynamic class instances and reference balance. This confirms the new check distinguishes the old two-query implementation.

## Implementation

- `Composition.cpp`: removed `ReadFrameWithStateCheck`, both reader-state flags, the obsolete log field, and the unused state-scope include. `SetCallbacks` now receives a null frame-reader override, selecting `EngineFrameReader::Read` directly.
- `D3D11StateScope.cpp`: VS and PS each use one shader query with the shader output, fixed 256-entry class-instance array, and in/out count. Existing over-capacity cleanup is retained.
- `D3D11StateScopeTests.cpp`: added query count/output/array/capacity checks, removed obsolete shader pre/fill mismatch cases, and retained viewport/scissor mismatch and all consumer/refcount coverage.
- Source search confirms no remaining `ReadFrameWithStateCheck`, `ReaderStateChecked`, `ReaderStateEqual`, `readerStateEqual`, shader fill temporaries, or VS/PS pre-query overrides in production/current tests.

## Focused Verification

- Pre-fix new one-query check: `352 checks, 1 failure`; only the expected query-count check failed.
- Post-fix focused CTest: `Infrastructure.D3D11StateScope`, `Infrastructure.D3D11StarRenderer`, and `Infrastructure.D3D11SmoothBloomPipeline` all PASS, 3/3 in 2.98 s.
- Final direct state-scope output: `SUMMARY cases=10 checks=308 failures=0 snapshot_size=7984`; `MUTATION_CASES=30 DETECTED_BOTH=30`; `STEADY_STATE_NEW_CALLS=0`; `REF_MISMATCHES=0 TOTAL_REF_DELTA=0 CONTEXT_REFCOUNT_NOW=1`.

## Full Verification

- Standard Visual Studio RelWithDebInfo build: PASS.
- Post-build verifier: PASS; Query + Load + Version exports, plugin version 1.0.0.0, compatible versions 1.10.163 and 1.11.240.
- Full CTest: **34/34 PASS in 11.46 s**.
- Fixed DLL SHA-256: `51e9b6de8912ae5cf787c1f7260b41a0c33fb753dbbf3297f89d0dad8c2c11ef`.

## Runtime / Deployment

- Local OG development DLL staged at `dist/StarrySkies-DEV/F4SE/Plugins/StarrySkies.dll`; built/staged SHA-256 both `51e9b6de8912ae5cf787c1f7260b41a0c33fb753dbbf3297f89d0dad8c2c11ef`.
- G5 OG runtime: PENDING user loading-screen/visual verification with Faster Shadows enabled.
- Remote AE deployment completed through `tools/remote/deploy-starryskies-ae.ps1` using the documented NV-Remote profile credential for that session. Remote backup: `C:\AgentStaging\starryskies-backup-20261229-065632`; installed 19 files at `C:\Modding\MO2\mods\StarrySkies-DEV`; remote DLL SHA-256 matches fixed build `51E9B6DE8912AE5CF787C1F7260B41A0C33FB753DBBF3297F89D0DAD8C2C11EF`.
- G5 OG runtime: PASS. User repeated the requested dev test with stars/settings, Original/Smooth, and several save/load transitions. Fresh local `OG_RUNTIME.log` (06:59 launch) has `valid=true boundTargetsMatch=true`, no `readerStateEqual`, and 400000-star success after the known initial retry.
- G6 AE runtime: PASS. Fresh pulled `AE_RUNTIME.log` (07:09 launch) has `valid=true boundTargetsMatch=false` (the previously observed AE target diagnostic), no `readerStateEqual`, and 400000-star success after the known initial retry. F4SE loaded the plugin correctly; no new crash file was produced. Remote fixed DLL hash matches local.
- G1–G6 are PASS. G7 Phase 3 audit remains pending.
- Original reporter's exact loading-screen crash has not been locally reproduced; runtime verification must record that limitation.

## Phase 3 Audit

`AUDIT_REPORT.md` records **CONTINUE** with G1–G7 PASS. Frozen criteria/timestamp are unchanged. The final diff is scoped; no Core/Application/header/schema changes, layering violations, hot-path allocations, reference leaks, or consumer regressions were found. Similar-pattern sweep checked VS/PS symmetry, viewport/scissor intentional two-query behavior, custom frame-reader registrations, and all three state-scope consumers. Original intermittent reporter trigger remains explicitly unreproduced. Session is ready for hotfix/release planning.
