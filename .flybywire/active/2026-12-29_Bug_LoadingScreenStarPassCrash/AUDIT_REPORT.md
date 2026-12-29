# Audit Report: OG Loading-Screen First-Star-Pass Crash
## Date: 2026-12-29
## Type: Bugfix

### Gate Verdicts

| Gate ID | Criterion | Verdict | Evidence |
|---|---|---|---|
| G1 | Remove first-eligible D3D state diagnostic and use the default frame reader | PASS | `Composition.cpp` no longer contains `ReadFrameWithStateCheck`, reader-state flags, or `readerStateEqual`; `SetCallbacks(&ReportDiagnostic, &ReportFrame, nullptr)` selects `EngineFrameReader::Read`. |
| G2 | One VS/PS shader query with fixed class-instance arrays, capacity checks, and exact reference ownership | PASS | Test-first result on old code: `352 checks, 1 failure` at the intended query-count expectation. Fixed real-WARP result: `10 cases, 308 checks, 0 failures`; one-query/output/array/capacity checks pass; `REF_MISMATCHES=0 TOTAL_REF_DELTA=0`. |
| G3 | Preserve supported state/failure semantics and all state-scope consumers | PASS | Focused CTest 3/3 PASS: `Infrastructure.D3D11StateScope`, `Infrastructure.D3D11StarRenderer`, `Infrastructure.D3D11SmoothBloomPipeline`; 30/30 mutations detected; viewport/scissor mismatch and no-partial-restore tests pass. |
| G4 | Standard build, verifier, full suite, and compatibility metadata | PASS | RelWithDebInfo build PASS; Query + Load + Version and OG 1.10.163/AE 1.11.240 metadata PASS; **34/34 CTest targets PASS in 11.46 s**. |
| G5 | OG Faster Shadows loading and visual/runtime verification | PASS | User completed repeated save/load, settings, and Original/Smooth checks. `OG_RUNTIME.log` uses the fixed path (`valid=true boundTargetsMatch=true`, no `readerStateEqual`) and reaches 400000-star rendering. |
| G6 | AE shared-code runtime verification and matching remote deployment | PASS | `AE_RUNTIME.log` uses the fixed path (no `readerStateEqual`) and reaches 400000-star rendering. No new crash file; F4SE loaded the plugin. Remote DLL hash matches local fixed build. |
| G7 | Scoped diff, invariants, similar-pattern sweep, and documented residual limitation | PASS | This audit; no unscoped production/interface/schema changes, no allocation/refcount regression, PS mirrors VS, all consumers checked, and the unreproduced original trigger is recorded below. |

### Session Verdict

- **Verdict**: CONTINUE
- **Reason**: G1–G7 PASS. The reported Starry Skies diagnostic call path is removed, shared state capture is simplified, automated/reference checks pass, and OG/AE dev runtime logs confirm the fixed code path with normal catalog rendering.

### Frozen Gates Integrity

- [x] `GATES.md` existed and was frozen at `2026-12-29T06:33:36-05:00` before implementation.
- [x] Freeze timestamp and every G1–G7 criterion are unchanged in `git diff 14df9e0..HEAD`.
- [x] Only gate verdicts/evidence and session status were updated.
- [x] No post-freeze scope narrowing or criterion relaxation detected.

### Invariant Check Results

- [x] Public interfaces preserved: no header file changed; `SetCallbacks`, `EngineFrameReader`, `D3D11StateSnapshot`, `D3D11StateScope`, and `IRenderBackend` signatures remain intact.
- [x] Shared state shape stable: `D3D11StateSnapshot` layout is unchanged; direct test reports `snapshot_size=7984`, matching the pre-fix test output.
- [x] Runtime compatibility preserved: plugin metadata remains 1.0.0.0 with OG 1.10.163 and AE 1.11.240 support.
- [x] No persistent migration: no Core, Application, asset, catalog, translation, settings, or schema file changed.
- [x] Minimal scope: production changes are limited to `src/Composition.cpp` and `src/Infrastructure/Rendering/D3D11StateScope.cpp`; tests remain in the existing state-scope target.
- [x] Layering preserved: no Core/Application edits or new dependency; D3D changes remain in Infrastructure.
- [x] VS/PS symmetry: both stages use the same one-query pattern and `MaxClassInstancesPerStage` capacity guard.
- [x] Resource symmetry: successful and partial captures release acquired references; direct WARP tests report zero reference mismatches/delta and unchanged context refcount.
- [x] Hot-path behavior: no new allocation, I/O, logging loop, hook, global OS mutation, or dependency. Direct test reports `STEADY_STATE_NEW_CALLS=0`.
- [x] State coverage: VS/PS class instances, viewport/scissor, forbidden Get exclusion, and no-partial-restore behavior remain covered.
- [x] Documentation: investigation, phase progress, frozen gates, runtime logs, handoff, and chronological project log record the result and limitation.

