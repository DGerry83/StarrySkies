# C17 Impediments and Phase 0 Rulings — Render Session and Thread Contract

Date: 2026-12-26
Chunk: C17 (`CHUNK_17_CONTRACT.md`)
Contract commit: `f2c5ae7` (`docs: define render session contract`)
Status: Phase 0 items D1–D9 all ACCEPTED by parent. Open impediments: 0.

## Pre-Implementation Baseline (Raw)

| Check | Result |
|---|---|
| Git HEAD | `f2c5ae7` |
| `git status --short` before C17 work | `M CMakeLists.txt`, `M src/Infrastructure/F4SE/EngineFrameReader.cpp`, `M src/Infrastructure/F4SE/EngineFrameReader.h`, `M src/Infrastructure/F4SE/StarRenderHook.h`, `M tests/Infrastructure.Tests/D3D11StateScopeTests.cpp`, `M tests/Infrastructure.Tests/EngineFrameReaderTests.cpp`, untracked `.flybywire/active/2026-12-26_NewProject_StarrySkies/IMPEDIMENTS_C16.md`, `cmake/`, `shaders/ShaderLayout.hlsli`, `shaders/StarMotion.pixel.hlsl`, `shaders/StarSplat.pixel.hlsl`, `shaders/StarSplat.vert.hlsl`, `src/Application/Rendering/IRenderBackend.h`, `src/Application/Rendering/RenderFrame.h`, `src/Infrastructure/Rendering/D3D11StarRenderer.cpp`, `src/Infrastructure/Rendering/D3D11StarRenderer.h`, `tests/Infrastructure.Tests/D3D11StarRendererTests.cpp` |
| Pre-state artifacts | `build/chunks/c17/pre/state.txt` (HEAD + status + diff, gitignored via `.gitignore:1`) |
| Environment cache | `.flybywire/knowledge/ENVIRONMENT.md` root matches `C:/Users/Matt/source/repos/Starry Skies`; verify probe `pwd && ls ...` exit `0` |
| Shell / chaining | Git Bash `/usr/bin/bash`, GNU bash `5.2.37(1)-release (x86_64-pc-msys)`; chaining `&&` |
| MSVC | `C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat` -> `cl.exe` `19.51.36248` x64; empty-TU compile `/std:c++latest /W4 /WX /permissive- /EHsc /Zc:__cplusplus` `msvc_probe_exit=0` (`build/chunks/c17/pre/probe_msvc2.log`); root probe `probe.obj` removed |
| Owned path R/W | `RW_OK` for `src/Application/Rendering` and `tests/Application.Tests` |
| C17 code files before ruling | `0` |

## Parent Rulings (2026-12-26)

