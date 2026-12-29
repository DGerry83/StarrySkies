# Architecture Contract: OG Loading-Screen First-Star-Pass Crash
## Date: 2026-12-29
## Type: Bugfix
## Related Investigation: [INVESTIGATION_LOG.md](INVESTIGATION_LOG.md)

### Change Specifics

- **Root Cause**: The first-eligible `ReadFrameWithStateCheck` diagnostic captures two full D3D11 state snapshots and crashes while releasing a non-null VS class-instance entry with a null vtable at release DLL RVA `0x18401`.
- **Trigger Conditions**: OG 1.10.163 loading-screen state on the first eligible type-5 star pass. The supplied stack includes Faster Shadows, but no simple Faster Shadows interaction was reproduced.
- **First Appearance**: `e50f62aa8cb4719eefbae6526ccc108cc0558cd0` introduced the diagnostic and shared state snapshot.
- **Data Loss Risk**: No settings, catalog, or save-data corruption identified.
- **Blame Analysis**: Exact PDB/RVA mapping, disassembly, and call-order evidence are in [INVESTIGATION_LOG.md](INVESTIGATION_LOG.md).
- **Fix Scope**: Remove the redundant first-frame D3D state diagnostic and reduce VS/PS shader+class-instance capture to one query per stage while preserving full restoration and reference ownership.

### Structural Invariants

- Preserve `StarRenderHook::SetCallbacks`, `FrameReaderFunction`, `EngineFrameReader::Read`, `D3D11StateSnapshot`, `D3D11StateScope`, and `IRenderBackend` signatures.
- Preserve `D3D11StateSnapshot` data-member layout and supported state coverage, including VS/PS class instances.
- Preserve `D3D11StateStatus` values; viewport/scissor mismatch handling continues to use `IncompleteCapture`.
- Preserve strict Core ← Application ← Infrastructure direction. Only Infrastructure/Composition and existing Infrastructure tests change.
- A null `FrameReaderOverride` selects `EngineFrameReader::Read` directly. No custom release frame reader performs D3D state captures.
- `ReportFrame` retains frame sequence/thread/validity/target matching but drops the obsolete `readerStateEqual` field.
- Every successful shader query returns one shader reference and the returned class-instance references. Capture owns exactly those references until restore/release.
- Capture initializes the class-instance count to the fixed array capacity and passes a non-null fixed array to one VS/PS `GetShader` call per stage.
- If a returned count exceeds capacity or any later capture fails, release all acquired references and leave `Captured_ == false`; never restore partial state.
- No pointer-vtable probing, exception-swallowing around COM calls, skipped class-instance restoration, new settings, or runtime compatibility workarounds.
- Preserve normal star rendering, Smooth bloom, vanilla fallback, thread checks, and zero steady-state render allocation.

### Files to Modify

| File | Change Type | Invariants Applied | Risk Level | Lines Affected (Est.) |
|---|---|---|---|---|
| `src/Composition.cpp` | Modify | Remove `ReadFrameWithStateCheck`, two diagnostic flags, obsolete log argument, and unused include; pass null frame-reader override | Low | 45–60 removed |
| `src/Infrastructure/Rendering/D3D11StateScope.cpp` | Modify | Replace two VS queries/two PS queries with one query per stage; preserve capacity failure and reference cleanup | Medium | 40–55 net reduction |
| `tests/Infrastructure.Tests/D3D11StateScopeTests.cpp` | Modify | Add per-stage query counters and one-query expectations; remove obsolete pre/fill mismatch cases; retain capacity, refcount, class-instance, restoration, and failure coverage | Medium | 50–100 |
| `.flybywire/active/2026-12-29_Bug_LoadingScreenStarPassCrash/PROGRESS_LOG.md` | Add | Before/after checks, raw test/build results, runtime evidence | Low | Evidence only |
| `docs/HANDOFF.md`, `docs/PROGRESS_LOG.md` | Modify | Record fix, verification, deployments, and residual limits | Low | 5–15 |

No CMake change is needed because the existing `Infrastructure.D3D11StateScope` target owns the modified tests.

### Fix Strategy

- **Approach**:
  1. Register `StarRenderHook::SetCallbacks(&ReportDiagnostic, &ReportFrame, nullptr)` so `ProcessPass` invokes `EngineFrameReader::Read` directly.
  2. Delete `ReadFrameWithStateCheck`, `ReaderStateChecked`, `ReaderStateEqual`, the obsolete log field/argument, and the now-unused `D3D11StateScope` include from Composition.
  3. In `D3D11StateSnapshot::Capture`, set `VsClassInstanceCount_` to `MaxClassInstancesPerStage`, call `VSGetShader(&VsShader_, VsClassInstances_.data(), &VsClassInstanceCount_)` once, and reject a returned count above capacity through the existing failure cleanup. Mirror exactly for PS.
  4. Remove temporary fill shaders, pre-query counts, second shader releases, and VS/PS pre/fill mismatch branches.
  5. Extend the fake context with independent VS/PS query counters and explicit input-capacity/array checks. Keep viewport/scissor two-query mismatch tests unchanged.
  6. Re-run real-WARP dynamic class-instance/refcount tests and both state-scope consumers.
- **Lines Affected**: Approximately 140–215 source/test lines, mostly deletions and changed fake-context expectations.
- **Rollback Strategy**: Revert the scoped source/test commit. The fix has no persistent data or deployment-schema migration. Restore prior development DLLs through normal rebuild/deployment if runtime verification fails.
- **Similar Code Search**: Verify PS mirrors VS exactly; enumerate all `D3D11StateSnapshot`/`D3D11StateScope` uses in Composition, star rendering, and Smooth bloom; search for other custom `FrameReaderOverride` registrations and VS/PS two-query patterns.

### Why Not a Diagnostic-Only Patch

`D3D11StarRenderer` and `D3D11SmoothBloomPipeline` use the same `D3D11StateScope` implementation. Deleting only the first-frame diagnostic removes the reported call stack but leaves the same two-query shader/class-instance capture and cleanup code in production rendering. The shared one-query change is included to keep the fix coherent across all three consumers.

### Migration Strategy

None. Public interfaces, settings JSON, catalogs, translations, native addresses, and plugin loader metadata remain unchanged.

### Native / Hot-Path Verdicts

- **Process-global state**: no hook bytes, DLL search path, environment, registry, or global OS state changes.
- **Hot-path allocation**: the fix removes stack snapshot objects from the one-time diagnostic and adds no heap allocation. Existing fixed arrays remain value members.
- **Resource symmetry**: one successful VS/PS query per stage has one shader release in `Release`; every non-null returned class-instance entry is released exactly once. Partial-capture failure continues through `Release`, and scope destruction skips restore when `Captured_` is false.

### Sub-Agent Scopes

No sub-agent is required. This is one cohesive shared-state fix spanning two production files and their existing test file; splitting it would separate implementation from its direct regression evidence.
