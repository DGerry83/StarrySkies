# Chunk Contract: OG Type-5 Hook and Frame Reader
## Plan: Starry Skies
## Date: 2026-12-26
## Chunk ID: C14
## Advances Milestone: G4

### Scope
- Implement the statically verified OG geometry-dispatch detour as a vanilla pass-through.
- Identify only sky object type 5 with technique 3; every pass calls the original dispatch in C14.
- Read a value-only frame snapshot from engine structures without changing renderer state.
- Add focused byte/layout/eligibility/trampoline/target-resolution tests. Runtime proof remains C15.

### Inputs (must exist before starting)
- C13 `RuntimeSupportResult::CanInstallOgType5Hook`; G3 complete.
- `C14_NATIVE_EVIDENCE.md`: exact OG entry/continuation bytes, calling shape, and pass/property offsets.
- AV `RendererData`, `RendererShadowState`, `ViewData`, `RenderTargetManager`, `NiAVObject`, and `NiTransform` layouts at the pinned commit.

### Outputs (must be created/changed)
- `src/Infrastructure/F4SE/StarRenderHook.h/.cpp`.
- `src/Infrastructure/F4SE/EngineFrameReader.h/.cpp`.
- `tests/Infrastructure.Tests/StarRenderHookTests.cpp` and `EngineFrameReaderTests.cpp`.
- `StarRenderPassContext`: non-owning shader/property/geometry pointers, technique, sky object type, and frame sequence.
- `SkyTransformSnapshot`: raw 3x4 rotation rows, translation, and scale copied from `NiTransform`; no matrix-convention conversion in C14.
- `RenderTargetSnapshot`: non-owning scene-color/motion RTV and depth DSV pointers valid for one hook call; viewport and dimensions are value data.
- `EngineFrame`: sequence, current/previous raw sky transforms, raw camera projection matrix, viewport, target snapshot, and explicit validity information.

### Constraints
- Install only when C13 returns exact OG hook permission. No AE/NG/VR lookup or patch. Resolve the OG dispatch as module base + RVA `0x287ede0`; do not invent an Address Library ID for this site.
- Require the exact 15 entry bytes in `C14_NATIVE_EVIDENCE.md` before any write. Patch all 15 with a 14-byte absolute jump plus NOP. The 29-byte original trampoline contains those 15 bytes and an absolute jump to module base + `0x287edef`.
- Initialize executable trampoline memory and the original function pointer before enabling the entry patch. Use protected writes and flush instruction caches. A failed install with successful rollback leaves the entry unchanged and frees partial resources. Any rollback failure retains the trampoline, original pointer, and entry metadata in a recoverable installed state so shutdown can retry; it must never free a potentially referenced trampoline. Shutdown restores original bytes before releasing trampoline memory.
- `void __fastcall` hook receives the pass in `RCX`. C14 always invokes the original exactly once for every pass, eligible or not. No catalog draw, sphere suppression, D3D state change, or second device.
- Eligibility first requires the exact OG `BSSkyShaderProperty` vtable (module base + RVA `0x30991e8`). Only after that identity matches may the hook read property sky object type (`+0xA8`) == 5; non-sky properties must never receive the `+0xA8` read. It also requires non-null pass, shader (`+0x08`), property (`+0x10`), geometry (`+0x18`), and technique (`+0x48`) == 3. Null/invalid input passes through without frame dereferences.
- Frame sequence is monotonic per hook invocation. Bounded first-invocation/first-eligible diagnostics are allowed; no per-frame logging, allocation, catalog I/O, JSON, UI, or lock-prone calls.
- Read current/previous transforms from geometry `world +0x70` and `previousWorld +0xC0`; copy raw values only. Runtime freshness and matrix use are checked in C15/C18.
- Obtain device/immediate context through `RendererData::GetSingleton`; use the existing device only. Read camera state from the embedded `RendererShadowState` at `BSGraphics::Context +0x1B70` (OG Address Library ID `33539`), using its `cameraData +0x6D0` `ViewData::projMat` and viewport `+0x90`. Never treat `RendererData +0x00` as the camera shadow-state pointer.
- Resolve targets per call through `RenderTargetManager` OG slot maps (`renderTargetIDs +0xDC4`, `depthStencilTargetIDs +0xF54`) into `RendererData` arrays (`renderTargets +0xA58`, `depthStencilTargets +0x1D48`). Logical IDs: scene color 1, motion 32, depth 1. Bounds-check every slot. Use scene RTV `+0x10`, depth `dsView[0] +0x08`; do not AddRef these borrowed views.
- All hot-path frame data is stack/value storage with zero allocation. No `OMGetRenderTargets` in the baseline reader; any later bring-up comparison must Release every returned view on every path.
- Hook callback state is the explicitly justified process-global native state. Record `reference/08-native-interop.md` verdicts for process-global state, hot-path allocation, and resource-acquisition symmetry.
- Do not edit Composition, main, CMake, frozen gates, shared logs, C15/C16 files, or external projects. Parent handles integration and deployment.

### Verification
- Unit tests cover exact-byte accept/reject, 15-byte entry patch and 29-byte trampoline contents/continuation, nulls, type/technique filter, monotonic sequence policy, and original-call pass-through policy with a test double.
- Frame tests cover raw transform/projection copies, logical-to-physical slot resolution, scene/motion/depth pointers, invalid/null slots, and no ownership operation on borrowed views.
- Compile focused sources/tests with MSVC C++23 `/W4 /WX /permissive- /EHsc`; zero warnings/errors and zero test failures.
- Parent later runs standard CMake/CTest, plugin verification, and C15 OG runtime pass-through/capture. C14 alone makes no runtime or rendering-equivalence claim.
- Native-interop verdicts: callback globals explicitly justified; zero steady-state hook/frame allocation; all executable-memory/protection/write failure and shutdown paths symmetric.

### Rollback
- Revert only the four production files and two test files. If identity/no-op verification fails, remove the candidate hook and return to evidence collection; do not start C16 or substitute a D3D hook without separate approval.
