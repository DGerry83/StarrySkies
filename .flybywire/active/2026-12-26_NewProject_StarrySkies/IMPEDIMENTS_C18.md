# C18 Impediments and Phase 0 Rulings — Hook Disposition and Render Thread Adapter

Date: 2026-12-26
Scope of this delegation: `src/Infrastructure/F4SE/StarRenderHook.h/.cpp` and `tests/Infrastructure.Tests/StarRenderHookTests.cpp` plus this file (Composition, CMake, deployment, shared logs, and commits parent-owned).
Status: Phase 0 D1–D5 all ACCEPTED by parent; rulings recorded below. Open impediments: 0.

## Pre-Phase-0 Baseline (Raw)

- HEAD: `ac46cc9 docs: define RealSky rendering integration contract`.
- `git status --short`:
  ```text
  ?? .flybywire/active/2026-12-26_NewProject_StarrySkies/IMPEDIMENTS_C17.md
  ?? src/Application/Rendering/IRenderThread.h
  ?? src/Application/Rendering/RenderSession.cpp
  ?? src/Application/Rendering/RenderSession.h
  ?? tests/Application.Tests/RenderSessionTests.cpp
  ```
- Recent commits: `ac46cc9` (C18 contract), `1df0bb9` (C16 renderer), `f2c5ae7` (C17 contract), `08c77e1` (close OG pass-through milestone G4).
- Environment cache `.flybywire/knowledge/ENVIRONMENT.md`: root `C:/Users/Matt/source/repos/Starry Skies`, Git Bash `/usr/bin/bash` 5.2.37(1)-release, chaining `&&`. Verify probe `bash --version && pwd` exit 0. 0 code/test files modified in Phase 0.

## Disagreements / Ambiguities and Proposed Resolutions

### D1 — Delegated scope vs `CHUNK_18_CONTRACT.md` full scope and actual C17/CMake tree state

Evidence:
- `CHUNK_18_CONTRACT.md:9-11,20-21,38-40` includes Composition construction of C09/C12/C16/C17 objects, `RealSky.bin` staging to `dist/StarrySkies-DEV`, CMake integration, OG runtime log/capture checkpoint, and standard CTest `(17 targets)`.
- Delegation prompt restricts edits to `StarRenderHook.h/.cpp`, `StarRenderHookTests.cpp` (+ `IMPEDIMENTS_C18.md`), forbids Composition/CMake/shared docs/deployment/commits/runtime, and lists tests for hook disposition and `HookRenderThread` only.
- Prompt states C16/C17 complete and committed; `git status --short` shows C17 `IRenderThread.h`, `RenderSession.h/.cpp`, `RenderSessionTests.cpp` (and `IMPEDIMENTS_C17.md`) untracked. `CHUNK_MAP.md:25` still lists C17 `Pending`; `CHUNK_MAP.md:80` lists `IRenderThread` from C17; `CHUNK_MAP.md:26` C18 description differs from hook/thread work.
- `CMakeLists.txt:198-204` already contains target `Infrastructure.StarRenderHook` with sources `RuntimeSupport.cpp`, `StarRenderHook.cpp`, `EngineFrameReader.cpp`, `StarRenderHookTests.cpp`, linked `CommonLibF4::CommonLibF4`, flags `/W4 /permissive- /EHsc /WX` (`CMakeLists.txt:115-118`) and `/external:anglebrackets /external:W0` (`CMakeLists.txt:213`). `RenderSession.cpp` and `RenderSettingsValidator.cpp` are not in that target's source list.

Proposed resolution (ACCEPT / REJECT / MODIFY):
- Implement only the delegated hook/thread scope; leave C17 untracked files and `CHUNK_MAP` untouched for parent.
- Keep `StarRenderHookTests.cpp` free of out-of-line `RenderSession` calls so the existing `Infrastructure.StarRenderHook` CMake target (`CMakeLists.txt:198-204`) compiles and links without CMake edits. `HookRenderThread` uses only header-only `IRenderThread.h` and `Result.h` — no new link libraries or CMake changes needed. Disposition tests drive `DispatchCallback` test doubles returning `Consumed`/`RunOriginal` (simulating session/backend success, valid-empty success, and failure).
- Report covered verification only for focused tests and existing CTest regression (current tree count; parent owns final 17-target CTest and OG runtime checkpoint). Make no runtime or G5 completion claim.

