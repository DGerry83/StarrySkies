# C15 Impediments and Phase 0 Rulings — D3D State Scope and Pass-Through Proof

Date: 2026-12-26
Chunk: C15 (`CHUNK_15_CONTRACT.md`)
Status: Implemented and verified for child scope (MSVC 0 warnings/errors; real-WARP tests PASS exit 0; 14/14 existing CTests PASS). Open impediments: 0. Runtime milestone G4 and frozen meta-gate G4 remain PENDING parent/user checkpoints.

## Pre-Implementation Baseline (Raw)

| Check | Result |
|---|---|
| Project root | `C:/Users/Matt/source/repos/Starry Skies` |
| Environment cache root | `.flybywire/knowledge/ENVIRONMENT.md` matches `C:/Users/Matt/source/repos/Starry Skies` |
| Shell / version | Git Bash `/usr/bin/bash`, GNU bash 5.2.37(1)-release (`x86_64-pc-msys`), chaining `&&` |
| Verify probe | `pwd && ... && test -r AGENTS.md && test -w src/Infrastructure && test -w tests/Infrastructure.Tests` -> `PROBE_AND_ACCESS_OK` |
| MSVC via `vcvars64.bat` | `C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat` -> `cl.exe` `14.51.36231` and `14.44.35207` found (PATH order puts `14.51.36231` first) |
| Windows SDK | `D:\Windows Kits\10\include\10.0.26100.0\um\d3d11.h`, `d3dcompiler.h`, `d3d11shader.h`; libs under `D:\Windows Kits\10\lib\10.0.26100.0\um\x64` |
| CMake / CTest | `C:/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe` `4.3.1-msvc1`; `ctest.exe` in same directory |
| Existing CTest baseline | `100% tests passed, 0 tests failed out of 14` (14/14), exit 0 |
| Real WARP probe | `D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_WARP=5, ..., SDK=7)` -> `HRESULT=0x00000000`, `FeatureLevel=0xB000`, context/device `Release()` -> `0` |
| Default MSVC stack reserve | `dumpbin /headers` on default-cl test executable: `100000 size of stack reserve` (hex `0x100000` = 1,048,576 bytes) |
| Git HEAD / status | `5ce80efdda9d2d45a46baf1254a436a888ec5941` on `master`; pre-state recorded in ignored `build/chunks/c15/pre_state.txt` (`git status --short` initially empty) |

## Disagreements / Ambiguities (Phase 0 Evidence)

