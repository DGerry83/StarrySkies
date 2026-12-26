# Chunk Contract: Fallback and Diagnostics
## Plan: Starry Skies
## Date: 2026-12-26
## Chunk ID: C19
## Advances Milestone: G6

### Scope
- Add bounded, validity-tagged diagnostic publication for renderer/catalog state and backend metrics.
- Add a file sink that writes structured diagnostics without per-frame allocation or unbounded logging.
- Integrate publication into the existing render session without changing verified rendering behavior.

### Inputs (must exist before starting)
- C07 state enums, C08 `IClock`/`MonotonicClock`, C16 `DiagnosticsSnapshot`, C17 session, and C18 verified RealSky output.

### Outputs (must be created/changed)
- `src/Application/Diagnostics/IDiagnosticsSink.h`.
- `src/Application/Diagnostics/DiagnosticsService.h/.cpp`.
- `src/Infrastructure/Diagnostics/FileLogger.h/.cpp`.
- `tests/Application.Tests/DiagnosticsServiceTests.cpp`.
- Parent-owned `RenderSession::GetCatalogStatus`, Composition, and CMake integration.

### Constraints
- `IDiagnosticsSink::Publish(const DiagnosticsRecord&) -> Unit` accepts one bounded record. `DiagnosticsRecord` contains `DiagnosticsSnapshot`, `RendererState`, `CatalogState`, and timestamp in milliseconds, all value types with no D3D/F4SE/Windows types.
- `DiagnosticsService` takes non-owning sink and clock references. First record publishes immediately; subsequent records publish at most once per 1000 ms. Sequence deduplication and timestamp use are deterministic. No background thread, queue growth, or per-frame formatting.
- `FileLogger` writes `StarrySkiesDiagnostics.log` with a bounded fixed-size line buffer. It opens/creates its parent directory on the first record (cold path), appends one line per accepted record, flushes each line, and closes on destruction. No heap allocation in `Publish`; no exceptions cross host callbacks.
- Each line includes timestamp, sequence, renderer/catalog states, catalog count, target dimensions, device-lost state, and optional platform code. GPU/visible counts remain explicitly `not measured` because no unsupported measurement exists.
- Publication occurs after session Render on success or error, never inside the backend draw. A missing runtime uses existing bounded fallback logs; no new per-frame logging.
- Native-interop checklist: non-owning injected dependencies, zero steady-state allocation, and file open/write/close symmetry on every path. Sink failures are contained and do not trigger rendering failure.
- Do not add DMUI, GPU timing queries, custom bloom, runtime downloads, or new settings. Existing REX logs remain the primary runtime event trail; this file is the structured metrics trail.

### Verification
- Test first publish, 1000 ms throttle boundaries, sequence dedupe, multiple metrics/states, file content, reopen/close behavior, and contained sink/open failures.
- Measure zero allocations in `FileLogger::Publish` and service throttle checks after cold initialization.
- Focused and standard tests pass with zero warnings/errors/failures. Composition's first RealSky log includes the new structured record without altering catalog count/draw behavior.
- C20 supplies runtime fallback/capture/package verification; C19 alone does not claim milestone G6.

### Rollback
- Revert only the diagnostic files, test file, and integration changes. Preserve the verified C18 RealSky path and remove the staged diagnostic log only if it was created by this chunk.
