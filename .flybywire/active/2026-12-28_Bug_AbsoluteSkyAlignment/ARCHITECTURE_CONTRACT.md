# Architecture Contract: Shared Absolute Sky Alignment
## Date: 2026-12-28
## Type: Bugfix
## Related Investigation: [INVESTIGATION_LOG.md](INVESTIGATION_LOG.md)

### Change Specifics

- **Root Cause**: The built-in catalog orientation was fitted against May 2287 references although the source game captures were May 2288, and fixed 365-day arithmetic omits the 2288 leap day.
- **Trigger Conditions**: Absolute alignment against real Stellarium dates, especially dates whose correct reference was not the erroneously fitted May 2287 reference.
- **First Appearance**: `0b1bf73` contains the associated baked orientation/sidereal model; `211803f` made the no-leap calendar arithmetic explicit.
- **Data Loss Risk**: No user data corruption. Only tracked built-in metadata and generated deployment copies are intentionally changed.
- **Blame Analysis**: See [INVESTIGATION_LOG.md](INVESTIGATION_LOG.md).
- **Fix Scope**: Correct Gregorian elapsed-day math and replace only the built-in catalogs' Euler rotation metadata with the validated fit.

### Structural Invariants

- Preserve `ComputeGameDaysFromCalendar` and all other public signatures.
- Preserve Core ← Application ← Infrastructure dependency direction and keep engine types out of Core.
- Preserve sidereal rate, rotation pole, previous-frame motion-vector logic, catalog schema, star records, catalog counts, read-only flags, and attribution bytes.
- Change only the 12-byte STRC v5 rotation field in each built-in catalog; do not alter user-authored catalogs.
- Fit metadata only from corrected May A. May B and the four October OG/AE captures remain independent validation sets.
- Keep the change minimal; no renderer, DMUI, bloom, hook, or native-address changes.

### Files to Modify

| File | Change Type | Invariants Applied | Risk Level | Lines Affected (Est.) |
|------|-------------|--------------------|------------|-----------------------|
| `src/Core/Rendering/SiderealSky.cpp` | Modify | Gregorian date-to-days conversion; signature unchanged | Medium | 15–30 |
| `tests/Core.Tests/SiderealSkyTests.cpp` | Modify | Epoch/hour regressions plus leap-day and May expectations | Low | 10–20 |
| `assets/catalogs/RealSky.bin` | Modify binary | Only rotation offsets 52/56/60 change | Medium | 12 bytes |
| `tests/Infrastructure.Tests/StrcRepositoryTests.cpp` | Modify | Expected built-in rotation updated; all other pins unchanged | Low | 2–4 |
| `.flybywire/active/2026-12-28_Bug_AbsoluteSkyAlignment/realign_builtin_catalogs.py` | Add | Verifies old values, updates only built-ins, proves byte preservation | Low | 80–140 |
| `.flybywire/active/2026-12-28_Bug_AbsoluteSkyAlignment/VALIDATION.json` | Add | Independent before/after evidence | Low | Evidence only |
| `docs/HANDOFF.md`, `docs/PROGRESS_LOG.md` | Modify | Current state and verification record | Low | 5–15 |

Generated deployment targets, not canonical sources: `dist/StarrySkies-DEV/StarrySkies/Catalogs/RealSky.bin`, `hyg_v42_tycho2_250k.bin`, and `hyg_v42_tycho2_400k.bin` receive the same 12-byte metadata correction. The remote AE package is regenerated from `dist`.

### Fix Strategy

- **Approach**: Replace fixed 365-day year arithmetic with proleptic Gregorian elapsed-day arithmetic. Set built-in Euler metadata to the Phase 0 fit: X `18.343523706590098°`, Y `313.5461424971616°`, Z `244.74859172838325°`, serialized as float values. Re-run the independent simulation against the actual corrected artifacts.
- **Lines Affected**: Approximately 40–70 source/test lines plus 12 bytes per built-in catalog and one session utility.
- **Rollback Strategy**: Revert the tracked source/test/catalog commit; restore the remote package from its automatic pre-deployment backup. No user catalogs are touched.
- **Similar Code Search**: Check for other fixed 365-day calculations, duplicated old Euler constants, and canonical/deployed built-in rotation mismatches.

### Migration Strategy

No schema or interface migration. Existing settings and user catalogs load unchanged. Built-in catalogs are replaced through normal development deployment.

### Sub-Agent Scopes

1. **Core calendar implementation agent**: `SiderealSky.cpp` and `SiderealSkyTests.cpp` only. Must reproduce the May 198-day failure expectation, implement Gregorian arithmetic, and run the focused test.
2. **Parent agent**: Built-in metadata utility, binary updates, STRC expectation, independent simulation, full suite, deployment, and audit. This keeps binary/catalog writes separate from the Core workstream.

No native reverse engineering or Ghidra context switch is required.