| Item | Ruling | Required adjustment / locked behavior |
|---|---|---|
| D1 | ACCEPT | `IRenderBackend.h` is a read-only C16 dependency; parent owns `CHUNK_MAP` status updates. C17 edits only `IRenderThread.h`, `RenderSession.h/.cpp`, `RenderSessionTests.cpp` (+ this file). |
| D2 | ACCEPT | `IRenderThread` pure virtual signatures: `IsRenderThread() const noexcept -> bool`, `Invoke(std::function<Result<Unit>()>) -> Result<Unit>`, `Reject(const Error&) -> Unit`, virtual destructor. `Invoke` is synchronous/bounded (never queues). Wrong-thread `Invoke` returns `Failure(InvalidArgument)` only and calls neither `task` nor `Reject`. Production thread adapter is C18/parent scope. |
| D3 | ACCEPT | Public API: `RenderSession(IRenderBackend&, IRenderThread&) noexcept`, `PublishCatalogState(const CatalogLoadState&) -> Result<Unit>`, `PublishSettings(const RenderSettings&) -> Result<Unit>`, `Render(const EngineFrame&) -> Result<RenderMetrics>`, `GetState() const noexcept -> RendererState`, `ReadStatistics() const -> DiagnosticsSnapshot`, `Shutdown() -> Result<Unit>`. Cold publication uses synchronous `renderThread.Invoke` and copies into stored state inside task, no `UploadCatalog` call. Wrong-thread publication leaves stored state unchanged. `GetState` returns enum only. |
| D4 | ACCEPT | Select only `CatalogLoadState::ActiveCatalog` for all statuses (`Ready`, `Loading`, `Failed`); ignore `PreviousCatalog`. Any status without `ActiveCatalog` falls back (`InvalidArgument`, field `"catalog"`, state `VanillaFallback`) with zero backend calls. |
| D5 | ACCEPT | Store `RendererState` directly (`Initializing` initial; `Active` on success including repeats/recovery; `VanillaFallback` on failure/shutdown). Never enters `UnsupportedRuntime`. |
| D6 | ACCEPT | `Render` precheck order: (1) `shutdown_` / wrong thread -> `InvalidArgument` (`"session"` / `"thread"`), `VanillaFallback`, 0 backend calls, no `Reject`; (2) missing `ActiveCatalog` -> `InvalidArgument` `"catalog"`, 0 backend calls; (3) `BloomMode != Game` / nonfinite / invalid `RenderSettings` -> `InvalidArgument` `"settings"`, 0 `Resize`/`Render`; (4) `!frame.IsValid` -> `InvalidArgument` `"frame"`, 0 `Resize`/`Render`; (5) `Resize` error -> propagate unchanged, skip `backend.Render`; (6) `backend.Render` error -> propagate unchanged. Success returns backend `RenderMetrics` unchanged and sets `Active`. No session `UploadCatalog` or per-frame catalog equality check. |
| D7 | ACCEPT | `GetState` local. `ReadStatistics` forwards directly to `backend.ReadStatistics()` without a thread gate. `Shutdown` calls `backend.Shutdown()` directly on caller-guaranteed render thread. |
| D8 | ACCEPT | C18 must uninstall/disable hook before `session.Shutdown()` (caller contract; session never touches hook). First `Shutdown` calls backend once, latches `shutdown_` and `VanillaFallback` even on error, and returns backend result. Repeat `Shutdown` returns `Success(Unit{})` without another backend call. `Render` after shutdown fails `InvalidArgument` with 0 backend calls. Destructor does not auto-shutdown. |
| D9 | ACCEPT | C18 owns hook callback/disposition/thread adapter changes and never edits in C17. `Render` `HasValue()` (including valid-empty zero-draw) maps to `Consumed`; any `HasError()` or non-eligible pass maps to `RunOriginal` (original exactly once). |

## Post-Implementation Verification Evidence (Raw)

| Check | Raw result | Log / path (under gitignored `build/chunks/c17/`) |
|---|---|---|
| Standalone header TU (`IRenderThread.h` + `RenderSession.h` only) | `header_probe_compile_exit=0` | `build_and_test.bat`, `run3.log` |
| `RenderSession.cpp` standalone `/c` compile | `session_compile_exit=0` | `run3.log` |
| Focused compile/link flags | `/nologo /std:c++latest /W4 /WX /permissive- /EHsc /Zc:__cplusplus /O2 /MD /DNDEBUG /I src` | `build_and_test.bat` |
| Focused test build (`RenderSession.cpp`, `RenderSettingsValidator.cpp`, `RenderSessionTests.cpp`) | `test_build_exit=0`; `grep -ci "warning\|error C" run3.log` = `0` | `run3.log` |
| Focused run 1 (passing build) | `test_run_exit=0`; `RenderSessionTests cases=16 checks=173 failures=0`; `SUMMARY: cases 16/16 checks 173/173 failures 0` | `run3.log` |
| Focused run 2 (repeat) | `run2_exit=0`; `RenderSessionTests cases=16 checks=173 failures=0` | `final_run2.log` |
| Steady-state allocation window | `ALLOC_LOOP newCalls=0 failures=0` over 200 `Render` + `GetState` + `ReadStatistics` iterations on unchanged catalog/settings | `run3.log` |
| Existing CTest | `ctest_exit=0`; `100% tests passed, 0 tests failed out of 16` (`Total Test time (real) = 3.45 sec`) | `ctest.log` |
| Layer-boundary grep on C17 production files | `d3d|windows.h|f4se|Infrastructure|GetCurrentThreadId|StarRenderHook|CreateInstance|new ` matches: `0` (grep exit `1`); `UploadCatalog|operator==` in `RenderSession.cpp` matches: `0` (grep exit `1`); test TU `#if defined(_WINDOWS_) || defined(_D3D11_H_) || defined(_F4SE_) #error` guard passes | — |
| C17 commits / pushes / deployment / CMake / frozen gates / Infrastructure / C16 edits | `0` (HEAD moved `f2c5ae7` -> `1df0bb9` externally by parent C16 commit during C17 verification) | — |
| Final `git status --short` | Only `IMPEDIMENTS_C17.md` and the four owned C17 files (all untracked) | — |

