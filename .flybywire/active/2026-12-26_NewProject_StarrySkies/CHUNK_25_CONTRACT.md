# Chunk Contract: Generation Queue and Executor
## Date: 2026-12-26
## Chunk ID: C25
## Advances Milestone: G8

### Scope
- Add validated newest-request-wins background generation using pinned TheStars `ProceduralCatalogGenerator`.
- Share exact StarrySkies/TheStars recipe and catalog conversion at the Infrastructure boundary.
- Deliver completions through a nonblocking owner-thread pump; no rendering, DMUI, or disk I/O in worker callbacks.

### Outputs
- `src/Application/Generation/IGenerationExecutor.h`, `GenerationJobQueue.h/.cpp`.
- `src/Infrastructure/Generation/StandardGenerationExecutor.h/.cpp`.
- Shared catalog conversion header/source under `src/Infrastructure/Catalog/`; update `StrcCatalogRepository.cpp` to use it without behavior changes.
- `tests/Application.Tests/GenerationJobQueueTests.cpp` and `tests/Infrastructure.Tests/StandardGenerationExecutorTests.cpp`.
- `src/Application/Persistence/Result.h` may append `ErrorCode::Cancelled` without changing existing values.

### Interface contract
- Executor accepts nonzero job ID, StarrySkies `GenerationRecipe`, and completion callback; supports cooperative `Cancel(jobId)` and idempotent `Shutdown()`.
- Completion carries job ID and either a StarrySkies `Catalog` or structured `Error`. Worker callback only hands the completion to the queue.
- Queue validates with `RecipeValidator`, assigns monotonically increasing nonzero IDs, cancels/replaces older work on every accepted submit, and exposes state/active ID/progress/last error plus `Pump()` completion and `Shutdown()`.
- Only the newest valid result may publish. Stale/cancelled results never publish a catalog. Latest cancellation returns to Idle; latest failure enters Error; success returns to Idle and emits the catalog.
- `Pump()` is nonblocking and called by the owner/render thread. Progress is indeterminate while running and 1.0 after success; no invented percentage.

### Constraints
- Strict layer direction. Application interfaces contain no TheStars/DMUI/D3D/F4SE/Windows types.
- Use the pinned TheStars Core generator already linked by CMake. Do not import its Application/Presenter/ImGui code.
- Convert all 22 `GenerationSettings` members and recipe metadata member-by-member; order differs upstream.
- Reuse the exact existing STRC star/metadata conversion semantics by hoisting them into a shared Infrastructure converter. Preserve deterministic metadata including empty `CreatedUtc`.
- One persistent worker, single pending slot, cooperative cancellation, safe join before destruction. Pending superseded callbacks may be dropped because queue publishes only latest ID.
- No render-thread blocking in `Pump()`. No worker-thread preview/publication/persistence/DMUI calls.
- No CMake edits by child; parent integrates sources/tests. No external checkout edits, commits, or pushes.

### Verification
- Queue tests: validation, monotonic IDs, newest wins while running and pending, stale completion ignored, latest cancel/failure/success, nonblocking pump, shutdown idempotence.
- Executor tests with injected work: pending/running supersession, cancellation, callback containment, exception containment, join/lifetime.
- Real TheStars parity: default recipe and representative small recipes produce identical stars/metadata after conversion; repeated recipe is deterministic. Verify all 21 editable fields through conversion coverage.
- Existing STRC repository tests remain unchanged and pass after converter hoisting.
- Direct focused MSVC tests allowed; parent runs full integrated build/CTest.
