# Progress Log: Shared Absolute Sky Alignment

## Scope 1 — Core Calendar Implementation

Assigned: Core implementation agent.
Files: `src/Core/Rendering/SiderealSky.cpp`, `tests/Core.Tests/SiderealSkyTests.cpp`.
Status: complete — G1 PASS.

### Onboarding and Phase 0

- Onboarding: complete. Shell: Git Bash `/usr/bin/bash`, GNU bash 5.2.37(1)-release (`x86_64-pc-msys`); chaining operator `&&` verified with `ls && ls`.
- Phase 0 disagreement statement: "No disagreements found — contract matches files `src/Core/Rendering/SiderealSky.cpp` (lines 80–91), `tests/Core.Tests/SiderealSkyTests.cpp` (lines 300–312), `ARCHITECTURE_CONTRACT.md` (Sub-Agent Scopes #1), and `GATES.md` (G1)."

### Fix Validation Evidence (raw)

1. Pre-fix baseline (`ctest --test-dir build/windows-msvc-release -C RelWithDebInfo -R "Core.SiderealSky" --output-on-failure` against unchanged old test):
   ```text
   1/1 Test #7: Core.SiderealSky .................   Passed    0.01 sec
   100% tests passed, 0 tests failed out of 1
   ```
   (Old test pinned the buggy `198.1078714132309` value, so baseline passed while asserting the bug.)
2. Reproduction test (updated Gregorian expectations applied, production code still pre-fix):
   ```text
   FAIL: Gregorian calendar matches the validated May 9 reference in leap year 288
   FAIL: leap-year Mar 1 follows Feb 29 on day 130
   SiderealSkyTests: FAIL (2 of 60 checks failed)
   0% tests passed, 1 tests failed out of 1
   ```
   With pre-fix arithmetic, `(288, 5, 9, 2.588913917541504)` evaluated to `198.1078714132309` instead of `199.1078714132309`, and `(288, 3, 1, 0.0)` evaluated to `129` instead of `130`. Pre-fix `(288, 2, 28)` and `(288, 2, 29)` happened to return `128` and `129` because `288-01-01` still landed on day 70 in 365-day arithmetic, masking the missing leap day until March 1.
3. Fix applied (`src/Core/Rendering/SiderealSky.cpp`):
   - Added anonymous-namespace `constexpr long long DaysFromCivil(int year, unsigned int month, unsigned int day) noexcept` using Howard Hinnant's proleptic Gregorian civil-to-days algorithm (era length 400 years / 146097 days, leap rule year % 4 == 0 except centuries unless divisible by 400). Offset `gameYear + 2000` is congruent modulo 400, so numeric game-year arguments map to the same Gregorian leap calendar as AD `gameYear + 2000`.
   - `ComputeGameDaysFromCalendar` now returns `static_cast<double>(DaysFromCivil(gameYear, gameMonth, gameDay) - DaysFromCivil(287, 10, 23)) + gameHour / 24.0`.
   - Public signature in `src/Core/Rendering/SiderealSky.h` and sole production caller `src/Composition.cpp:559` unchanged. Invalid-input guard (`gameMonth < 1 || gameMonth > 12 || gameDay < 1 || gameDay > 31 || !std::isfinite(gameHour)` returning quiet NaN) unchanged.
   - Updated `TestCalendarDays` in `tests/Core.Tests/SiderealSkyTests.cpp`: May 9 reference hour `199.1078714132309` (hour `2.588913917541504`), `288-01-01 = 70`, added `288-02-28 = 128`, `288-02-29 = 129`, `288-03-01 = 130`; existing epoch `0`, Oct 30 `7`, fractional hour `0.087998757759730026`, and invalid-input NaN checks retained.