| ID | Item and line-level evidence |
|---|---|
| D1 | Child scope vs `CHUNK_15_CONTRACT.md` integration/deployment scope. `CHUNK_15_CONTRACT.md:8-10` requires wiring C13/C14 into Composition with frame-reader override and deployable OG pass-through; `:19` allows `src/Composition.cpp/.h`, `StarRenderHook.*`, CMake; `:28-29` specifies Composition C13 install/diagnostics; `:37-38` requires DLL rebuild, `verify_plugin.py`, staging to `dist/StarrySkies-DEV/...`, and OG runtime checkpoint. Reality: `src/Composition.cpp:11-19` (`Composition::Initialize`) only logs version (no C13/C14 calls). Delegated prompt `SCOPE BOUNDARY` forbids child edits to Composition, StarRenderHook, EngineFrameReader, CMake, deployment, shared logs, and runtime tests, and states parent retains them; prompt restricts pass-through evidence to before/after reader snapshots. |
| D2 | Public API signatures, `Compare` operand, context storage, and status reporting unspecified. `CHUNK_15_CONTRACT.md:20-21,26` names `capture/compare/restore/release`, constructor capture, destructor restore+release, and requires null context / overflow / incomplete capture to "be reported and cleaned safely", without C++ method signatures, status type, whether `Compare` compares two snapshots or snapshot vs live context, or whether `Restore` uses a stored or passed `ID3D11DeviceContext*`. `INTEGRATION_CONTRACT.md:67` and `CHUNK_MAP.md:78` only state `D3D11StateScope` restores modified state. |
| D3 | Class-instance capacity vs `D3D11_SHADER_MAX_INSTANCES` and default 1 MiB stack. `CHUNK_15_CONTRACT.md:24-26` requires class instances captured using "fixed D3D limits", zero heap allocation, and also names "capture overflow". `D:\Windows Kits\10\include\10.0.26100.0\um\d3d11.h:939` defines `D3D11_SHADER_MAX_INSTANCES ( 65535 )`. Two `std::array<ID3D11ClassInstance*, 65535>` arrays alone occupy 1,048,560 bytes; other captured arrays (128 VS + 128 PS SRVs, 32 VB pointers + strides + offsets, 14x2 CBs, 16x2 samplers, 16 viewports, 16 rects, 8 RTVs, shaders/states) add roughly 5 KB, exceeding default MSVC stack reserve `0x100000` for any stack-local snapshot or `D3D11StateScope` (unless heap/static/external storage or `/STACK` change, which conflict with zero-heap/stack-local usage and child CMake ban). Fixed D3D slot capacities (CB 14 at `d3d11.h:370`, SRV 128 at `:408`, sampler 16 at `:418`, VB 32 at `:795`, RTV 8 at `:953`, viewport/scissor 16 at `:1023`) cannot overflow on hardware/runtime-valid counts, leaving class instances as the overflow source implied by "capture overflow". |
| D4 | Class-instance Get overflow semantics and non-empty class-instance WARP fixture. `d3d11.h:8279-8301` declares `PSGetShader`/`VSGetShader` with `_Out_writes_opt_(*pNumClassInstances)` and `_Inout_opt_ UINT *pNumClassInstances`. Empirical WARP probe in `build/chunks/c15/warp_semantics_probe.cpp`: `RSGetViewports(&count=1, arr)` with 2 viewports set returned `count=1` (clamped to capacity), while `RSGetViewports(&count=0, nullptr)` returned required count `2`. `PSGetShader` with a plain `D3DCompile` shader and `CreateClassLinkage`/`CreateClassInstance("FooImpl",0,0,0,0)` instances failed to bind: `PSSetShader` followed by `PSGetShader` gave `shaderMatch=0, n=0` and reflection reported `numInterfaceSlots=0`, `GetInterfaceSlot(0)=4294967295`. Non-empty class-instance testing requires a linked shader with interface slots (e.g. `lib_5_0` / `ID3D11Module` + `ID3D11Linker` path in `d3d11shader.h:487,507`) and defined overflow handling. |
| D5 | Reader pass-through proof linkage and test seam. Prompt requires pass-through evidence using before/after reader snapshots and never restoring around original engine dispatch. `EngineFrameReader.h:82` 1-arg `EngineFrameReader::Read(context)` calls `RendererData::GetSingleton()` and `RenderTargetManager::GetSingleton()` (`EngineFrameReader.cpp:92-93`), which use runtime Address Library lookups unsafe outside FO4. Pure seam `EngineFrameReader::Read(context, rendererData, renderTargetManager)` exists at `EngineFrameReader.h:84-87` / `EngineFrameReader.cpp:97-100` and is exercised with stack fixtures in `EngineFrameReaderTests.cpp:162-201,260`. Reader performs zero D3D Get/Set calls (`EngineFrameReader.cpp:109-181` copies raw memory only). Linking reader into C15 tests requires `EngineFrameReader.cpp`, `StarRenderHook.cpp`, `RuntimeSupport.cpp` (`StarRenderHook.cpp` calls `RuntimeSupportResult::CanInstallOgType5Hook`), CommonLibF4 + spdlog/fmt + system libs and `/external:anglebrackets /external:W0` (pattern `build/chunks/c14/run_cl_tests.bat:14-18` and `CMakeLists.txt:170-186`), plus `d3d11.lib`, `d3dcompiler.lib`, `dxgi.lib` for WARP state tests. CMake target registration belongs to parent per prompt. |
| D6 | Comparison and restore value rules unspecified. `CHUNK_15_CONTRACT.md:20,24,36` requires state comparison and capture/compare/release leaving current pipeline state unchanged, without specifying pointer identity vs COM `IsEqual`/QI, bitwise vs float `==` comparison for `BlendFactor`/`D3D11_VIEWPORT`, index format/offset comparison when index buffer is null, or `OMSetRenderTargets` count on restore (`OMGetRenderTargets` has no count out-parameter; fixed capacity is `D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT = 8` at `d3d11.h:953`). Also `D3D11StateScope` destructor cannot report restore status; method is `noexcept` to guarantee cleanup during stack unwinding (`CHUNK_15_CONTRACT.md:21`). |
| D7 | Incomplete/null capture restore policy for `D3D11StateScope`. `CHUNK_15_CONTRACT.md:21` says scope restores then releases on destruction; `:26` says null context / capture overflow / incomplete capture must be reported and cleaned safely. Restoring a partial snapshot would overwrite pipeline state with partially null state (violating "No hidden pipeline-state changes" and safe failure handling). Proposed policy: failed/incomplete constructor capture releases all partial refs immediately and marks snapshot uncaptured so destructor performs `Release()` (no-op on empty) and zero `*Set*` calls. |
| D8 | Two gate labels and frozen PENDING rows. Milestone G4 (`CHUNK_MAP.md:102`, `CHUNK_15_CONTRACT.md:5,38-39`) = C13–C15 type-5 pass-through with OG runtime user checkpoint; frozen meta-gate G4 (`GATES_IMPLEMENTATION.md:11`) = full integration build after C16 replaces pass-through, with G2/G3 also marked `PENDING` at `:9-10` while CTests are 14/14 PASS and C14 is marked Done/static PASS in `CHUNK_MAP.md:22`. Prompt deliverable 4 asks for covered gate verdicts with runtime G4 pending and forbids editing frozen gates. |

