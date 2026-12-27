# Chunk Contract: Full Generator View and Preview Handoff
## Date: 2026-12-26
## Chunk ID: C28
## Advances Milestone: G8

### Scope
- Implement the complete raw-DMUI Generator workspace and a render-thread-safe preview handoff.
- Add a focusable game-sky preview overlay using the same generator controls and persistent preview visibility preference.

### Outputs
- `src/Infrastructure/UI/DmuiGeneratorView.h/.cpp` and focused view tests.
- `src/Infrastructure/Rendering/CatalogPreviewHandoff.h/.cpp` implementing IUiPreview and focused handoff tests.
- Minimal DMUI bridge extensions for page kinds, overlay configuration/focus, and required actions, with tests updated.

### Required behavior
- Generator settings page ID `generator`, display `$page.generator`, sortKey 2. Draw active catalog/status, recipe load/save controls, Generate/Cancel, indeterminate progress, Revert Preview, protection state, and all validation errors.
- Expose every one of the 21 editable generation fields exactly once with approved labels, descriptions, UI ranges, and validation. Seed supports the full loaded/API range through inputScalar; other fields follow TheStars SettingDescriptor UI ranges and cross-field validator.
- Rotation X/Y/Z sliders edit active catalog metadata 0–360. Group fields into approved Main Generation, Advanced Generation, and Galactic Structure sections. Read-only catalogs disable draft/rotation editing until confirmed unlock.
- Generated completion auto-previews through C26; New creates an empty procedural catalog and Revert is available with confirmation. Catalog Save/Save As belongs only to Catalogs. Busy state never blocks draw or performs disk work.
- Preview handoff stores Show/Revert requests in a mutex-protected single pending slot with monotonically increasing sequence. Composition consumes once on the engine render thread; latest request wins, no direct renderer/DMUI calls and no cross-thread RenderSession calls.
- Focused overlay uses a distinct page ID and DMUI overlay kind, configureOverlay with top-right placement, author width 420 and min 320/max 520, and request/release focus for `app.togglePreview`. Persist `UiState.PreviewVisible` through C26/SettingsService. Overlay may reuse the generator draw body.
- Register `app.open` to select Generator page and `app.togglePreview` for the focused overlay. Page/action registration completes before host registration closes. ABI-minor-gate overlay focus operations.
- Fixed translated string buffers and English fallback; zero steady-state draw allocation. All callbacks contain exceptions and balance brackets/dialogs.

### Constraints
- Consume C26/C27 APIs without modifying them. No heavy I/O or direct renderer access in views/handoff.
- No CMake, Composition, renderer/hook, generation executor, C24A cleanup, external checkout, or translation-asset edits.
- Preserve missing-host behavior and existing Rendering/Catalog pages. No commits/pushes.

### Verification
- View tests cover all 21 fields, sections, ranges, rotation, read-only/unlock, generation/cancel/revert/save/recipe actions, status/errors, overlay/action behavior, missing host, and zero allocations.
- Handoff tests cover Show/Revert/latest-wins/single consumption/thread contention/shutdown and no renderer dependency.
- Bridge tests cover kinds/actions/overlay minor gates/registration order and cleanup. Parent performs full build/CTest and OG runtime test.
