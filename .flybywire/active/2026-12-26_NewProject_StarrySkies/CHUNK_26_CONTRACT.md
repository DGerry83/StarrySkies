# Chunk Contract: Generator Presenter, Preview, and Catalog Workflows
## Date: 2026-12-26
## Chunk ID: C26
## Advances Milestone: G8

### Scope
- Implement the shared Application presenter for all 21 generation fields, deterministic generation, automatic preview/revert, recipe persistence, and user/game catalog workflows.
- Move catalog load/save/enumerate/delete off the render thread and publish results through a nonblocking owner-thread pump.
- Persist generator recipe and active catalog selection through SettingsService.

### Outputs
- `src/Application/Presentation/IUiPreview.h`, `GeneratorPresenter.h/.cpp`.
- `src/Application/Presentation/CatalogBrowserPresenter.h/.cpp` as a thin facade over the shared GeneratorPresenter for browser/root actions (no independent active-catalog state).
- `tests/Application.Tests/GeneratorPresenterTests.cpp` and `CatalogBrowserPresenterTests.cpp`.
- Add validated `UpdateRecipe` and `UpdateActiveCatalogPath` methods to SettingsService with mutex/debounce and focused tests.

### Required behavior
- Draft recipe exposes every editable GenerationSettings field through `SetGenerationSettings`; RecipeValidator enforces all bounds/cross-field rules and invalid edits preserve last-valid state. AlgorithmVersion remains fixed at 1.
- `Generate()` persists the valid draft, submits newest-wins work, and `Pump()` applies only the latest completion. Success automatically calls `IUiPreview::ShowPreview`; stale/cancelled results never replace preview. Cancellation and errors are surfaced.
- Preserve a previous-catalog snapshot and support confirmed `RevertPreview`. New generated catalogs have an empty source path and require Save As.
- Rotation edits update active/preview `CatalogMetadata.Rotation`, 0–360 degrees, and are included in saved output.
- Catalog worker serializes Load, Save As, Enumerate, and Delete. Worker threads never call preview, DMUI, SettingsService, or RenderSession. `Pump()` applies completions on the owner/render thread.
- User saves are confined to the approved UserCatalog root, require a safe filename ending `.bin`, create directories, honor overwrite confirmation, and write a `<stem>.recipe.json` sidecar with the current recipe. Built-in/read-only files cannot be overwritten or deleted. Unlock permits edits and saving an unprotected copy under a new user filename; it never overrides STRC repository protection in place.
- Recipe load/save supports validated `.json`/`.recipe.json` under the user root. Loading a recipe updates the draft without generating until requested. Catalog load attempts to load its same-stem recipe sidecar when present, otherwise preserves the current draft.
- Browser facade exposes User/Game root selection, nonrecursive catalog entries, selected path, refresh/load/save/delete actions, and shared presenter status. It does not create a second CatalogLoader or active preview.
- Settings draft and active path persist using existing 500 ms worker; no save-game records change.
- Shutdown stops intake, cancels/joins generation and catalog workers, and leaves no callback into destroyed presenter state.

### IUiPreview contract
- `ShowPreview(const Catalog&)`, `RevertPreview(const Catalog&)`, and progress/status notification use StarrySkies types only.
- Implementation is an Infrastructure adapter that writes a mutex-protected pending handoff consumed by Composition on the engine render thread. It does not call RenderSession directly from arbitrary threads.

### Constraints
- Strict layer direction; no DMUI/D3D/F4SE/Windows/TheStars types in Application.
- No heavy catalog validation/STRC/disk work in button callbacks or `Pump()`. Recipe JSON work is limited to discrete actions or the catalog worker.
- Stable snapshot API for views; avoid per-frame status/string allocation in view draw. No global mutable presenter state.
- No CMake, Composition, DMUI view, renderer/hook, external checkout, or C24A/C25-owned edits. Parent integrates.
- No commits/pushes.

### Verification
- Tests cover all 21 fields and invalid preservation, generate success/cancel/failure/stale results, automatic preview/revert, rotation, dirty state, recipe round trips, sidecars, both roots, overwrite/protection/delete matrix, worker shutdown, and SettingsService persistence.
- Tests prove catalog worker does not touch preview/settings and Pump alone applies completions.
- Parent performs full integration build/CTest and OG runtime verification.