### D2 — Dispatch callback signature, setter name, ordering, and `ProcessPass` return value

Evidence:
- `CHUNK_18_CONTRACT.md:18,24-25` specifies `StarDispatchDisposition { RunOriginal, Consumed }` and "dispatch callback registration" but does not fix the callback parameter list or setter function name.
- `StarRenderHook.h:21-23` existing callbacks are plain non-capturing C function pointers (`DiagnosticCallback`, `FrameCallback = void(*)(const StarRenderPassContext&, const EngineFrame&)`, `FrameReaderFunction`). `SetCallbacks` (`StarRenderHook.h:180-183`) is uninstalled-only and is already called by `src/Composition.cpp:154` with three arguments (`&ReportDiagnostic`, `&ReportFrame`, `&ReadFrameWithStateCheck`); its signature must not change to keep existing callers compiling.
- `StarRenderHook.cpp:523-563` `ProcessPass` currently returns `void`, runs bounded `DiagnosticCallback` events, reads frame and calls `FrameSink` only inside `if (IsEligiblePass(context))`, then calls `original(pass)` once at the end. `RenderSession.h:12-13` comment already specifies C18 mapping: `Render().HasValue()` (including valid-empty zero-draw) → `Consumed`, `HasError()` → `RunOriginal`, non-eligible passes never call `Render()`.

Proposed resolution (ACCEPT / REJECT / MODIFY):
- `enum class StarDispatchDisposition { RunOriginal = 0, Consumed = 1 };` and `using DispatchCallback = StarDispatchDisposition(*)(const StarRenderPassContext& context, const EngineFrame& frame);` (plain non-owning function pointer matching existing `FrameCallback` style; Composition bridges to its session runtime via its own file-scope state, matching `Composition.cpp:27` pattern).
- New uninstalled-only setter on `StarRenderHook`: `static bool SetDispatchSink(DispatchCallback dispatchSink) noexcept;` returning `false` (no change) when `g_hookState.Installed`, otherwise setting `g_hookState.DispatchSink = dispatchSink` (`nullptr` clears it) and returning `true`. `SetCallbacks` signature and behavior stay unchanged (never clears or overrides `DispatchSink`).
- `ProcessPass` return type changed `void` → `StarDispatchDisposition` (not `[[nodiscard]]`; all existing statement-style callers ignoring the return value compile unchanged). Returns `Consumed` only when an eligible pass invoked a non-null `DispatchSink` which returned `Consumed` and original was skipped; otherwise returns `RunOriginal`.
- Exact order on an **eligible** pass: (1) sequence/invocation/eligible counters + bounded `DiagnosticCallback` first-invocation/first-eligible events (unchanged); (2) compute one `EngineFrame frame` via `FrameReaderOverride` or `EngineFrameReader::Read(context)` if `FrameSink != nullptr || DispatchSink != nullptr`; (3) call `FrameSink(context, frame)` if non-null; (4) call `DispatchSink(context, frame)` if non-null (after frame read and diagnostic frame sink, before original); (5) if `DispatchSink` null or returned `RunOriginal`, call `original(pass)` once (if `original != nullptr`) and return `RunOriginal`; if returned `Consumed`, skip `original` and return `Consumed`.
- On non-eligible/null/invalid-vtable pass: no frame read, no `FrameSink`, no `DispatchSink`; call `original(pass)` once (if `original != nullptr`); return `RunOriginal`. No callback can change frame-computation gating, eligibility, or ordering.

### D3 — Hook handling of invalid frame / callback authority / exceptions

Evidence:
- `RenderSession.cpp:74-79` already maps `!frame.IsValid` to `Failure` (`InvalidArgument`, `VanillaFallback`); production DispatchSink mapping `HasValue()→Consumed`/`HasError()→RunOriginal` therefore yields `RunOriginal` for invalid frames (`RenderSession.h:12-13`).
- `CHUNK_18_CONTRACT.md:24-25` states dispatch sink returns `Consumed` only on session/backend success and errors return `RunOriginal`. `ProcessPass` is currently `noexcept` (`StarRenderHook.h:187`) and `FrameCallback` typedef has no `noexcept` qualifier.

