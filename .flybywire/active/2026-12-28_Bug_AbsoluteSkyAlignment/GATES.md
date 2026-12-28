# Frozen Acceptance Gates: Shared Absolute Sky Alignment
## Frozen At: 2026-12-28T11:24:05-05:00
## Source: [ARCHITECTURE_CONTRACT.md](ARCHITECTURE_CONTRACT.md)

| Gate ID | Criterion | Owner | Verdict | Evidence |
|---------|-----------|-------|---------|----------|
| G1 | `ComputeGameDaysFromCalendar` preserves epoch/hour/day behavior and returns 70 days for 288-01-01, 128 for 288-02-28, 129 for 288-02-29, 130 for 288-03-01, and `199.1078714132309` for the May 9 reference hour; invalid-input behavior remains unchanged and `Core.SiderealSky` passes | Core implementation agent | FAIL | Current implementation returns 198 rather than 199 for May 9 |
| G2 | Canonical RealSky and all three staged built-ins contain the corrected float Euler rotation; only bytes 52–63 differ from their pre-fix counterparts, star counts/protection/attribution are unchanged, no Documents user catalog is modified, and `Infrastructure.StrcRepository` passes | Parent | FAIL | Built-ins still contain the old rotation and test expectation |
| G3 | Using the actual corrected artifacts and Gregorian model, May A/B each achieve ≤0.020° RMS and every independent October OG/AE capture achieves ≤0.035° RMS against its exact-time Stellarium reference; seven-day angular motion remains within 0.00001° of the previously verified values | Parent | FAIL | Current October RMS is 0.22040–0.24227°; simulation predicts the criterion is achievable |
| G4 | The standard Visual Studio build succeeds, all 34 CTest targets pass, and Query + Load + Version plus packed OG 1.10.163/AE 1.11.240 metadata verification passes | Parent | FAIL | Not evaluated after the correction |
| G5 | Corrected local OG and remote AE deployments have matching DLL/catalog hashes and one fresh alignment capture on each runtime achieves ≤0.035° RMS with normal rendering and no new fallback/log errors | User runtime capture + parent analysis | FAIL | Awaiting implementation, deployment, and fresh captures |

## Session Verdict

- **Verdict**: KILL
- **Reason**: Pre-fix production does not meet G1–G5. Criteria are frozen for the remediation; verdicts may be replaced only by raw PASS/FAIL evidence during execution and audit, without changing criteria or the freeze timestamp.

GATES.md is frozen as of the timestamp above. Any post-freeze criterion or timestamp modification invalidates the affected gate and fails the audit.
