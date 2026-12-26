# Chunk Contract: Filesystem, Atomic Writer, and Clock
## Plan: Starry Skies
## Date: 2026-12-26
## Chunk ID: C08
## Advances Milestone: G3

### Scope
- Add structured `Result<T>`, `Unit`, `Error`, and `FileLocation` primitives.
- Add canonical filesystem operations, root confinement, atomic file replacement, and monotonic time.
- Add fault-injection tests for normal and failure paths without external test frameworks.

### Inputs
- G2 Core types and tests verified.
- `INTEGRATION_CONTRACT.md` persistence/thread/error contracts.

### Outputs
- `src/Application/Persistence/{Result.h,IFileSystem.h,IAtomicFileWriter.h,IClock.h}`.
- `src/Infrastructure/Persistence/{WindowsFileSystem,AtomicFileWriter,MonotonicClock}.{h,cpp}`.
- `tests/Infrastructure.Tests/PersistenceTests.cpp`.

### Constraints
- No global environment/current-directory/DLL-path changes and no runtime downloads.
- Atomic writer: same-directory temp with `CREATE_NEW`, checked write/flush/close, `MoveFileExW` with `MOVEFILE_WRITE_THROUGH`, replace only when overwrite is allowed, and temp cleanup on every failure.
- Reject existing targets when overwrite is false. Preserve previous file bytes on every failure.
- File roots are explicit and confined to constructor-approved roots; tests use a temporary root.
- `reference/08-native-interop.md` applies: no process-global state, no per-frame allocation requirement for these non-render operations, and every temp file/handle has a release path on success and every early failure.
- Result access asserts only in debug misuse; callers check `HasValue`/`HasError` first.

### Verification
- Compile and run `PersistenceTests.cpp` with zero errors/failures.
- Cover result success/error access, canonical roots, missing/existing files and directories, nested directory creation, allowed deletion, normal atomic write, overwrite refusal, replacement, failed temporary creation, failed flush/close/replace, and preservation of original bytes.
- Verify monotonic time is finite and nondecreasing.

### Rollback
- Revert only the listed files; do not alter other chunks or reset/rebase.