Proposed resolution (ACCEPT / REJECT / MODIFY):
- Hook does not itself return `Consumed` and honors an eligible-pass `DispatchSink` return of `Consumed` (skipping original) vs `RunOriginal` (calling original once); it does not add a second competing policy layer that overrides a well-formed `Consumed` from a test double when testing "valid-empty consumed" or session mapping. Production `DispatchSink` supplied by parent/Composition enforces `HasValue()`/`HasError()` mapping (and thus `frame.IsValid` errors → `RunOriginal`).
- Keep `DispatchCallback` typedef without `noexcept` qualifier (matching `FrameCallback`); `ProcessPass` remains `noexcept` and callbacks must not throw across the native detour (no exception handling/allocations added to hot path).

### D4 — `HookRenderThread` class interface, hook registration, thread-ID latching, and "reset on install/clear" meaning

Evidence:
- `IRenderThread.h:10-19` pure virtuals: `bool IsRenderThread() const noexcept`, `Result<Unit> Invoke(std::function<Result<Unit>()>)` (no `noexcept`), `Unit Reject(const Error&)`, virtual destructor; comment requires wrong-thread `Invoke` to call neither `task` nor `Reject` and return `Failure(InvalidArgument)`.
- `RenderSession.cpp:30,40` calls `Invoke` for cold publication and `RenderSession.cpp:55` checks `IsRenderThread()` on every `Render`. Therefore thread ID cannot be lazily recorded inside `IsRenderThread()` or inside `Invoke()` without letting a non-render caller self-designate or failing initial publication.
- `CHUNK_18_CONTRACT.md:26-27` says `HookRenderThread` records the engine dispatch thread on "the first invocation", `Reject` is a no-op value return, "Composition owns the concrete ... thread/session ... Dependencies are non-owning". Prompt adds "Reset thread ID on install/clear" without defining `clear`.
- Windows thread ID 0 is never a valid `GetCurrentThreadId()` result and serves as clean `uint32_t` unset sentinel (header need not include `<Windows.h>` if storage is `std::uint32_t`).

Proposed resolution — Option A (Composition-owned `HookRenderThread`, non-owning registration with hook) (ACCEPT / REJECT / MODIFY):
- Class `HookRenderThread final : public IRenderThread` in `StarRenderHook.h` (header includes `Application/Rendering/IRenderThread.h`; `<functional>` and `<cstdint>` available; no `<Windows.h>` in header):
  - `HookRenderThread() noexcept = default;`, deleted copy/move ctor/assignment, `~HookRenderThread() override = default;`
  - `bool IsRenderThread() const noexcept override` → `ThreadId != 0 && ThreadId == GetCurrentThreadId()` (called in `.cpp`).
  - `Result<Unit> Invoke(std::function<Result<Unit>()> task) override` → if `!task` or `!IsRenderThread()`, return `Result<Unit>::Failure` with `Error{ Code = ErrorCode::InvalidArgument, Message = ..., Field = "task" or "thread" }` and call neither `task` nor `Reject`; otherwise return `task()` synchronously on the current thread (exact task result propagated unchanged).
  - `Unit Reject(const Error&) override` → returns `Unit{}` with zero side effects (`reason` unused).
  - `void RecordDispatchThread() noexcept` → latches `ThreadId = GetCurrentThreadId()` only when `ThreadId == 0` (first call after reset wins; subsequent calls from any thread leave it unchanged).
  - `void Reset() noexcept` → sets `ThreadId = 0` (explicit "clear").
  - `std::uint32_t GetRecordedThreadId() const noexcept` → returns stored `ThreadId` value (0 when reset/unset) for diagnostics/tests.
- Hook registration on `StarRenderHook`: `static bool SetRenderThread(HookRenderThread* renderThread) noexcept;` — uninstalled-only setter for non-owning pointer (`nullptr` clears registration); when registration changes or is cleared, calls `Reset()` on the previously registered non-null instance so no stale thread ID remains.
- Recording hook integration: `ProcessPass` calls `RecordDispatchThread()` on the registered `HookRenderThread` at entry (first hook dispatch invocation latches, including first invocation even if its pass is non-eligible — all entries to this geometry dispatch are engine render dispatches). If Composition prefers only eligible passes latch, MODIFY that clause.
- Reset semantics: registered `HookRenderThread->Reset()` is called on `InstallImpl` before patch enabling (alongside sequence/counter reset) and on successful uninstalled transition in `Shutdown()` (before `ClearResourceFields`, while pointer still registered; non-owning pointer registration itself is retained across `Install`/`Shutdown` unless `SetRenderThread` explicitly changed/cleared it). `ClearResourceFields()` (used on failed-install cleanup too) also calls `Reset()` on a registered non-null `HookRenderThread` before clearing its pointer fields — ensure double-reset is idempotent (setting 0 twice is a no-op).
- Unset state behavior: a default-constructed `HookRenderThread` before any `ProcessPass`/Install-reset/record has `GetRecordedThreadId()==0`, `IsRenderThread()==false`, and `Invoke` returns `InvalidArgument` with zero task/Reject calls. `Invoke` itself never calls `Reject` on any path.

