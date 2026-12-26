# Chunk Contract: Render Session and Thread Contract
## Plan: Starry Skies
## Date: 2026-12-26
## Chunk ID: C17
## Advances Milestone: G5

### Scope
- Add Application-only render-thread and backend orchestration for one eligible star pass.
- Publish renderer state and diagnostics while preserving previous-ready catalogs and vanilla fallback.
- Define the hook disposition semantics consumed by C18: success consumes the pass; failure runs the original once.

### Inputs (must exist before starting)
- C16 `IRenderBackend`, `RenderFrame`, renderer metrics, and WARP-verified rendering behavior.
- C07 `RendererState`, C12 `CatalogLoadState`, C04 settings, and C14 hook/render-thread evidence.

### Outputs (must be created/changed)
- `src/Application/Rendering/IRenderThread.h`.
- `src/Application/Rendering/RenderSession.h/.cpp`.
- `tests/Application.Tests/RenderSessionTests.cpp`.
- `IRenderThread`: `IsRenderThread`, bounded `Invoke(std::function<Result<Unit>()>)`, and `Reject(const Error&)`.
- `RenderSession`: catalog-state/settings publication, `Render(const EngineFrame&) -> Result<RenderMetrics>`, `GetState`, `ReadStatistics`, and `Shutdown`.

### Constraints
- Application contains no D3D/F4SE/Windows types or concrete Infrastructure construction. Backend and thread policy are injected non-owning references.
- `IsRenderThread` must be true before any backend call. A wrong-thread call returns `InvalidArgument`, enters `VanillaFallback`, and performs no GPU work.
- `Invoke` executes only bounded owner-thread tasks and rejects other threads without executing the task. It is for cold publication, not per-frame queueing or allocation.
- Ready catalogs render. Failed catalog state with a retained active catalog continues using that previous-ready catalog. Failed state with no active catalog returns vanilla. Empty valid catalogs are success with zero draw and consume the pass.
- `Render` calls `Resize` then backend `Render` with the active catalog, current settings, and frame. Backend success enters `Active`; any validation/backend/device error enters `VanillaFallback` and returns an error so C18 invokes vanilla exactly once.
- `RenderSettings` must remain Game in C16/C17; Custom/Off returns fallback until C22.
- `Shutdown` releases the backend only after C18 uninstalls the hook. State becomes `VanillaFallback`; no engine device/context is released.
- No hot-path allocation except failure error strings. No per-frame catalog equality/upload duplication beyond C16's own changed-catalog check. `ReadStatistics` returns the backend's allocation-free snapshot; renderer state is read separately.
- C18 hook additions must compute a frame when either diagnostics or render sink is present, return `RunOriginal` for non-eligible/failure, and use `Consumed` only after a successful backend result. Existing C14 pass-through behavior remains the default.
- Record `reference/08-native-interop.md` verdicts: injected ownership, zero steady-state allocation, and hook-before-backend shutdown symmetry.

### Verification
- Test-only backend/thread doubles cover ready render, repeat unchanged catalog, valid-empty, previous-ready retention, no-catalog failure, Game/Custom/Off, invalid frame/backend/device errors, wrong-thread rejection, and shutdown order expectations.
- Verify metrics/state/statistics propagation and that errors invoke no additional backend work after failure.
- Compile focused tests with MSVC C++23 `/W4 /WX /permissive- /EHsc`; zero warnings/errors/failures.
- C17 alone does not install the production render callback or claim in-game rendering; C18 supplies RealSky and the runtime test.

### Rollback
- Revert only the three Application files and test file plus C18 hook-disposition changes. Keep C16 backend behavior intact and restore C14 original-once pass-through if necessary.
