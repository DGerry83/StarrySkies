# Frozen Acceptance Gates: Shared Absolute Sky Alignment
## Frozen At: 2026-12-28T11:24:05-05:00
## Source: [ARCHITECTURE_CONTRACT.md](ARCHITECTURE_CONTRACT.md)

| Gate ID | Criterion | Owner | Verdict | Evidence |
|---------|-----------|-------|---------|----------|
| G1 | `ComputeGameDaysFromCalendar` preserves epoch/hour/day behavior and returns 70 days for 288-01-01, 128 for 288-02-28, 129 for 288-02-29, 130 for 288-03-01, and `199.1078714132309` for the May 9 reference hour; invalid-input behavior remains unchanged and `Core.SiderealSky` passes | Core implementation agent | PASS | `Core.SiderealSky` passes: `SiderealSkyTests: PASS (8 cases, 60 checks, 0 failures)`; `ctest -R SiderealSky` 2/2 passed (`Core.SiderealSky`, `Infrastructure.SiderealSkyAdapter`). Pre-fix repro with updated expectations failed 2/60 checks (May 9 returned 198.1078714132309, Mar 1 returned 129). Epoch/hour/Oct 30/invalid-NaN checks unchanged and passing. |
| G2 | Canonical RealSky and all three staged built-ins contain the corrected float Euler rotation; only bytes 52–63 differ from their pre-fix counterparts, star counts/protection/attribution are unchanged, no Documents user catalog is modified, and `Infrastructure.StrcRepository` passes | Parent | PASS | `CATALOG_REALIGNMENT.json`: actual float rotation 17.87135887145996 / 313.5867004394531 / 245.3992156982422; all changed indices are within 52–62; outside-rotation SHA-256 values are unchanged; counts remain 109400/250000/400000. Utility paths contain only `assets`/`dist`, no Documents path. `Infrastructure.StrcRepository`: 7/7 cases, 357/357 checks. |
| G3 | Using the actual corrected artifacts and Gregorian model, May A/B each achieve ≤0.020° RMS and every independent October OG/AE capture achieves ≤0.035° RMS against its exact-time Stellarium reference; seven-day angular motion remains within 0.00001° of the previously verified values | Parent | PASS | `VALIDATION.json`: May A/B 0.0151336°/0.0148259°; OG October 0.0298121°/0.0299145°; AE October 0.0265334°/0.0245250°. Motion deltas from prior measurements: OG -0.0000006094°, AE -0.0000001122°. Actual-vs-fit matrix norm 3.77e-07. Initial row/column composition error was corrected and revalidated. |
| G4 | The standard Visual Studio build succeeds, all 34 CTest targets pass, and Query + Load + Version plus packed OG 1.10.163/AE 1.11.240 metadata verification passes | Parent | PASS | Full Visual Studio RelWithDebInfo build passed; CTest 34/34 passed in 11.47 s; post-build verifier reports Query + Load + Version and compatible versions 1.10.163/1.11.240, status PASS. |
| G5 | Corrected local OG and remote AE deployments have matching DLL/catalog hashes and one fresh alignment capture on each runtime achieves ≤0.035° RMS with normal rendering and no new fallback/log errors | User runtime capture + parent analysis | FAIL | Deployed DLL SHA-256 `91b2a5224aec321c7c8edb6f54dc002a833116b7409f6e2a88c397e4212edec5`; remote matches. Remote RealSky/250k/400k hashes match `CATALOG_REALIGNMENT.json`; 19-file install verified. Fresh captures not yet evaluated. |

## Session Verdict

- **Verdict**: KILL
- **Reason**: Pre-fix production does not meet G1–G5. Criteria are frozen for the remediation; verdicts may be replaced only by raw PASS/FAIL evidence during execution and audit, without changing criteria or the freeze timestamp.

GATES.md is frozen as of the timestamp above. Any post-freeze criterion or timestamp modification invalidates the affected gate and fails the audit.