Alternative Option B (only if parent prefers): hook owns one internal static `HookRenderThread` exposed via `StarRenderHook::GetRenderThread()` with automatic recording and reset, no `SetRenderThread` needed — noted tradeoff: less aligned with `CHUNK_18_CONTRACT.md:27` "Composition owns the concrete ... thread".

### D5 — Focused build/test runner and regression baseline

Evidence:
- Prompt: "use the existing focused C14 build setup". Existing setup lives in gitignored `build/chunks/c14/` (`run_cl_tests.bat` compiles standalone headers, `/c` production objects, links `StarRenderHookTests.exe` and `EngineFrameReaderTests.exe` via `cl.exe` from `vcvars64.bat` and runs both).
- Current tree `ctest` count is 16 per `IMPEDIMENTS_C17.md:46` (parent concurrently adding C17 target for 17 per `CHUNK_18_CONTRACT.md:38`). Current `StarRenderHookTests.cpp` is linked in CMake target `Infrastructure.StarRenderHook` (`CMakeLists.txt:198-204`) as well as by the `cl` batch script.

Proposed resolution (ACCEPT / REJECT / MODIFY):
- Reuse `build/chunks/c14/` `cl` batch setup (same C14 sources: `RuntimeSupport.cpp`, `StarRenderHook.cpp`, `EngineFrameReader.cpp`, `StarRenderHookTests.cpp`; also run `EngineFrameReaderTests.exe` regression so R2 reader checks remain verified), saving logs under `build/chunks/c14/` (ignored). No tracked CMake edits.
- Run existing `ctest` regression and `tools/verify_plugin.py` on the current pre-existing built DLL; report actual counts and parent-owned remaining C18 CMake/staging/runtime items without claiming them.

## Parent Rulings (2026-12-26)

| Item | Ruling | Parent ruling text |
|---|---|---|
| D1 | ACCEPT | Accept delegated subset. Tests use only test doubles and existing C14 link dependencies; parent owns C17/CMake/Composition/staging/runtime. |
| D2 | ACCEPT | Accept exact enum/callback/setter/order and changing `ProcessPass` return to `StarDispatchDisposition`; existing statement-style calls remain compatible. |
| D3 | ACCEPT | Hook honors the sink's disposition without inventing Consumed; production session enforces frame validity. Callbacks must not throw across the detour. |
| D4 | ACCEPT (Option A) | Option A with Composition-owned `HookRenderThread` and uninstalled-only non-owning `SetRenderThread` registration. Latch on the first engine dispatch including non-eligible passes, never in IsRenderThread/Invoke. Reset registered thread at install/clear as proposed, preserve registration for reinstall unless explicitly changed/cleared, and reject null/wrong-thread tasks with zero task/Reject calls. |
| D5 | ACCEPT | Reuse focused C14 build/tests and current regression; parent handles 17-target integration. |

Implementation file scope for this pass: `StarRenderHook.h`, `StarRenderHook.cpp`, `StarRenderHookTests.cpp`, and this file. `EngineFrameReaderTests.cpp` and `EngineFrameReader.h/.cpp` are not edited.

## Post-Implementation Verification (Raw)

