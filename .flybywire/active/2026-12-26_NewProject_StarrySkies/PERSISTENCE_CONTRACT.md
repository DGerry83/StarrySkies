# Starry Skies — Locked Persistence Contract

## Result and errors

Header: `src/Application/Persistence/Result.h`, namespace `StarrySkies`.

- `ErrorCode`: `Unknown`, `InvalidArgument`, `NotFound`, `AlreadyExists`, `PermissionDenied`, `OutsideRoot`, `ReadOnlyRoot`, `NotDirectory`, `IsDirectory`, `OverwriteRefused`, `TempCreateFailed`, `WriteFailed`, `FlushFailed`, `CloseFailed`, `ReplaceFailed`, `DeleteFailed`, `CanonicalizeFailed`.
- `Error`: `Code`, `Message`, optional `Path` (`std::filesystem::path`), optional `Field` (`std::string`), optional `PlatformCode` (`std::int64_t`), optional `SourceLine` (`std::size_t`).
- `Unit`: empty value with default equality.
- `Result<T>`: stores either T or Error, with `HasValue()`, `HasError()`, `Value()`, `Error()`, static `Success(T)` and `Failure(Error)`. `Value()`/`Error()` assert only on debug misuse; callers check first.
- `SaveReceipt` (in `IAtomicFileWriter.h`): `Path` (`std::filesystem::path`), `BytesWritten` (`std::uintmax_t`), `Overwritten` (`bool`).

## Filesystem

`FileLocation` (in `IFileSystem.h`): `Root` (`FileRootKind`), `Path` (`std::filesystem::path`), `Extension` (`std::wstring`, derived from `path.extension().wstring()`).

`FileRootKind`: `BuiltIn`, `UserCatalog`, `Settings`, `Log`.

`ApprovedRoot`: `Path` (`std::filesystem::path`), `Kind`, `ReadOnly` (`bool`). Built-in roots are read-only; user/settings/log roots are writable.

`WindowsFileSystem` accepts approved roots by constructor:

- `Exists(path) -> bool`
- `IsDirectory(path) -> bool`
- `CreateDirectories(path) -> Result<Unit>`
- `Canonical(path) -> Result<FileLocation>`
- `DeleteFile(path) -> Result<Unit>`

Read methods allow only paths inside an approved root. Write methods require a writable root. Canonicalization uses lexical normalization and existing-prefix canonicalization to reject `..` and symlink escapes. Deletion requires an existing regular file under a writable root, not an approved root itself and not a symlink to an outside target.

`AtomicFileWriter` also receives approved roots and implements:

`WriteAtomic(const std::filesystem::path& path, std::span<const std::byte> bytes, bool overwrite) -> Result<SaveReceipt>`.

Required behavior:
- Same-directory temp created with `CREATE_NEW`.
- Checked `WriteFile`, `FlushFileBuffers`, and `CloseHandle`.
- `MoveFileExW` with `MOVEFILE_WRITE_THROUGH`; replacement only when `overwrite == true`.
- Existing targets fail with `OverwriteRefused` when overwrite is false.
- Temp cleanup on every failure; original bytes remain unchanged on every failure.

`AtomicFileOps` is an Infrastructure-owned table of Win32 function pointers for `CreateFileW`, `WriteFile`, `FlushFileBuffers`, `CloseHandle`, `MoveFileExW`, and `DeleteFileW`, defaulting to the real APIs. Tests may inject failures through the constructor; production code uses defaults. No global operation table is mutable.

`MonotonicClock::NowMilliseconds() -> double` uses `std::chrono::steady_clock`.

Tests directly instantiate Infrastructure classes as an exception to the composition-root rule; production concrete construction remains in `Composition.cpp`.
