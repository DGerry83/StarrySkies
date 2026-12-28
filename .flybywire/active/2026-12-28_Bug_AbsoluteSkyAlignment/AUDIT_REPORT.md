# Audit Report: Shared Absolute Sky Alignment
## Date: 2026-12-28
## Type: Bugfix
## Status: Static audit complete; G5 runtime captures open

### Gate Verdicts

| Gate ID | Criterion | Verdict | Evidence |
|---------|-----------|---------|----------|
| G1 | Gregorian date behavior and focused tests | PASS | `GATES.md` G1; Core 60/60 checks; adapter tests pass |
| G2 | Built-in rotation and byte/user-data preservation | PASS | `CATALOG_REALIGNMENT.json`; STRC 357/357 checks |
| G3 | Independent absolute alignment and motion | PASS | `VALIDATION.json`; October ≤0.02991° RMS; motion delta ≤0.00000061° |
| G4 | Full build, tests, exports, OG/AE metadata | PASS | 34/34 CTests in 10.07 s; post-build verifier PASS |
| G5 | Matching deployments and fresh OG/AE captures | FAIL | Deployment hashes match; fresh captures not yet evaluated |

### Session Verdict

- **Verdict**: KILL
- **Reason**: G5 remains unmet pending one fresh capture on each runtime. Static audit found no violations; the runtime gate is the only blocker.

### Frozen Gates Integrity

- [x] `GATES.md` exists and was frozen before implementation at `2026-12-28T11:24:05-05:00`.
- [x] Diff against `e7e23b4` shows only verdict/evidence changes; criteria and freeze timestamp are unchanged.
- [x] No post-freeze criterion modification detected.

### Invariant Check Results

- [x] Public interfaces preserved: `SiderealSky.h` is unchanged; the sole Composition caller requires no edit.
- [x] Shared state shape stable: no state fields, schemas, or persistent settings changed.
- [x] Language/runtime compliance: C++23 `constexpr`/`noexcept` integer date math; OG/AE metadata passes.
- [x] Public utility signatures stable: `ComputeGameDaysFromCalendar` signature unchanged.
- [x] Minimal change followed: one production function plus a private date conversion helper, focused test expectations, and 12 bytes per built-in.
- [x] Layering preserved: Core gains no Application/Infrastructure include; Application and production Infrastructure are unchanged.

### Principles & Anti-Patterns Check

- [x] `DaysFromCivil` has one responsibility: civil-date conversion to a day serial.
- [x] Domain, persistence, and validation concerns remain separate.
- [x] Existing abstractions are used; no dependency inversion violation.
- [x] No global mutable state introduced.
- [x] No God class, control-flow sprawl, or new abstraction added.
- [x] Gregorian arithmetic is isolated and named; the intentional pre/post rotation constants are documented in the session utility.

### Native Interop & Hot-Path Checklist

- **Process-global state**: No DLL path, environment, working directory, OS hook, registry, handle, or global engine state is changed.
- **Hot-path allocation**: The per-frame calendar path performs integer/floating-point arithmetic only; no heap allocation, strings, containers, closures, or I/O are introduced.
- **Resource-acquisition symmetry**: No native resource, engine object, subscription, or handle is acquired.

### Bugfix Verification

- [x] Root cause addressed by both Gregorian arithmetic and correction of the invalid reference-year-derived orientation.
- [x] Pre-fix reproduction failed May/March Gregorian expectations and produced 0.22–0.24° October residuals.
- [x] Independent corrected-artifact checks achieve ≤0.02991° October RMS and ≤0.01514° May RMS.
- [x] Catalog loading/protection, star bytes, sidereal motion, previous-frame estimation, renderer tests, and OG/AE metadata pass.
- [x] Before/after evidence is recorded in `PROGRESS_LOG.md`, `CATALOG_REALIGNMENT.json`, and `VALIDATION.json`.

### Similar Bugs Sweep

- **Patterns Searched**: fixed 365-day arithmetic, old Euler constants, all `ComputeGameDaysFromCalendar` callers, and built-in canonical/deployment rotation copies.
- **Files Checked**: `src/`, `tests/`, `tools/`, canonical RealSky, and all three staged built-ins.
- **Findings**: No other production 365-day calendar implementation or old production Euler expectation remains. The old rotation appears only as the session utility's validated pre-fix input. `365` remains only as a mathematical constant inside the Gregorian algorithm. The sole production caller is `src/Composition.cpp:559`.

### Violations Found

None in the static audit.

### Runtime Integration Finding

- The first fresh OG capture failed at **0.4329377° RMS** and invalidated the initial analysis-only Euler composition evidence. The production calendar and renderer were not the cause; the analysis had composed the row-vector correction with a column-vector Euler matrix in the wrong order.
- Corrected the conversion and replaced the built-in metadata with float rotation 17.87135887145996 / 313.5867004394531 / 245.3992156982422. Independent actual-artifact validation passes G3 again, the full suite passes 34/34 in 11.47 s, and corrected local/remote catalog hashes match.
- This finding is recorded in `PROGRESS_LOG.md`; G5 remains open until fresh captures use the corrected metadata.
- A second fresh OG comparison measured **0.1603490° RMS** and prompted a direct raw-catalog fit. The final metadata is fitted from `catalogDirection` with `M_new = correction.T`, eliminating composition through the old metadata. Direct simulation through that fresh capture's own sky matrix predicts **0.0201983° RMS**. Full suite passes 34/34 in 9.65 s and final local/remote hashes match.

### Recommendations

Complete G5 with one fresh OG and one fresh AE alignment capture at October 23 or 30 using the 400k built-in catalog, then evaluate exact-time Stellarium RMS and logs.