| Check | Command / Path | Raw Result |
|---|---|---|
| Focused MSVC batch (`run_cl_tests.bat` in `build/chunks/c14/`) | `MSYS2_ARG_CONV_EXCL='*' cmd.exe /c run_cl_tests.bat` (`cl.exe` 19.44.35228 via `vcvars64.bat`, `/std:c++latest /W4 /WX /permissive- /EHsc /Zc:__cplusplus`, C13 AV defs + `/external:anglebrackets /external:W0`) | `BASH_PIPE_EXIT=0`, 0 warnings, 0 errors; header standalone 2/2; standalone `/c` production 2/2 |
| `StarRenderHookTests.exe` (focused `cl` and direct) | `build/chunks/c14/StarRenderHookTests.exe` | `StarRenderHookTests cases=32 checks=671 failures=0`, `PASS: StarRenderHookTests`, exit `0` |
| `EngineFrameReaderTests.exe` regression (`cl`) | `build/chunks/c14/EngineFrameReaderTests.exe` (source untouched; C15/C16 on-disk version) | `EngineFrameReaderTests cases=5 checks=140 failures=0 com_addref_calls=0 com_release_calls=0 com_other_calls=0`, `PASS: EngineFrameReaderTests`, exit `0` |
| Unmodified CMake target builds (existing `CMakeLists.txt`) | `cmake.exe --build build/windows-msvc-release --config RelWithDebInfo --target Infrastructure.StarRenderHook Infrastructure.EngineFrameReader Infrastructure.D3D11StateScope` | `CMAKE_BUILD_EXIT=0` (all 3 `.vcxproj -> .exe` lines present; 0 `warning C` / `error` matches in `c18_cmake_build.log`). CMake targets only — plugin `StarrySkies.dll` target not built. |
| Current standard CTest | bundled `ctest.exe --test-dir build/windows-msvc-release -C RelWithDebInfo --output-on-failure` | `100% tests passed, 0 tests failed out of 16`, `Total Test time (real) = 3.62 sec`, `CTEST_EXIT=0` (test #13 `Infrastructure.StarRenderHook` PASS includes new 671 checks) |
| Measured steady-state `operator new` windows (test-exe counter) | `StarRenderHookTests.cpp` | 200 `ProcessPass` calls with both `FrameSink` and `DispatchSink` active: `newCalls == 0`; 100 owner `Invoke` calls of small SBO lambda: `newCalls == 0` (asserted by passing checks) |
| Scope / hashes | `git status --short`, `sha256sum` | Only `StarRenderHook.h`, `StarRenderHook.cpp`, `StarRenderHookTests.cpp` tracked-modified (`3 files changed, 698 insertions(+), 6 deletions(-)`); `IMPEDIMENTS_C18.md` new untracked. Pre-existing untracked C17 files (`IMPEDIMENTS_C17.md`, `IRenderThread.h`, `RenderSession.cpp/.h`, `RenderSessionTests.cpp`) untouched. `CMakeLists.txt` (`9d31c092...`), `Composition.cpp` (`c5f64ee1...`), `EngineFrameReader.h/.cpp`, `EngineFrameReaderTests.cpp` hashes unchanged from pre-edit check (C15/C16 baseline). No commits/pushes/deployment. |
| CTest target count | `CHUNK_18_CONTRACT.md:38` expects 17 targets | Current configured suite is 16 (`16/16` PASS); C17 test registration into CMake is parent-owned per D1/D5 ruling. |

## Native-Interop Verdicts (`reference/08-native-interop.md`)

1. **Process-global state**: PASS (justified, unchanged policy). `g_hookState` remains the single process-global hook state struct required by fixed `void __fastcall(void*)` detour signature; it adds non-owning `DispatchCallback DispatchSink` function pointer and non-owning `HookRenderThread* RenderThread` pointer (both default `nullptr`, never owning heap objects). No DLL search path, environment, CWD, registry, OS global hook, or second device changes. Setters are uninstalled-only; `ProcessPass` only dereferences non-null registered pointers on the current hook invocation. Caller lifetime contract: Composition must uninstall hook via `StarRenderHook::Shutdown()` (and clear `SetDispatchSink(nullptr)` / `SetRenderThread(nullptr)` while uninstalled) before destroying `HookRenderThread` or session objects referenced by callbacks; callback function pointers persist across `Shutdown`/`Install` unless explicitly cleared (same persistence rule as pre-existing `FrameSink`).
2. **Hot-path allocation**: PASS (zero steady-state allocation in hook/disposition/frame-read path, measured). `ProcessPass` allocates nothing (no `new`/STL heap/string formatting/locks; `ProcessPass` grep for `new`/`malloc`/`std::string` = 0 matches) — verified `0` `operator new` calls over 200 mixed passes with both frame and dispatch sinks active. `HookRenderThread` hot-path methods (`IsRenderThread`, `RecordDispatchThread`, `Reset`, `GetRecordedThreadId`, `Reject`) do no allocation and no OS state changes (`GetCurrentThreadId()` only). `Invoke` is cold publication only: zero allocation measured for small SBO tasks; failure paths construct one `InvalidArgument` `Error` string (`field="task"` or `"thread"`), permitted by `CHUNK_18_CONTRACT.md:33`. `Invoke` never calls `Reject` (0 `Reject(` calls inside `Invoke` body; `Reject` itself returns `Unit{}` with no side effects).
3. **Resource-acquisition symmetry / thread lifecycle**: PASS (non-owning, symmetric, reset rules verified). Hook acquires no new handles/COM pointers/D3D objects for dispatch or thread adapter; trampoline allocation/protection/restore symmetry unchanged (all pre-existing C14 install/shutdown failure and R1 rollback-failure tests still pass). `HookRenderThread` latches thread ID only in `ProcessPass` via `RecordDispatchThread` (never in `IsRenderThread` or `Invoke`), resets on `InstallImpl` before patch enabling, on uninstalled `ClearResourceFields`/`Shutdown` uninstalled transition, on `CleanupFailedInstall`, and on `SetRenderThread` registration change/clear; non-owning registration pointer survives `Shutdown`/`Install` unless explicitly changed/cleared. All `SetRenderThread`/`SetDispatchSink` mutation setters reject (`return false`, zero state change) while `Installed`. Runtime thread-identity proof in game remains with C18 OG runtime checkpoint (not claimed here).

## Covered Gate Verdicts

| Gate | Verdict | Basis |
|---|---|---|
| Focused chunk compile + behavioral verification (`CHUNK_18_CONTRACT.md:37` delegated subset) | PASS (delegated subset) | 0 warnings/errors; `StarRenderHookTests` `cases=32 checks=671 failures=0`; `EngineFrameReaderTests` `140/140`; all 8 delegated verification items tested and passing |
| Existing CTest regression | PASS | `16/16` targets pass, exit 0; 3 hook-linked CMake test targets build unmodified with exit 0 |
| CTest 17-target criterion (`CHUNK_18_CONTRACT.md:38`), rebuilt DLL/plugin verifier, MO2 staging/hash, `RealSky.bin` byte check | PENDING parent | Parent-owned CMake/Composition/C17 registration/staging/build per D1/D5 |
| Milestone G5 (`CHUNK_MAP.md:103`) and frozen `GATES_IMPLEMENTATION.md` G4/G5 rows | PENDING (no runtime claim) | OG runtime RealSky render, capture, double-draw check, and user visual review not performed by this scope; frozen files untouched |

## Parent Composition Wiring Notes (Raw API Contract)

- Construct `HookRenderThread` in `Composition` (stack/value member in runtime owner), pass it by reference as `IRenderThread&` to `RenderSession(backend, thread)`, call `StarRenderHook::SetRenderThread(&thread)` while uninstalled before `StarRenderHook::Install(support)`.
- Register dispatch callback with `StarRenderHook::SetDispatchSink(&DispatchBridge)` while uninstalled. Signature is `StarDispatchDisposition(*)(const StarRenderPassContext&, const EngineFrame&)` (non-capturing function pointer; bridge via file-scope runtime pointer as `Composition.cpp` already does for `g_diagnostics`). Production bridge maps `session.Render(frame).HasValue()` → `StarDispatchDisposition::Consumed` (including valid-empty zero draw) and `.HasError()` → `RunOriginal`. First-RealSky-load/cold-publication logic inside bridge should use the registered `HookRenderThread` (latches on first engine dispatch before bridge runs; `Invoke` works synchronously on that same thread because `ProcessPass` latches at entry before diagnostics/frame read/`DispatchSink`).
- `SetCallbacks(diagnostic, frameSinkOrNull, frameReaderOverrideOrNull)` signature unchanged. Frame is computed whenever `frameSinkOrNull != nullptr || DispatchSink != nullptr`; `DispatchSink` runs after `FrameSink` and diagnostics and before any original call. `SetCallbacks` never clears `DispatchSink`.
- Uninstall order on shutdown (per `RenderSession.h` / C17 D8): `StarRenderHook::Shutdown()` first; once it succeeds, `SetDispatchSink(nullptr)` and `SetRenderThread(nullptr)` (uninstalled-only, return true) before `session.Shutdown()` / backend/session/thread destruction. If `Shutdown()` fails, hook may still be installed (`Installed` true) and callbacks/thread ID remain intact for safe retry — keep session/backend alive until uninstall succeeds.