## Proposed API for D2/D3/D4/D6/D7 Ruling

```cpp
namespace StarrySkies
{
    enum class D3D11StateStatus : std::uint8_t
    {
        Success = 0,
        NullContext,
        CapacityExceeded,
        IncompleteCapture
    };

    class D3D11StateSnapshot final
    {
    public:
        static constexpr std::size_t MaxClassInstancesPerStage = 256; // or parent-chosen bound

        D3D11StateSnapshot() noexcept;
        ~D3D11StateSnapshot() noexcept;
        D3D11StateSnapshot(const D3D11StateSnapshot&) = delete;
        D3D11StateSnapshot& operator=(const D3D11StateSnapshot&) = delete;
        D3D11StateSnapshot(D3D11StateSnapshot&&) = delete;
        D3D11StateSnapshot& operator=(D3D11StateSnapshot&&) = delete;

        [[nodiscard]] D3D11StateStatus Capture(ID3D11DeviceContext* context) noexcept;
        [[nodiscard]] bool Restore(ID3D11DeviceContext* context) const noexcept;
        [[nodiscard]] bool Compare(const D3D11StateSnapshot& other) const noexcept;
        [[nodiscard]] bool Compare(ID3D11DeviceContext* context) const noexcept;
        void Release() noexcept;

        [[nodiscard]] bool IsCaptured() const noexcept;
        [[nodiscard]] D3D11StateStatus GetStatus() const noexcept;

    private:
        // fixed std::array fields + counts + bool Captured_ + D3D11StateStatus Status_
    };

    class D3D11StateScope final
    {
    public:
        explicit D3D11StateScope(ID3D11DeviceContext* context) noexcept;
        ~D3D11StateScope() noexcept;
        D3D11StateScope(const D3D11StateScope&) = delete;
        D3D11StateScope& operator=(const D3D11StateScope&) = delete;
        D3D11StateScope(D3D11StateScope&&) = delete;
        D3D11StateScope& operator=(D3D11StateScope&&) = delete;

        [[nodiscard]] bool IsCaptured() const noexcept;
        [[nodiscard]] D3D11StateStatus GetStatus() const noexcept;

    private:
        ID3D11DeviceContext* Context_ = nullptr; // non-owning, not AddRef'd
        D3D11StateSnapshot Snapshot_{};
    };
}
```