### Principles / Anti-Patterns Check

- **Single Responsibility**: `D3D11StateSnapshot` still owns the supported state subset; `D3D11StateScope` still provides RAII restoration; Composition no longer mixes a one-time D3D comparison into frame reading.
- **Separation of Concerns / Dependency Inversion**: existing interfaces and dependency direction are unchanged.
- **Open/Closed and Composition Over Inheritance**: no inheritance or new extension framework introduced.
- **Encapsulation / Loose Coupling**: snapshot internals remain private; no CS/Faster Shadows coupling added.
- **KISS / Minimal Change**: the fix removes 26 net production lines and obsolete temporary query state rather than adding pointer-validation workarounds.
- **Explicit Over Implicit**: fixed array capacity uses the existing named constant; the null frame-reader override explicitly selects the hook's default reader.
- **No detected anti-patterns**: no god class, global mutable-state addition, magic-number introduction, callback expansion, or leaking abstraction.

### Bugfix Verification

- **Root cause addressed**: the exact reported `ReadFrameWithStateCheck -> D3D11StateSnapshot::Release -> VsClassInstances_` call path no longer exists in release code.
- **Before evidence**: exact 1.0.0 DLL/PDB symbolization and disassembly localized RVA `0x18401`; the new one-query test failed against the old implementation at only the intended expectation.
- **After evidence**: diagnostic identifiers are absent; 308 focused checks, all three D3D consumer tests, and all 34 CTest targets pass.
- **Runtime evidence**: OG and AE logs omit `readerStateEqual` and render 400000 stars after the known initial catalog retry. User confirmed save/load, settings, Original/Smooth, OG, and AE operation.
- **Original-trigger limitation**: the reporter's exact loading-screen CTD was not locally reproduced. Verification proves removal of the reported path and successful OG/AE regression runs; it does not claim a controlled reproduction of the original intermittent state.
- **Faster Shadows**: no special-case patch was added. OG requested runtime testing passed with it enabled.
- **Pre-existing messages**: both logs contain the known initial code-1 catalog retry followed by successful rendering; AE retains its previously observed `boundTargetsMatch=false` diagnostic. Neither is a new persistent failure.

### Similar Bugs Sweep

- **Pattern searched**: two-stage shader count/fill queries, temporary fill shader references, custom frame-reader overrides, and all D3D11 state-scope consumers.
- **Files checked**: `src/Composition.cpp`, `src/Infrastructure/Rendering/D3D11StateScope.cpp`, `src/Infrastructure/F4SE/StarRenderHook.*`, `src/Infrastructure/Rendering/D3D11StarRenderer.cpp`, `src/Infrastructure/Rendering/D3D11SmoothBloomPipeline.cpp`, and `tests/Infrastructure.Tests/D3D11StateScopeTests.cpp`.
- **Findings**: production has exactly one `VSGetShader` and one `PSGetShader`, both in the shared snapshot. No old diagnostic/fill-query identifiers remain. Viewport/scissor retain their two-query pattern intentionally for non-COM dynamic arrays and their mismatch tests pass. Production consumers are one star-renderer scope and two Smooth bloom scopes; their existing focused targets pass.
- **No additional unscoped defect was changed.**

### Violations Found

None.

### Deliverable Identity

- Fixed DLL SHA-256: `51e9b6de8912ae5cf787c1f7260b41a0c33fb753dbbf3297f89d0dad8c2c11ef`.
- Local build and OG dev staging match that hash.
- Remote AE dev deployment matches that hash; 19 files installed with a pre-deployment backup.
- Untracked pre-existing `MEDIA/` content was left untouched.

### Recommendations

Clear to proceed with normal hotfix/release planning if desired. Keep the original crash's intermittent loading-screen trigger and the dev-runtime evidence scope explicit in release notes; no further code change is indicated by the current evidence.
