# IMPEDIMENTS_C19 — Fallback and Diagnostics (C19)

## Phase 0 Disagreement Dispositions

All Phase 0 items were raised before source edits and ruled by the parent (Implementation Lead). Open impediments remaining: **0**.

| ID | Disposition | Ruled resolution |
|---|---|---|
| D1 | ACCEPT | `IDiagnosticsSink::Publish(const DiagnosticsRecord&) -> Unit`, no `noexcept` on interface. `DiagnosticsService::Publish` is `noexcept` and catches all sink exceptions. `FileLogger::Publish` is `noexcept`. |
| D2 | ACCEPT | `DiagnosticsRecord` fields: `DiagnosticsSnapshot Snapshot`, `RendererState Renderer`, `CatalogState Catalog`, `double TimestampMs`. Sequence is `Snapshot.FrameSequence` (no duplicate sequence field). `DiagnosticsService::Publish(RendererState, CatalogState, const DiagnosticsSnapshot&) -> Unit`. |
| D3 | MODIFY (Option B) | Deduplication suppresses repeats only within the 1000 ms throttle window; at `>= 1000 ms` publish even if sequence/states are unchanged. First record always publishes. Anchors update only on actual publish. |
| D4 | ACCEPT | Read clock once per `DiagnosticsService::Publish` call; first publish unconditional, then `nowMs - lastPublishedMs >= 1000.0`; backwards time suppresses until clock reaches anchor + 1000 ms. |
| D5 | ACCEPT | `FileLogger(std::filesystem::path logFilePath)` full-path constructor; create parent directory on first publish; Win32 `OPEN_ALWAYS` append (`FILE_APPEND_DATA`); flush per line; close on destruction; retry open on next accepted publish while unopened. Production path: `<Documents>/My Games/Fallout4/F4SE/StarrySkies/StarrySkiesDiagnostics.log`. |
| D6 | ACCEPT | Cold open (first `FileLogger::Publish` / open retry) excluded from allocation measurement; after cold open, `FileLogger::Publish` and service publish/throttle checks allocate zero using fixed 1024-byte buffer and `std::to_chars`. |
| D7 | ACCEPT | Exact line format (no `target_valid`): `ts_ms=<double> seq=<u64> renderer=<state> catalog=<state> catalog_count=<u32> target=<w>x<h> device_lost=<0\|1> [platform=<i64>] gpu=not measured visible=not measured\n` (`platform=<i64>` present only when `LastPlatformCodeValid`). |
| D8 | ACCEPT | Parent owns `RenderSession::GetCatalogStatus() const noexcept`, CMake sources/test target, Composition wiring after every session Render (success and error), deployment, shared logs/commits. Focused direct-MSVC verification approved for child. |
| D9 | ACCEPT | Frozen `GATES_IMPLEMENTATION.md` meta-gates G1–G5 kept distinct from milestone gates G1–G9; frozen file untouched. |
| File count | Ruled | Implement all 6 explicitly listed files (`IDiagnosticsSink.h`, `DiagnosticsService.h`, `DiagnosticsService.cpp`, `FileLogger.h`, `FileLogger.cpp`, `DiagnosticsServiceTests.cpp`). Prompt's "five owned files" phrase referred to the 5 path groups in scope. |

## Implementation Notes (Resolved Design Choices)

- On `IDiagnosticsSink::Publish` throwing an exception, `DiagnosticsService` catches `...` and does not advance publication anchors, so a throwing sink does not trigger `std::terminate` and the next call retries cleanly. Normal sink returns update anchors and record `TimestampMs` from `clock.NowMilliseconds()`.
- Win32 `CreateFileW` uses `FILE_APPEND_DATA` with share read/write so test readers and log readers can read flushed lines while the logger is alive; handles close in `~FileLogger()` and no partial-failure handle leaks exist (`OpenCold` only stores a handle on non-`INVALID_HANDLE_VALUE`).