Proposed semantics:
- No heap allocation and no STL owning/heap containers in capture/compare/restore/release; only fixed `std::array` storage and stack temporaries.
- `Capture` first calls `Release()` (supports safe reuse without leak/double-release). If `context == nullptr`, sets status `NullContext`, `Captured_ = false`, returns `NullContext`. On class-instance count above capacity, releases every Get-acquired ref (including shader pointers) and returns `CapacityExceeded`. If any returned count exceeds its array bound (`> 14`, `> 128`, `> 16`, `> 16 viewports/scissors`), treats as `IncompleteCapture`/`CapacityExceeded`, releases all acquired refs, leaves `Captured_ = false`, performs no `*Set*` calls.
- Class-instance capture: count query (`VSGetShader`/`PSGetShader` with `nullptr` array and count initialized) then array fill with capacity count; if returned count exceeds capacity, detect overflow and clean up (exact WARP count-query behavior verified during implementation before relying on it).
- `Release()` calls `Release()` once on every non-null owned COM interface and every non-null owned `ID3D11ClassInstance` entry (`[0, count)`), nulls pointers/counts, sets `Captured_ = false`; idempotent; also invoked by `~D3D11StateSnapshot()`. Destructor of snapshot does not restore (`CHUNK_15_CONTRACT.md:26` snapshot release is non-restoring).
- `Restore(context)` is const, non-mutating to ownership, performs `*Set*` with captured values only when `Captured_` is true and `context != nullptr`, returns true on those conditions else false (and never restores on failed capture). For shaders: `VSSetShader`/`PSSetShader` with stored shader and stored class-instance array/count; buffers via `IASetVertexBuffers(0, 32, ...)` and `IASetIndexBuffer`; CBs/SRVs/samplers over full D3D slot limits; `OMSetBlendState`, `OMSetDepthStencilState`, `RSSetState`, `RSSetViewports(count, ...)`, `RSSetScissorRects(count, ...)`, `OMSetRenderTargets(8, rtvs, dsv)`.
- `Compare(const D3D11StateSnapshot&)`: requires both `Captured_` true, compares counts and `[0, count)` entries for variable-length arrays, all fixed arrays (32 VB pointers/strides/offsets; CB/SRV/sampler slots; 8 RTVs; DSV; index format/offset regardless of index buffer nullness), raw pointer equality for COM objects (no QI/AddRef), `std::memcmp` bitwise equality for `BlendFactor[4]` and each `D3D11_VIEWPORT`, value equality for integers/enums/rects. Issues zero D3D calls.
- `Compare(ID3D11DeviceContext*)` overload: issues only Get calls into stack temporary snapshot, releases all temporary Get refs before returning, compares via snapshot `Compare`, leaves pipeline state unchanged.
- `D3D11StateScope(context)` constructor captures (`noexcept`, no throw). Destructor restores via `Snapshot_.Restore(Context_)` only when `Snapshot_.IsCaptured()` (skips restore on null/incomplete/overflow capture), then calls `Snapshot_.Release()` (whose destructor also sees empty). Every destructor path `noexcept`.
- Non-empty VS/PS class instance test fixture: use library/module-instance linker (`D3DLoadModule` / `ID3D11Module` / `ID3D11ModuleInstance` / `ID3D11Linker`) to obtain real `ID3D11ClassInstance*` objects bound to a real WARP pixel/vertex shader, or parent-directed alternative.

## Pass-Through Test Plan Under Prompt Scope (D1/D5)

In `D3D11StateScopeTests.cpp` only:
- Set non-default WARP pipeline state via real D3D Set calls; create stack `EngineFixture` equivalent (AV `RendererData`/`RenderTargetManager`/`RendererShadowState` + synthetic eligible `StarRenderPassContext`) per `EngineFrameReaderTests.cpp:162-201`; call `before.Capture(ctx)` -> `EngineFrameReader::Read(ctxContext, &rd, &mgr)` (or reader callback matching `FrameReaderFunction`) -> `after.Capture(ctx)` -> assert `before.Compare(after)` and `before.IsCaptured()`/`after.IsCaptured()`, then `before.Release()`/`after.Release()` explicitly to verify ref balance and unchanged current pipeline state against a separate reference snapshot. Never construct `D3D11StateScope` around the reader and never invoke engine dispatch. Negative control: mutate one D3D state class between `before` and `after` and verify `Compare` returns false and releases cleanly.

## Parent Rulings (2026-12-26)

