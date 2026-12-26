# Chunk Contract: MVP Verification and Packaging
## Plan: Starry Skies
## Date: 2026-12-26
## Chunk ID: C20
## Advances Milestone: G6

### Scope
- Verify the fallback matrix and informational performance evidence for the `0.1.0` MVP.
- Finalize user documentation, translations, license/data notices, and the approved install layout.
- Build and audit `StarrySkies-0.1.0-win-x64.zip`, then stop for runtime fallback/diagnostic verification.

### Inputs (must exist before starting)
- G5 RealSky runtime/capture, C19 diagnostics, approved content/configuration inventories, and 17 existing CTest targets.

### Outputs (must be created/changed)
- `assets/translations/StarrySkies_en.txt` and a reproducible generation/validation tool for the approved 170 string IDs.
- `docs/FALLBACK_MATRIX.md` and `docs/PERFORMANCE.md`.
- Updated `README.md`, `CHANGELOG.md`, handoff/progress/skeleton records.
- `dist/StarrySkies-0.1.0-win-x64.zip` with a `Data/` install root and matching development staging.

### Constraints
- Runtime catalog path is `StarrySkies/Catalogs/RealSky.bin` inside the mod root. Development remains flattened with no `Data` folder; release uses `Data/` as its install root.
- Package includes the native DLL, RealSky, settings/recipe schemas, English translations, README, LICENSE, DATA_LICENSE.txt, THIRD_PARTY_NOTICES.md, CHANGELOG.md, and corresponding-source location. No PDBs, logs, captures, test output, build trees, or diagnostic DLLs.
- Translation file uses MCM-compatible UTF-16LE BOM, `$key<TAB>value` lines, all 170 approved string IDs, and no missing values.
- Fallback matrix covers normal RealSky, valid empty, missing/invalid catalog, device/renderer failure, wrong thread/frame/target, unsupported runtime/AE hook policy, and missing DMUI. Distinguish automated/WARP evidence from runtime evidence; do not claim untested scenarios.
- Performance record is informational only: vanilla ~10–16 μs reference, 109,400 catalog instances, WARP allocation results, capture pass inventory, and replay/readback limitations. No numeric release target or misleading precise GPU claim.
- Document installation, F4SE/Address Library, OG-only MVP verification, Game bloom, diagnostics, fallback, default exposure/size, missing DMUI/custom bloom/generator, and unperformed CS/upscaler/AE tests.
- Commit and push each completed chunk. Do not create a Nexus release or choose expanded Tycho-2 packaging now.
- Runtime checkpoint: normal RealSky plus missing-catalog fallback with vanilla restored after file replacement. Verify structured diagnostics and capture evidence as needed.

### Verification
- Standard CTest passes all 18 targets and plugin verifier passes. Translation generator reports 170 unique IDs and validates the emitted UTF-16LE file.
- Audit ZIP entries, hashes, install layout, required files, and exclusions. DLL and RealSky match build/staged artifacts; config/translation assets match their source assets.
- Development staging has `F4SE/Plugins/StarrySkies.dll` and `StarrySkies/Catalogs/RealSky.bin` with no `Data` subfolder.
- User runtime checkpoint confirms normal rendering and missing-catalog vanilla fallback with bounded logs. G6 is not complete until those results and the archive audit pass.

### Rollback
- Revert C20 documentation/asset/package changes and restore the prior staged DLL/catalog through normal copy. Keep verified C16–C19 production code and do not alter external projects or the user's catalog files.
