# Chunk Contract: STRC Catalog Repository
## Plan: Starry Skies
## Date: 2026-12-26
## Chunk ID: C09
## Advances Milestone: G3

### Scope
- Add `ICatalogRepository` and an STRC repository adapter using TheStars at commit `1993eafb5f930ba3b36c513d7a7cae8932992e40`.
- Convert TheStars catalog models to the locked Starry Skies catalog model without changing STRC semantics.
- Add the attributed `assets/catalogs/RealSky.bin` asset and repository tests.

### Inputs
- C02 catalog model and C08 filesystem/atomic/result primitives.
- TheStars pinned source and `StrcCatalogRepository`.

### Outputs
- `src/Application/Catalog/ICatalogRepository.h`.
- `src/Infrastructure/Catalog/StrcCatalogRepository.h/.cpp`.
- `assets/catalogs/RealSky.bin` copied read-only from the pinned source.
- `tests/Infrastructure.Tests/StrcRepositoryTests.cpp`.

### Constraints
- Use the exact full commit pin, not a moving branch or dirty checkout.
- `Load`, `Save`, `Enumerate`, and `Delete` return C08 `Result<T>` types; previous valid data is preserved on every failure.
- Save only under approved writable roots; protected/bundled catalog deletion is refused.
- No runtime downloads or direct binary edits.
- `reference/08-native-interop.md` applies: no process-global state, no render-hot-path I/O, and complete temp/handle cleanup.

### Verification
- Load RealSky and verify 109,400 records and 492 hero records.
- Round-trip minimal v4/v5/v6 catalogs and metadata; reject malformed/unsupported data.
- Test enumeration, deletion policy, save refusal, and original-byte preservation after failed writes.
- Compile and run `StrcRepositoryTests.cpp` with zero errors/failures.

### Rollback
- Revert only the listed source/asset/test files and any added dependency integration; do not alter other chunks.