| Item | Ruling | Parent ruling text |
|---|---|---|
| D1 | ACCEPT | Child owns only the three files; parent handles all integration/deployment/runtime work. |
| D2 | ACCEPT | Use the proposed non-copyable/non-movable API, explicit context parameters, status enum, and both Compare overloads. |
| D3 | ACCEPT | `MaxClassInstancesPerStage = 256` is the fixed stack-safe bound. Exceeding it returns `CapacityExceeded`, releases partial references, and leaves no capturable/restorable partial state. The future renderer must treat that as a failure, not silently truncate. |
| D4 | ACCEPT | Use pre-query plus post-check for class instances and full-count handling for viewport/scissor APIs. Include real linked VS/PS class instances in WARP tests. |
| D5 | ACCEPT | Use the pure 3-arg frame-reader seam and the stated native link requirements for the pass-through snapshot test. |
| D6 | ACCEPT | Use raw pointer/bitwise/value comparisons and full slot restore semantics as proposed; live Compare releases its temporary references. |
| D7 | ACCEPT | Failed capture releases partial references and performs zero Set calls; Restore rejects uncaptured/null cases; snapshot destructor releases only, scope destructor restores only a complete capture then releases. |
| D8 | ACCEPT | Report only WARP/static scope evidence; runtime milestone G4 and frozen meta-gate G4 remain pending. |

## Implementation & Verification Results (Child Scope Complete)

### Public API Delivered (`src/Infrastructure/Rendering/D3D11StateScope.h`)

- `StarrySkies::D3D11StateStatus` (`std::uint8_t` enum): `Success = 0`, `NullContext`, `CapacityExceeded`, `IncompleteCapture`.
- `StarrySkies::D3D11StateSnapshot` (non-copyable, non-movable, destructor `Release()` only, non-restoring):
  - `static constexpr std::size_t` slot constants: `VertexBufferSlotCount` (32), `ConstantBufferSlotCount` (14), `ShaderResourceSlotCount` (128), `SamplerSlotCount` (16), `RenderTargetSlotCount` (8), `ViewportSlotCount` (16), `ScissorSlotCount` (16), `MaxClassInstancesPerStage` (256).
  - `D3D11StateStatus Capture(ID3D11DeviceContext* context) noexcept`
  - `bool Restore(ID3D11DeviceContext* context) const noexcept`
  - `bool Compare(const D3D11StateSnapshot& other) const noexcept`
  - `bool Compare(ID3D11DeviceContext* context) const noexcept`
  - `void Release() noexcept`
  - `bool IsCaptured() const noexcept`
  - `D3D11StateStatus GetStatus() const noexcept`
- `StarrySkies::D3D11StateScope` (non-copyable, non-movable, non-owning context pointer):
  - `explicit D3D11StateScope(ID3D11DeviceContext* context) noexcept`
  - `~D3D11StateScope() noexcept` (restores only when `IsCaptured()`, then `Release()`)
  - `bool IsCaptured() const noexcept`
  - `D3D11StateStatus GetStatus() const noexcept`
- Non-coverage (documented in header comment): GS/HS/DS/SO/predication/UAV state. Tests assert `ForbiddenGetCalls == 0` on fake context for all GS/HS/DS/CS Get slots, `GetPredication`, `SOGetTargets`, and `OMGetRenderTargetsAndUnorderedAccessViews`.

### Native-Interop Verdicts (`reference/08-native-interop.md`)