4. Verification after fix:
   - Build: `cmake --build --preset windows-msvc-release --target Core.SiderealSky Infrastructure.SiderealSkyAdapter` — succeeded (MSBuild 18.7.8).
   - CTest (`-R "SiderealSky"`):
     ```text
     1/2 Test #7: Core.SiderealSky ....................   Passed    0.01 sec
     2/2 Test #8: Infrastructure.SiderealSkyAdapter ...   Passed    0.01 sec
     100% tests passed, 0 tests failed out of 2
     ```
   - Direct executable run of `Core.SiderealSky.exe`:
     ```text
     PASS: IdentityAtTimeZero
     PASS: NegativeAngle
     PASS: SiderealDayRepeat
     PASS: PoleAndLatitude
     PASS: PreviousTimePositiveDelta
     PASS: NegativeWrappedDelta
     PASS: InvalidInput
     PASS: CalendarDays
     SiderealSkyTests: PASS (8 cases, 60 checks, 0 failures)
     ```
5. Adjacent code / do-not-fix-what-is-not-broken check: "I verified that sidereal rotation, axis-angle math, previous-frame estimation, and the infrastructure sidereal adapter still behave correctly by running `Core.SiderealSky` (all non-calendar cases and invalid-input NaN checks pass) and `Infrastructure.SiderealSkyAdapter` (passes)."

Deliverable 4 checks: no public interface changed (`ComputeGameDaysFromCalendar` signature identical; no header edit); no shared state fields renamed; standard Visual Studio target builds clean. Full-suite ctest (G4), catalog binaries (G2/G3), and deployment (G5) remain with the parent agent.

## Scope 2 — Built-in Catalog Metadata and Independent Validation

Assigned: parent agent.
Files: `assets/catalogs/RealSky.bin`, `tests/Infrastructure.Tests/StrcRepositoryTests.cpp`, staged built-ins under `dist/`, session validation artifacts.
Status: implementation and pre-runtime verification complete; G2/G3/G4 PASS.

### Implementation and verification evidence

- Added `realign_builtin_catalogs.py`; it validates STRC magic/version/count/size and prior rotation, writes only the float Euler field, and verifies the results.
- `CATALOG_REALIGNMENT.json` records before/after hashes. Actual float rotation is 18.343523025512695 / 313.546142578125 / 244.74859619140625. All changed byte indices are within 52–62; outside-rotation SHA-256 values are unchanged. Canonical and staged RealSky SHA-256 is `a0ae00769387f4e90d5471fe96010e9379469cc974c04026e055bd5d3c7b6736`; 250k is `00423eca743932153c11e2d9cd56868930faef2ed2f91019689f574c808da944`; 400k is `06fc818a9e18cfb816305dea57fb06cad06a5a9f1a722dc7133059685fe8be9b`.
- Updated only the RealSky rotation expectation in `tests/Infrastructure.Tests/StrcRepositoryTests.cpp`. Focused result: 7/7 cases, 357/357 checks.
- `VALIDATION.json` uses the actual corrected binary and Gregorian model. May A/B: 0.0151336°/0.0148260° RMS. October OG: 0.0298054°/0.0299077°. October AE: 0.0265283°/0.0245199°. Seven-day motion deltas: OG -0.0000006094°, AE -0.0000001122°.
- Full Visual Studio build passed; 34/34 CTest targets passed in 10.07 s. Query + Load + Version and OG/AE packed metadata pass.
- No Documents user catalog path is included in the utility or modified by this work.

I verified that catalog loading/protection, star records, sidereal motion, previous-frame estimation, rendering tests, and OG/AE metadata still behave correctly through the focused 357-check STRC run, 60-check Core run, independent motion simulation, and full 34-target suite.

### Phase 3 runtime finding and correction

