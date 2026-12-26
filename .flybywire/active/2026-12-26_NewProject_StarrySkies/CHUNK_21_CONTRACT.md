# Chunk Contract: Settings Service
## Plan: Starry Skies
## Date: 2026-12-26
## Chunk ID: C21
## Advances Milestone: G7

### Scope
- Coordinate validated settings snapshots, last-valid behavior, and 500 ms atomic persistence.
- Expose rendering/UI state to the DMUI presenter without coupling settings to rendering or UI callbacks.

### Inputs (must exist before starting)
- C04 settings validation, C08 `IClock`, C10 JSON repository/schema, C17 synchronous publication, and C20 verified MVP.

### Outputs (must be created/changed)
- `src/Application/Settings/SettingsService.h/.cpp`.
- `tests/Application.Tests/SettingsServiceTests.cpp`.
- `Load`, `GetSnapshot`, `UpdateRenderSettings`, `UpdateUiState`, `SetDetailedGpuDiagnostics`, `ResetDefaults`, and `Flush(force)` APIs with optional load/save warnings.

### Constraints
- Missing file returns defaults without immediately creating/rewriting it. Invalid JSON or unknown future schema returns defaults and a warning while preserving source bytes. No migration is invented for schema v1.
- `UpdateRenderSettings` validates before changing state; invalid values and non-Game bloom modes are accepted into settings only when their C22 behavior is implemented. Game/Custom/Off all validate.
- `UpdateUiState` accepts scale 100/125/150/200, preview visibility, panel width 240–800, nonempty current page, and optional selected catalog. `SetDetailedGpuDiagnostics` updates the flag.
- Every valid edit replaces the in-memory snapshot and marks dirty with the latest edit timestamp. `Flush(false)` writes only when dirty and at least 500 ms have elapsed; `Flush(true)` writes whenever dirty. Failed saves retain the valid in-memory snapshot and dirty state plus a warning.
- `ResetDefaults` restores `RenderSettings{}` without resetting unrelated UI/catalog state. No save-game records are modified.
- Repository writes use C10's atomic full 18-key schema. Failed/invalid source files are never overwritten during Load.
- No render-thread, D3D, DMUI, or Infrastructure types in Application. Clock/repository are injected non-owning references. No exceptions cross host callbacks.
- Native-interop checks: zero steady-state allocation outside edits/persistence, last-valid preservation, and all partial-save failure paths clean.

### Verification
- Defaults/missing file, invalid/future schema preservation, valid every-field roundtrip, invalid update rejection, UI validation, reset, exact 500 ms debounce, forced flush, failed save preservation, and shutdown flush behavior.
- Standard CTest and plugin build pass with zero errors/warnings. C22/C23/C24 supplies custom-bloom and menu integration.

### Rollback
- Revert only SettingsService and its tests/integration. Preserve the verified C20 RealSky path and the user's settings file bytes.