| Check | Verdict | Evidence |
|---|---|---|
| 1. Process-global state | PASS (scoped and restored; zero new process-global hooks/settings) | Production `D3D11StateScope.cpp` has no mutable globals and calls no Win32/OS setters. Context state is mutated only by explicit `Restore` or by `D3D11StateScope` destructor restoring the complete snapshot captured on that same context. Context pointer is non-owning (`ContextComCalls == 0` in fake context tests). Existing C14 OG hook state untouched (`StarRenderHook.*` SHA-256 unchanged); permanent-for-session hook policy belongs to parent Composition integration. |
| 2. Hot-path allocation | PASS (zero steady-state allocation) | Fixed `std::array` storage only (`sizeof(D3D11StateSnapshot) == 7984` bytes vs default stack reserve `0x100000`); no `new`/`malloc`, STL heap containers, strings, or I/O. Global `operator new`/`operator new[]` (+ sized/aligned overloads) counter measured `STEADY_STATE_NEW_CALLS=0` across 100 `Capture`+`Compare(snapshot)`+`Compare(context)`+`Restore`+`Release` cycles and 100 scope construct/mutate/destructor-restore cycles. |
| 3. Resource-acquisition symmetry | PASS (all Get refs released exactly once on every path) | Every Get-owned pointer stored in fixed array fields initialized/zeroed by `Release()`; `Release()` releases every non-null pointer across full slot arrays (all 32 VB, 14x2 CB, 128x2 SRV, 16x2 sampler, 256x2 class instance, 8 RTV and scalar shader/layout/buffer/state/view slots), making cleanup independent of reported counts. Class-instance pre-query shader ref stored immediately (`VsShader_`/`PsShader_`); fill-pass duplicate shader refs released immediately via `ReleaseCom(vsShaderFill)`/`ReleaseCom(psShaderFill)`. Failed `Capture` calls `Release()` on every error branch (`CapacityExceeded`/`IncompleteCapture`). `Compare(context)` temp snapshot releases all temporary refs in its destructor. Non-copyable/non-movable types eliminate double ownership. Verified on real WARP via AddRef/Release net-count probe: `REF_BALANCE_TRACKED_OBJECTS=64 REF_MISMATCHES=0 TOTAL_REF_DELTA=0`, `CONTEXT_REFCOUNT_NOW=1`. |

### Focused MSVC Compile & Real-WARP Test Output

Command/batch: `cmd //c 'build\chunks\c15\run_cl_tests.bat'` (log `build/chunks/c15/cl_test.log`).
Flags: `/std:c++latest /W4 /WX /permissive- /EHsc /Zc:__cplusplus` plus C13/C14 AV definitions and `/external:anglebrackets /external:W0` for CommonLibF4/vcpkg headers (`build/chunks/c14/run_cl_tests.bat` pattern).

| Check | Raw Result |
|---|---|
| Standalone header compile (`include_scope_only.cpp`) | PASS (`cl` exit 0, 0 warnings/errors) |
| Standalone production `/c` compile (`D3D11StateScope.cpp`) | PASS (`cl` exit 0, 0 warnings/errors) |
| Focused test executable link | `D3D11StateScopeTests.exe` built, exit 0, 0 warnings/errors |
| Test executable under batch | `TEST_EXIT=0` |
| Direct rerun (`D3D11StateScopeTests.exe`) | `DIRECT_EXIT=0` |
| WARP creation | `D3D11_DRIVER_TYPE_WARP`, feature level `0xB000`, `HRESULT=0x00000000` (probe); device creation in tests succeeded |
| Snapshot / limits raw output | `SNAPSHOT_SIZE_BYTES=7984`, `LIMITS VB=32 CB=14 SRV=128 SAMP=16 RTV=8 VP=16 SC=16 CLASS=256` |
| Linked shader interface slots | `VS_CLASS_INTERFACE_SLOTS=2`, `PS_CLASS_INTERFACE_SLOTS=2` (compiled with `D3DCOMPILE_SKIP_OPTIMIZATION`, real `CreateClassInstance` instances bound) |
| State mutation comparison | `MUTATION_CASES=30 DETECTED_BOTH=30 DETECTED_SNAPSHOT=30 NON_RESTORING=30` (30/30 sub-classes changed individually and restored manually; A vs full B scope restore verified via snapshot `Compare` and direct D3D Gets) |
| Allocation measurement | `STEADY_STATE_NEW_CALLS=0` |
| Reference balance | `REF_BALANCE_TRACKED_OBJECTS=64 REF_MISMATCHES=0 TOTAL_REF_DELTA=0 CONTEXT_REFCOUNT_NOW=1` |
| Summary line | `SUMMARY cases=9 checks=346 failures=0 snapshot_size=7984` |
| Failure/reuse paths exercised | Null context capture on empty and populated snapshot; `Restore(nullptr)`; uncaptured `Restore`/`Compare`; snapshot reuse A->B and B->null; VS pre-query overflow (257/300), VS fill post-check overflow (300), VS pre/fill mismatch (3 vs 2); PS pre/fill overflow and mismatch; viewport overflow (17) and mismatch (4 vs 3); scissor overflow (17) and mismatch (4 vs 3); late failure partial-ref cleanup; scope constructed on failing fake context (0 `SetCalls`, no destructor restore of partial state); early return, normal return, `throw int`, `throw CustomError` stack unwinding, nested scopes; snapshot destructor non-restoring; explicit snapshot `Release()` non-restoring |
| Pass-through reader test | Pure 3-arg `EngineFrameReader::Read` seam on real WARP with stack AV fixtures: `before`/`after` snapshot equality, live Compare, frame `IsValid` and target pointers checked, explicit `Release()` ref balance, topology-pollution negative control detected, no `D3D11StateScope` and no engine dispatch restore |
| Standard CTest | `100% tests passed, 0 tests failed out of 14` (`14/14`), exit 0 (`build/chunks/c15/ctest.log`) |
| Forbidden-file hash check | `PRE_STATE_HASH_CHECKED=9 MISMATCHES=0` (`CMakeLists.txt`, `Composition.h/.cpp`, `main.cpp`, `StarRenderHook.h/.cpp`, `EngineFrameReader.h/.cpp`, `GATES_IMPLEMENTATION.md` all SHA-256 UNCHANGED) |
| `git status --short` | `?? .flybywire/active/2026-12-26_NewProject_StarrySkies/IMPEDIMENTS_C15.md` plus the three owned files (`D3D11StateScope.h`, `D3D11StateScope.cpp`, `D3D11StateScopeTests.cpp`); no commits/pushes/deploys |
| Gate verdicts (per D8) | Child static/WARP scope verification: PASS. Milestone G4 runtime (user checkpoint): PENDING. Frozen meta-gate G4: PENDING (not claimed, file unchanged). |

