# Investigation Log: OG Loading-Screen Crash in First Star-Pass Diagnostic
## Date: 2026-12-29
## Status: Root Cause Localized
## Type: Bug

### Symptom / Scope Profile

- **Primary Symptom**: Fallout 4 OG 1.10.163 CTD during a loading screen with Starry Skies 1.0.0 and F4SE 0.6.23.
- **Exception**: `EXCEPTION_ACCESS_VIOLATION (0xC0000005)` at `StarrySkies.dll+0x18401`; reported invalid read `0x10`, with RAX null.
- **Relevant Engine Object**: `BSTriShape "SkyrimStars:0"`.
- **Reported Stack**:
  - `StarrySkies.dll+0x18401`
  - `StarrySkies.dll+0x6545`
  - `StarrySkies.dll+0x13F01`
  - `FasterShadows.dll+0x2C019`
  - `Fallout4.exe+0x287FCEA`
- **Last Starry Skies Log**: `[PassThrough] first eligible star pass sequence=3197363 thread=8`, in the same second as the crash.
- **Frequency**: One supplied report; loading-screen timing. No local reproduction is claimed.
- **Compatibility Evidence**: The project user tested with Faster Shadows and did not reproduce a crash. Faster Shadows remains stack context, not an established cause.
- **Report Availability**: Full crash logs and minidump are offered by the reporter but were not supplied in the initial report.

### Original Report

> Hi, I'm experiencing a CTD with Starry Skies v1.0.0 on Fallout 4 OG (1.10.163, F4SE 0.6.23).The crash occurred during a loading screen. Both Dump Diver and Addictol Crash Logger point to StarrySkies.dll.Exception: EXCEPTION_ACCESS_VIOLATION (0xC0000005)
> Address: StarrySkies.dll+0x18401
> Invalid memory read: 0x10 (RAX was null)
> Relevant object: BSTriShape "SkyrimStars:0"Call stack:
> StarrySkies.dll+0x18401StarrySkies.dll+0x6545
> StarrySkies.dll+0x13F01
> FasterShadows.dll+0x2C019
> Fallout4.exe+0x287FCEA
> The last entry in StarrySkies.log was:
> [PassThrough] first eligible star pass sequence=3197363 thread=8
> The crash occurred in the same second as the first eligible star rendering pass.I'm also using Faster Shadows, although I'm not sure whether it's related.I can provide the full crash logs and minidump if needed. Thanks for your work!

Project-user follow-up:

> that's all I have. I just tested against Faster Shadows and didn't crash, so it's not a simple interaction there if there is one.

### Binary Identity

The local release DLL and deployed development DLL both have SHA-256:

`75d9618718fb1d9ed7049fcd1c7d9b60b54569bdf4737eec7468ffb23dc431b5`

This exactly matches the documented 1.0.0 DLL. The adjacent PDB has the DLL's recorded CodeView identity and was used for RVA resolution.

### RVA Mapping

| Reported RVA | Symbol / Source | Meaning |
|---|---|---|
| `0x18401` | `D3D11StateSnapshot::Release`, `D3D11StateScope.cpp:262` | Faulting `call qword ptr [rax+0x10]` while releasing `VsClassInstances_`. |
| `0x6545` | `D3D11StateSnapshot` destructor inlined into `ReadFrameWithStateCheck`, `Composition.cpp:294` | Return address after snapshot cleanup in the first-frame diagnostic reader. |
| `0x13F01` | `StarRenderHook::ProcessPass`, `StarRenderHook.cpp:699`, inlined into `DetourEntry` | Return address immediately after the indirect frame-reader callback. |

Disassembly at `0x18401`:

```text
1800183f6: mov rcx, [rdi]       ; class-instance entry
1800183f9: test rcx, rcx
1800183fc: je  ...               ; null entries are skipped
1800183fe: mov rax, [rcx]        ; load vtable
180018401: call [rax+0x10]      ; IUnknown::Release; RAX null here
```

Therefore the fault is not a null array entry. It is a non-null VS class-instance pointer whose first pointer-sized field (the COM vtable) is null when cleanup dereferences it.

### Execution-Path Evidence

1. `StarRenderHook::ProcessPass` identifies the eligible type-5 sky pass and emits `FirstEligible` before reading the frame (`StarRenderHook.cpp:681-700`). This explains the final log line.
2. The installed frame reader is `ReadFrameWithStateCheck` (`Composition.cpp:865`).
3. On its first eligible call only, that reader creates two full `D3D11StateSnapshot` objects, captures before/after state, and compares them (`Composition.cpp:271-294`).
4. The crash occurs during those snapshots' cleanup, before `ReportFrame` and before `RenderCatalog`/`RenderSession::Render`/`D3D11StarRenderer::Render` can be called.
5. `BSTriShape "SkyrimStars:0"` identifies the engine pass being intercepted; the faulting instruction is not a BSTriShape transform/geometry read.

### Hypotheses Tested

