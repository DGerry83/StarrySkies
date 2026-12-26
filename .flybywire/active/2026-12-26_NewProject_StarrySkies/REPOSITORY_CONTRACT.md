# Starry Skies — Locked Repository Contracts

## Shared rules

- TheStars source pin is `1993eafb5f930ba3b36c513d7a7cae8932992e40`; use read-only `git show` content, never the moving/dirty checkout.
- C08 `Result<T>` types are used. Validation/schema errors map to `ErrorCode::InvalidArgument`; preserve `Path` and offending `Field`.
- No runtime downloads, binary hand edits, moving branches, or new JSON Schema validator dependency. Validation is C++ against the schema files.
- Repository loads are confined by `fileSystem.Canonical`; writes use `IAtomicFileWriter` and preserve original bytes on every failure.

## C09 STRC repository

`ICatalogRepository` in `src/Application/Catalog/ICatalogRepository.h`:

- `Load(path) const -> Result<Catalog>`
- `Save(path, catalog, overwrite = true) const -> Result<SaveReceipt>`
- `Enumerate(directory) const -> Result<CatalogSummaryList>`
- `Delete(path) -> Result<Unit>` (non-const)

`CatalogMetadataEntry`: `Path` and `Metadata`. `CatalogSummaryList` is `std::vector<CatalogMetadataEntry>`.

`StrcCatalogRepository` constructor takes `(IFileSystem&, IAtomicFileWriter&)`. Use pinned `StrcReader::Decode` / `StrcWriter::Encode` for STRC semantics and field conversion. Infrastructure reads bytes via `std::ifstream` and enumerates `.bin` files with `std::filesystem::directory_iterator` after canonical confinement. `Load` sets `SourcePath` and runtime `Id = {}`.

Expected lossy STRC behavior is intentional: runtime CatalogId is not persisted; SourceName/SourceVersion/DataLicense are not persisted; Legacy/Synthetic reload as Hyg. Round-trip assertions are limited to persisted fields and origins Hyg/Procedural.

Error mapping:
- malformed/unsupported/validation failures → `InvalidArgument` with field/path.
- missing file → `NotFound`; other read errors → `Unknown` with path.
- protected save/delete → `PermissionDenied`.
- Refuse overwriting an existing target whose STRC ReadOnly flag is set. Save As to a new path is allowed. Built-in/protected deletion is refused.

Tests synthesize minimal v4/v5 byte fixtures, load them, then save/reload as v6. RealSky comes byte-exact from the pin and must have 109,400 records and 492 heroes.

## C10 JSON settings

`UiState`:
- `Scale = 100`
- `PreviewVisible = false`
- `PreviewPanelWidth = 420`
- `CurrentPage = "page.rendering"`
- `SelectedCatalog = std::optional<std::filesystem::path>{}`

`SettingsSnapshot`: `SchemaVersion = 1`, `Render` (`RenderSettings`), `ActiveCatalogPath` (`std::filesystem::path`), `Ui`, `DetailedGpuDiagnostics = false`, `Recipe` (`GenerationRecipe`). Equality compares all fields.

`BackupReceipt`: `SourcePath`, `BackupPath`, `BytesWritten = 0`, `Overwritten = false`.

`ISettingsRepository`:
- `Load(path) const -> Result<SettingsSnapshot>`
- `Save(path, snapshot) const -> Result<SaveReceipt>`
- `Backup(path) const -> Result<BackupReceipt>`

Repository holds no last-valid cache; C21 owns runtime retention. `Load` never writes or migrates. It accepts only integer `schemaVersion == 1`; future/zero/missing/non-integer versions return `InvalidArgument` with `Field="schemaVersion"` and preserve source bytes. Migration is explicit `Backup(path)` then `Save(path, migratedV1Snapshot)`.

`Backup(path)` writes exact original bytes to `path + ".bak"` atomically with overwrite allowed. Missing source returns `NotFound` and creates no backup. Failed backup leaves source bytes unchanged. Existing `.bak` may be replaced on later backups.

`Save` validates the full snapshot and writes all 18 root keys with `WriteAtomic(..., true)`. Existing valid JSON with integer `schemaVersion > 1` is never overwritten. Corrupt/non-JSON existing targets may be replaced by explicit Save.

Exact root keys (18):
1. `schemaVersion`
2. `render.exposure`
3. `render.sizeMode`
4. `render.angularSigma`
5. `render.legacyPixelSigma`
6. `render.bloomMode`
7. `render.customBloomPipeline`
8. `render.bloomThreshold`
9. `render.bloomIntensity`
10. `render.extinction`
11. `render.dimming`
12. `ui.scale`
13. `ui.previewState`
14. `ui.currentPage`
15. `ui.selectedCatalog`
16. `catalog.activePath`
17. `diagnostics.detailedGpu`
18. `generator.recipe`

`ui.previewState` is an object with required `visible` and `panelWidth`, `additionalProperties: false`. `ui.selectedCatalog` defaults to empty string. `generator.recipe` uses the exact C11 recipe shape and is validated by `RecipeValidator`.

Root `additionalProperties` is false. Missing non-schema keys use defaults. Unknown keys or recipe keys fail with the offending key in `Error.Field`. Enum JSON values are strings: `Angular`/`Legacy`, `Game`/`Custom`/`Off`, `Classic`/`SoftHdr`. Float fields accept integer or float JSON numbers but must convert to finite floats and pass validation. Integer fields require integer JSON numbers within C++ int range.

`settings.schema.json` uses JSON Schema draft 2020-12 with those exact rules. Runtime `Load` does not read the schema file; it uses compiled checks.

## C11 JSON recipe

Authorize `src/Application/Generation/IRecipeRepository.h`:

- `Load(path) const -> Result<GenerationRecipe>`
- `Save(path, recipe, overwrite = true) const -> Result<SaveReceipt>`

Constructor takes `(IFileSystem&, IAtomicFileWriter&)`. Reads use confined `ifstream`; writes validate/serialize and use the atomic writer.

JSON parse uses `ignore_comments = true` for TheStars parity. Duplicate keys use nlohmann's default behavior. Float fields accept integer literals; integer fields reject `1.0`. Version mismatches return `InvalidArgument` with `Error.Message = "UnsupportedVersion"` and the relevant field.

The recipe has 3 root keys (`schemaVersion`, `algorithmVersion`, `settings`) and exactly 22 dotted `generation.*` keys inside `settings`, no nested `generation` object and no extras. `Save` of `GenerationRecipe{}` must be byte-identical to the pinned `default.recipe.json` (`dump(2) + '\n'` and `FloatToJson`).

Assets `default.recipe.json` and `recipe.schema.json` are copied byte-exact via `git show`, preserving `$id` and `title`. Read-only means unmodified asset and BuiltIn root, not an OS attribute change.