### Parent Integration Notes (CMake / DLL, Parent-Owned)

- Production DLL target `StarrySkies`: add `src/Infrastructure/Rendering/D3D11StateScope.h` and `.cpp`; link `d3d11.lib` (DXGI types only in header enums; `d3dcompiler` not used by production `.cpp`).
- Suggested test registration via existing `add_starry_test` helper (CMakeLists pattern lines 83-94, 170-187):
  - Sources: `src/Infrastructure/Rendering/D3D11StateScope.cpp`, `src/Infrastructure/F4SE/RuntimeSupport.cpp`, `src/Infrastructure/F4SE/StarRenderHook.cpp`, `src/Infrastructure/F4SE/EngineFrameReader.cpp`, `tests/Infrastructure.Tests/D3D11StateScopeTests.cpp`.
  - `target_link_libraries(Infrastructure.D3D11StateScope PRIVATE CommonLibF4::CommonLibF4 d3d11 d3dcompiler dxgi)` (spdlog/fmt and Win32 system libs come through CommonLibF4 usage requirements as in `Infrastructure.StarRenderHook`).
  - MSVC options: `/external:anglebrackets /external:W0` on the test target (same as `Infrastructure.StarRenderHook`/`EngineFrameReader` at `CMakeLists.txt:185-186`) because `D3D11StateScopeTests.cpp` includes `<F4SE/Impl/PCH.hpp>` and RE BSGraphics headers. CommonLibF4 interface target already defines `NOMINMAX=1` and `WIN32_LEAN_AND_MEAN=1` (`commonlibf4-src/CMakeLists.txt:130,132`).
- Pass-through runtime wrapper guidance for parent Composition frame-reader override (not implemented by child): capture before snapshot, call `EngineFrameReader::Read(context)`, capture after snapshot, compare, `Release()` both, record bounded equality flag; never wrap original engine dispatch in `D3D11StateScope` or call `Restore` around dispatch (`CHUNK_15_CONTRACT.md:27`).

### Deliverable File SHA-256 (at verification time; `IMPEDIMENTS_C15.md` self-hash omitted)

- `4ccf278286b86ee138f6c4be14696d4929da5880e44301948c4e3592d62f5ca3`  `src/Infrastructure/Rendering/D3D11StateScope.h`
- `7c1687c13853c4340bc1fc2bf211ac9b9cfd79bd2b842c3f96564122b52c029b`  `src/Infrastructure/Rendering/D3D11StateScope.cpp`
- `993bf83a150b3475c19184c64ba3b96fada32df77f21f2584305398a3be33216`  `tests/Infrastructure.Tests/D3D11StateScopeTests.cpp`
