# Chunk Contract: DMUI Catalog Browser View
## Date: 2026-12-26
## Chunk ID: C27
## Advances Milestone: G8

### Scope
- Implement the passive raw-DMUI Catalogs page against C26 CatalogBrowserPresenter.
- Provide root browsing, selection, filename editing, load/save/delete/protection actions, confirmations, and status/error display.

### Outputs
- `src/Infrastructure/UI/DmuiCatalogView.h/.cpp`.
- `tests/Infrastructure.Tests/DmuiCatalogViewTests.cpp`.

### Required behavior
- Register page ID `catalogs`, display `$page.catalogs`, sortKey 1, using the same DmuiPageRegistration/raw ABI pattern as Rendering.
- User Catalogs and Game Catalogs root controls affect browsing only; selectable catalog entries with display name/path/read-only state; Refresh and Open Folder.
- Load selected catalog, Save As through a filename text-entry dialog restricted by presenter and always targeting the user root, and Delete selected with explicit confirmation.
- Unlock/Protect and overwrite/delete confirmations use DMUI dialog API with fixed cached strings and complete submission resolution/cancellation. No direct filesystem dialogs.
- Draw current asynchronous busy/status/error states without blocking. Forward actions only; presenter owns all state, path policy, preview, and persistence.
- Cache all labels through ABI-2.2 `resolveText` with English fallback and fixed buffers. No per-frame heap allocation in steady-state draw.
- All C callbacks contain exceptions and balance begin/end brackets on every path. Missing host disables only this page.

### Constraints
- Consume only the stable C26 presenter interface; do not modify C26 files or create independent repository/loader state.
- No CMake, Composition, external dependency, rendering cleanup, generation executor, or translation-asset edits.
- No commits/pushes.

### Verification
- Fake presenter and raw DMUI tables cover control inventory, roots, entries, selection, filename edits, every action, confirmations/cancel, busy/error states, missing host, bracket symmetry, and callback containment.
- Measure zero steady-state draw allocations. Parent runs integrated build/CTest.
