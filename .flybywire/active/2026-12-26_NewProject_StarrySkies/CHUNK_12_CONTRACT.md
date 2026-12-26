# Chunk Contract: Catalog Load/Save Workflows
## Plan: Starry Skies
## Date: 2026-12-26
## Chunk ID: C12
## Advances Milestone: G3

### Scope
- Add catalog publication with previous-ready retention and fresh nonzero runtime `CatalogId` assignment on each successful load.
- Add validated catalog saving with overwrite/protection/save-root policy and last-valid preservation.
- Add workflow tests for success, failure, protection, identity, and data preservation.

### Inputs
- C02 catalog model, C07 catalog states, C08 results, C09 STRC repository and RealSky.

### Outputs
- `src/Application/Catalog/CatalogLoader.h/.cpp` and `CatalogSaver.h/.cpp`.
- `tests/Application.Tests/CatalogUseCaseTests.cpp`.

### Constraints
- `CatalogLoader::Load(path) -> CatalogLoadState` returns `Status`, `ActiveCatalog`, `PreviousCatalog`, and optional structured `Error`.
- Success sets `Ready` and a new nonzero runtime ID; repeat loads of the same file get distinct runtime IDs.
- Failure sets `Failed` while retaining the previous ready catalog and error details; no partial replacement occurs.
- `CatalogSaver::Save(path, catalog, overwrite) -> Result<SaveReceipt>` validates and persists snapshots with rotation/protection metadata.
- Protected targets and writes outside approved writable roots are refused. Save As to a new path is allowed. Failed saves preserve active data and original bytes.
- No process-global ID counter or mutable domain global; ID generation is per loader instance.

### Verification
- Load RealSky successfully, repeat load identity, failed load after success, invalid catalog, save/save-as, protected target, invalid target, and failed write preserving original data.
- Compile and run `CatalogUseCaseTests.cpp` with zero errors/failures.

### Rollback
- Revert only the listed files; do not alter other chunks.