- The first fresh OG capture used the correct October 23 2287 date and deployed metadata but measured **0.4329377° RMS**, failing G5. Direct comparison of `rotatedDirection` identified a row/column composition error in the analysis-only conversion from fitted rotation to stored Euler angles.
- Corrected the conversion to compose the C++ column-vector Euler matrix as `M_new = M_old @ correction.T`; runtime row-vector correction is `M_new.T @ M_old`. The previous candidate was replaced with X `17.871358770087642°`, Y `313.58671555725823°`, Z `245.39921808421423°`.
- Rebuilt all built-ins. Actual float rotation is 17.87135887145996 / 313.5867004394531 / 245.3992156982422. Canonical/remote RealSky SHA-256 `33a44ca4e8048643d07b828a5735a7f8e7b7e1752c91856459bfc4a7be72ac95`; 250k `1ec8ce40c6310d4efd2220e4b285843e4d59918f2ee258983c987cb4f0e70f9e`; 400k `1a50bc4e7a35b94015515edcf7cdf60045cbcb32b7193ca854b63a8cbf888586`.
- Actual-artifact validation again passes: May A/B 0.0151336°/0.0148259° RMS; October OG 0.0298121°/0.0299145°; October AE 0.0265334°/0.0245250°. Full suite 34/34 PASS in 11.47 s. DLL remains `91b2a5224aec321c7c8edb6f54dc002a833116b7409f6e2a88c397e4212edec5`; remote catalog hashes match. Fresh OG/AE captures are still required.

### Direct raw-catalog fit after second runtime comparison

- The second OG capture measured **0.1603490° RMS**, still failing G5. Comparing actual `catalogDirection` → `rotatedDirection` equations showed that the correction must be fitted directly against raw catalog directions, without composing through the old metadata matrix.
- Replaced the fit source with raw `catalogDirection`; the direct matrix is `M_new = correction.T`, and old-to-new row correction is `M_old @ M_new.T`. Final float rotation: 17.863115310668945 / 313.3779296875 / 245.427978515625.
- Independent actual-artifact validation: May A/B 0.0151336°/0.0148264° RMS; October OG 0.0298056°/0.0299079°; October AE 0.0265283°/0.0245196°. Direct simulation through the second fresh capture's own sky matrix and exact C++ rotation convention predicts **0.0201983° RMS** (31 stars, max 0.0482124°).
- Full suite 34/34 PASS in 9.65 s. Canonical/remote RealSky SHA-256 `7a32c11ec705f838d331a0486936c87bf8616305909261ae33f610ef6ce2379c`; 250k `9fb6869ad66273c69106ab9a88d9fd4544cde20648c0456fdb8d9a6a25ae858b`; 400k `01aeee1bda0fcc665b9692c6be98d72f72f24b7af5a74bdd295a45f3caf1f507`. Fresh captures with this final metadata are required.

### Final runtime verification

- OG fresh capture, October 23 2287, final 400k metadata: **0.0263190° RMS**, 31 stars, max 0.1013749°. Evidence: `OG_RUNTIME_VALIDATION.json` and `alignment-stellarium-og-runtime.csv`.
- AE fresh capture, October 23 2287, final 400k metadata: **0.0204481° RMS**, 30 stars, max 0.0667073°. Evidence: `AE_RUNTIME_VALIDATION.json` and `alignment-stellarium-ae-runtime.csv`.
- OG/AE logs show the known initial catalog retry followed by successful 400000-instance rendering and capture; no persistent fallback. Logs preserved as `OG_RUNTIME.log` and `AE_RUNTIME.log`.
- G1–G5 PASS; session verdict CONTINUE. `AUDIT_REPORT.md` is complete.

### Pre-fix built-in inventory

| File | Bytes | Float Euler X/Y/Z | SHA-256 |
|---|---:|---|---|
| `assets/catalogs/RealSky.bin` | 5,251,456 | 18.103866577148438 / 313.4615478515625 / 245.0877685546875 | `70e8e485012b2b539098838c52233d4483ebcce8d94c525d425f6f3af45e0c81` |
| `dist/StarrySkies-DEV/StarrySkies/Catalogs/RealSky.bin` | 5,251,456 | same | `70e8e485012b2b539098838c52233d4483ebcce8d94c525d425f6f3af45e0c81` |
| `hyg_v42_tycho2_250k.bin` | 12,000,256 | same | `972400637da01f67470580291e0475f1e353472f273f8ff27d37e1487b20e124` |
| `hyg_v42_tycho2_400k.bin` | 19,200,256 | same | `97110934f18c1da344a7da7ef896344d8ddd314dfdc834fd4304263a2cd072e6` |