## Native-Interop Verdicts (`reference/08-native-interop.md`)

1. **Check 1 — Process-global state**: PASS (none). `IRenderThread.h` and `RenderSession.h/.cpp` create no globals/statics, mutate no DLL search path/env/CWD/registry/OS hooks, and install no engine hooks (`grep` for hook/D3D/Windows tokens = 0 matches). Session owns only non-owning pointers (`IRenderBackend*`, `IRenderThread*`), value copies of cold-published `CatalogLoadState`/`RenderSettings`, `RendererState`, and `bool shutdown_`. Test harness keeps all doubles stack/instance-scoped (global `operator new` counters are test-only instrumentation in the test exe, never deployed).
2. **Check 2 — Hot-path allocation**: PASS (zero steady-state allocation). Measured `operator new` calls = `0` across 200 consecutive `Render` + `GetState` + `ReadStatistics` calls on unchanged catalog/settings (with non-allocating test-double recording). Valid settings validation uses `RenderSettingsValidator::Validate` with zero `Errors` vector pushes (`RenderSettingsValidator.cpp:7-19,58-63`). Steady-state `Render` performs no `UploadCatalog`, no `Catalog` copy, and no catalog equality comparison (grep = `0`); only C16's own changed-catalog check runs inside `backend.Render`. Allocations occur only on cold publication (`CatalogLoadState` copy inside synchronous `Invoke`) and failure error strings (`InvalidArgument` messages or propagated backend `Error`).
3. **Check 3 — Resource-acquisition symmetry and hook-before-backend shutdown symmetry**: PASS (symmetric, non-owning). Session acquires no COM objects, handles, devices, contexts, or subscriptions and releases none directly; it never touches engine device/context and never calls `StarRenderHook`. Injected `backend` and `renderThread` references are non-owning. `Shutdown` is called by C18/parent only after hook uninstall/disable on the render thread (caller contract recorded in `RenderSession.h` and verified by order test `hook_uninstall -> backend_shutdown -> after_session_shutdown`). First `Shutdown` calls `backend.Shutdown()` once and latches `shutdown_=true` + `VanillaFallback` on both success and failure; repeat `Shutdown` calls backend `0` times and returns `Success(Unit{})`; subsequent `Render` makes `0` backend calls. Destructor performs `0` backend calls. Per C16 contract, `backend.Shutdown()` never releases the engine device/context.

## Covered Gate Verdicts

| Gate category | Verdict |
|---|---|
| Per-chunk compile gate (`INTEGRATION_CONTRACT.md:135` G3 / `GATES_IMPLEMENTATION.md:10` G3 C17 slice) | PASS (`0` warnings, `0` errors with `/W4 /WX /std:c++latest /permissive- /EHsc /Zc:__cplusplus`; new target registration by parent) |
| C17 focused behavioral verification (`CHUNK_17_CONTRACT.md:36-38`) | PASS (`cases=16 checks=173 failures=0`, exit `0`, two consecutive runs; existing CTest `16/16` pass) |
| Milestone G5 (`CHUNK_MAP.md:103`: RealSky renders in game, C16–C18) | PENDING C18 runtime proof. C17 does not install the render callback or claim in-game rendering (`CHUNK_17_CONTRACT.md:39`) |
| Frozen integration meta-gates `G4` and `G5` (`GATES_IMPLEMENTATION.md:11-12`) | PENDING parent/C18 wiring and final audit; `GATES_IMPLEMENTATION.md` untouched |