| Hypothesis | Test Method | Result | Evidence |
|---|---|---|---|
| H1: Null `Geometry` / BSTriShape transform read | Map exact DLL RVA and inspect eligibility checks | Rejected as the faulting instruction | `IsEligiblePass` requires non-null `Geometry`; crash resolves to VS class-instance COM cleanup, not `CopyRawTransform`. |
| H2: Catalog GPU draw crashes while rendering stars | Compare stack with call order | Rejected for this stack | Crash occurs in the frame-reader callback before `RenderCatalog` is invoked. |
| H3: Simple Faster Shadows-only incompatibility | Review stack and project-user A/B report | Not supported | Faster Shadows appears below Starry Skies in the engine stack, but no crash was reproduced in the user's Faster Shadows test. No Faster Shadows write is evidenced by the supplied report. |
| H4: First-eligible diagnostic state snapshot cleanup dereferences an invalid VS class-instance pointer | Resolve PDB symbols and disassemble exact RVA | Confirmed | `0x18401` is `ReleaseComArray(VsClassInstances_)`; non-null entry has null vtable at `Release`. |
| H5: The same snapshot implementation creates residual risk after removing only the diagnostic | Find all production uses | Confirmed shared-code exposure | `D3D11StateScope` uses the same `Capture`/`Release` in star rendering and Smooth bloom. Removing only `ReadFrameWithStateCheck` does not change that implementation. |
| H6: All valid D3D11 class-instance captures are broken | Run focused real-WARP state-scope test | Rejected as a general failure | `Infrastructure.D3D11StateScope` PASS, including VS/PS dynamic class instances, refcounts, capture/restore, and repeated release. |

### Root Cause

- **Technical Cause**: The 1.0.0 first-eligible `ReadFrameWithStateCheck` diagnostic performs unnecessary full D3D11 state captures in the loading-screen star pass. During cleanup, `D3D11StateSnapshot::Release` dereferences a non-null `VsClassInstances_` entry with a null vtable. The exact fault is the virtual `IUnknown::Release` call at `D3D11StateScope.cpp:262` / RVA `0x18401`.
- **Contributing Design Issue**: The diagnostic uses two shader queries per VS/PS stage (one count-only query and a second shader+class-instance fill query) and releases every acquired pointer. The production state scope shares this implementation, so a diagnostic-only deletion leaves the same assumption in star and Smooth bloom state capture.
- **Trigger State**: Loading-screen engine/D3D state on the first eligible type-5 pass. The precise reason the returned/persisted entry has a null vtable is not established without the dump or a reproduction; the instruction-level failure and owning Starry Skies path are established.
- **Location**: `src/Composition.cpp:271-294` (`ReadFrameWithStateCheck`) and `src/Infrastructure/Rendering/D3D11StateScope.cpp:77-116,256-275`.
- **First Appearance**: Commit `e50f62aa8cb4719eefbae6526ccc108cc0558cd0` (`feat: prepare OG vanilla pass-through runtime test`, 2026-12-26), which introduced the diagnostic and state snapshot.
- **Blame Commit**: `e50f62a`; shipped in 1.0.0.

### Data Loss / Risk Assessment

- **Corruption Risk**: No settings/catalog corruption indicated. The crash is an invalid COM-object dereference during render diagnostics.
- **Affected State**: Loading-screen rendering/process stability; potential shared state-scope exposure in normal star and Smooth bloom rendering.
- **Change Risk Level**: Medium. The fix touches shared D3D state capture/restoration, but the diagnostic bypass itself is isolated.

### Fix / Fix Candidates

- **Candidate 1 (recommended)**: Remove the first-eligible before/after D3D11 state diagnostic from release execution by passing `EngineFrameReader::Read` directly as the frame-reader callback. Also simplify VS/PS shader+class-instance capture to one `GetShader` call per stage using the fixed array and returned count, preserving returned-interface references and exact restore semantics. Update focused fake-context/WARP tests for one-query capture, refcount symmetry, valid class instances, capacity failures, and state restoration. **Pros**: removes the crashing redundant diagnostic path and reduces shared shader-query complexity while preserving production state safety. **Cons**: touches shared state-scope code and requires thorough regression tests.
- **Candidate 2 (insufficient alone)**: Remove only `ReadFrameWithStateCheck` and its one-time diagnostic fields/log field. **Pros**: smallest direct crash-path removal. **Cons**: normal star and Smooth bloom `D3D11StateScope` retain the same two-query/class-instance cleanup implementation.
- **Candidate 3 (rejected)**: Stop capturing/restoring VS/PS class instances. **Pros**: avoids class-instance cleanup. **Cons**: silently changes engine shader state when dynamic linkage is present and violates the state-restoration constraint.

### Verification Evidence Already Collected

- Exact release DLL SHA-256 matches the 1.0.0 handoff value.
- LLVM symbolizer resolved all three Starry Skies RVAs against the matching PDB.
- LLVM disassembly confirms the faulting instruction and null-vtable mechanism.
- `Infrastructure.D3D11StateScope` focused CTest: **PASS** on real WARP.
- Source/call-order inspection places the crash before catalog rendering.
- No production files have been modified during Phase 0.

### Needed From Reporter

The full logs/minidump are not required to identify the faulting function or plan the minimal fix. They remain useful if runtime verification later suggests a second defect or if the invalid class-instance entry's origin must be proven beyond the instruction-level diagnosis.
