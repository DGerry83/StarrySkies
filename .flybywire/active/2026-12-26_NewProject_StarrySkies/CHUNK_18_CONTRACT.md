# Chunk Contract: RealSky Rendering Integration
## Plan: Starry Skies
## Date: 2026-12-26
## Chunk ID: C18
## Advances Milestone: G5

### Scope
- Add the production render-thread adapter and consumed/original hook disposition.
- Construct the C16 backend, C17 session, C09 repository, and C12 loader in Composition.
- Load and render RealSky on the first eligible OG pass, with bounded diagnostics and vanilla fallback on every failure.
- Stage the first catalog-render OG runtime test and matched capture.

### Inputs (must exist before starting)
- C16 renderer/WARP verification and embedded shaders; C17 session/thread contract; C09 RealSky STRC; C12 publication; verified C14 pass-through.
- `dist/StarrySkies-DEV/` flattened MO2 layout and `assets/catalogs/RealSky.bin` from the pinned TheStars commit.

### Outputs (must be created/changed)
- `src/Infrastructure/F4SE/StarRenderHook.h/.cpp`: `StarDispatchDisposition { RunOriginal, Consumed }`, dispatch callback registration, and a `HookRenderThread` implementation of `IRenderThread`.
- `tests/Infrastructure.Tests/StarRenderHookTests.cpp`: default original-once, consumed skip, failure original, valid-empty consumed, frame-reader availability, and thread adapter tests.
- Parent-owned `src/Composition.cpp/.h`, CMake production/test integration, and `dist/StarrySkies-DEV/assets/catalogs/RealSky.bin`.
- Runtime log/capture evidence after the user checkpoint.

### Constraints
- Default C14 behavior remains original exactly once. A registered dispatch sink returns `Consumed` only on backend/session success; errors and non-eligible passes return `RunOriginal` exactly once. Valid-empty success consumes with zero draw.
- Compute an EngineFrame when either the diagnostic frame sink or dispatch sink is present. Dispatch runs after frame reading/diagnostics and before original dispatch. No callback is allowed to alter this decision elsewhere.
- `HookRenderThread` records the engine dispatch thread on the first invocation. `IsRenderThread` accepts only that thread. `Invoke` runs a non-null task synchronously only on that thread; otherwise it returns `InvalidArgument` without executing the task or `Reject`. `Reject` is a no-op value return used by callers' own fallback policy.
- Composition owns the concrete filesystem/writer/repository/loader/backend/thread/session and is their only production construction site. Dependencies are non-owning except value-owned catalogs/resources.
- Resolve the built-in catalog root from the DLL's module path (`<mod-root>/assets/catalogs`). Deploy `RealSky.bin` there. Never use the repository checkout path, CWD, or a hardcoded MO2 path at runtime.
- Register the thread/disposition callbacks before installing the hook. Initialize renderer/shader resources on the first eligible pass, when the engine D3D device/context is valid. Initialization failure returns original once with no repeated per-frame initialization or logging. Install only after C13 permission.
- On the first eligible pass, load RealSky with the real C09 repository/C12 loader, publish catalog state and default Game settings synchronously through C17, then render. Do not repeat catalog I/O or publication each frame.
- First success logs catalog count, drawn-instance count, frame sequence, and thread. First failure logs one bounded status and returns vanilla; no per-frame logging. Preserve previous-ready behavior and intentional empty-catalog suppression.
- Shutdown uninstalls the hook before backend/session shutdown and resource destruction. No engine device/context is released.
- Hot-path allocation is zero after initial renderer/catalog publication except error strings and changed-catalog upload. No new global mutable domain service; the Composition runtime is the explicitly documented session owner.
- Community Shaders remains off for the baseline. No DMUI, custom bloom, generator UI, AE mapping, or CS interop work.

### Verification
- Expanded hook tests pass: original default, consumed skip, failure original, valid-empty consumed, dispatch-only frame reads, wrong-thread Invoke with zero task calls, synchronous owner Invoke, and thread reset/reinstall behavior.
- Standard CMake/CTest (17 targets) and plugin verifier pass. RealSky remains byte-identical with 109,400 stars and 492 heroes.
- Built DLL and flattened MO2 deployment (DLL + catalog) have matching hashes/assets; no Data subfolder.
- OG runtime checkpoint: same save/approximate view as `StarrySkies_01.rdc`. Verify RealSky log/count and no fallback, then capture one catalog MRT draw with correct orientation/color/depth/motion and no vanilla sphere double-draw. Inspect downstream game bloom and final artistic output.
- Stop at this checkpoint. Milestone G5 is not PASS until runtime/capture and user visual review succeed.

### Rollback
- Revert C18 hook/Composition/build changes and remove only the staged catalog/DLL by restoring the prior C16 artifacts through normal copy. Preserve C16/C17 tests and the verified C14 original-once behavior.
