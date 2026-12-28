# Investigation Log: Shared Absolute Sky Alignment
## Date: 2026-12-28
## Status: Corrected and Verified
## Type: Bug

### Symptom / Scope Profile

- **Primary Symptom / Goal**: OG and AE show a shared near-rigid absolute-alignment error of approximately 0.25° against Stellarium, while hourly and seven-day sidereal motion are correct.
- **User request**: "Alright, proceed with the analysis and see if we can correct this"
- **Reproduction Steps**: Capture the 400k catalog at October 23/30 2287 on OG or AE, generate frame-updated Stellarium references for the captured calendar fields, and compare `skyDirection` with the reference ENU vectors.
- **Conditions Required**: No special rendering settings; Community Shaders off.
- **Alternative Manifestations**: Approximately 5–8 pixels of coherent sky offset at common 1080p/1440p fields of view; constellation geometry is mostly preserved.
- **Frequency**: Always in the matched October OG/AE captures.

### Hypotheses Tested

| Hypothesis | Test Method | Result | Evidence |
|------------|-------------|--------|----------|
| AE native port or rendering transform differs from OG | Capture matched October 23/30 references on both runtimes and compare best-fit corrections | Rejected | OG correction 0.24958°/0.24985°, AE 0.24493°/0.24885°; both have the same shared offset |
| Calendar-driven motion or rotation pole is wrong | Fit common stars across each seven-day pair | Rejected | OG 7.0594108° vs 7.0594102° expected; AE 6.7320774° vs 6.7320773° expected; correct pole and micro-degree fit residuals |
| Current October Stellarium references use the wrong year | Inspect generated SSC and CSV dates/JDs | Rejected | Game year 287 is exported as AD 2287 in both October datasets |
| Original May alignment validation used mismatched years | Compare capture calendar fields with hardcoded Stellarium scripts | Confirmed | `alignment-runtime-a/b.json` report game year 288 (AD 2288); `stellarium-runtime-ab.ssc:9` and `stellarium-runtime1.ssc:8` hardcode AD 2287 |
| Fixed 365-day years lose Gregorian leap-day phase | Compare day counts and regenerate May references at the actual AD 2288 date | Confirmed | October 23 2287 to May 9 2288 is 199 days; the current function returns 198. Corrected May references expose a 0.735°/0.739° best-fit discrepancy, while October shows the complementary approximately 0.25° error |
| Gregorian day-count correction plus catalog refit from corrected May data fixes independent captures | Simulate the correction using May A only; validate on May B and all four independent October OG/AE captures | Confirmed | May B 0.01483° RMS; October OG 0.02981°/0.02991°; October AE 0.02653°/0.02452° |

### Root Cause

- **Technical Cause**: Two related errors define the absolute phase:
  1. The baked catalog orientation was fitted/validated against Stellarium May 9 **2287**, while the corresponding game captures were May 9 **2288**. The old ~0.015° validation therefore validated the wrong astronomical date.
  2. `ComputeGameDaysFromCalendar` uses fixed 365-day years. AD 2288 is a leap year, so dates after February 28 require one additional elapsed day to correspond to their actual Gregorian dates.
- **Location**: `src/Core/Rendering/SiderealSky.cpp:80-90`; canonical orientation in `assets/catalogs/RealSky.bin` and its expanded catalog descendants; old evidence scripts `build/stellarium-runtime-ab.ssc` and `build/stellarium-runtime1.ssc`.
- **First Appearance**: Existing alignment work was validated against the wrong-year reference; fixed 365-day arithmetic was made explicit in commit `211803f`.
- **Blame Commit**: `0b1bf73` (`feat: use astronomical sidereal star motion`) contains the associated baked orientation and sidereal model; `211803f` later preserved the no-leap behavior in calendar arithmetic.

### Data Loss / Risk Assessment

- **Corruption Risk**: No. The issue affects orientation and calendar calculations, not saved user catalogs or persistent settings.
- **Affected State**: Canonical RealSky and staged expanded 250k/400k catalog orientation; user-authored catalogs must not be rewritten.
- **Change Risk Level**: Medium. It touches shared Core date math and canonical binary catalog metadata, but has independent before/after validation on both runtimes.

### Correction Simulation

The candidate orientation was fitted only from the original May A capture with its corrected AD 2288 Stellarium reference and Gregorian day count. It was not fitted from any October capture.

| Validation set | Before RMS | Simulated after RMS |
|---|---:|---:|
| May A 2288 OG (fit source) | 0.14510° after Gregorian correction, before metadata refit | 0.01513° |
| May B 2288 OG (independent time) | 0.14098° | 0.01483° |
| October 23 2287 OG | 0.24227° | 0.02981° |
| October 30 2287 OG | 0.24178° | 0.02991° |
| October 23 2287 AE | 0.22040° | 0.02653° |
| October 30 2287 AE | 0.22600° | 0.02452° |

Candidate catalog Euler rotation: X `18.343523706590098°`, Y `313.5461424971616°`, Z `244.74859172838325°`. Matrix recomposition error is `6.18e-16`.

Evidence: `CORRECTION_SIMULATION.json` and `alignment-stellarium-may-2288.csv` in this session.

### Fix Candidates

- **Candidate 1 (recommended)**: Use Gregorian elapsed-day arithmetic and refit only the canonical built-in catalog orientation from corrected May A; propagate that orientation to the built-in expanded catalogs. Validate against independent May B and October OG/AE captures. This addresses both root causes.
- **Candidate 2**: Apply only a constant approximately 0.25° catalog correction. Rejected: it masks the reference-year problem and leaves leap-year seasonal motion wrong.
- **Candidate 3**: Correct only Gregorian arithmetic. Rejected: it makes the calendar phase consistent but leaves the invalid baked reference-year offset.

### Final Correction and Verification

- Implemented Gregorian arithmetic and a direct raw-catalog metadata fit. Runtime integration exposed and eliminated analysis-only Euler composition errors; the final float rotation is 17.863115310668945 / 313.3779296875 / 245.427978515625.
- Fresh OG capture: **0.0263190° RMS** over 31 stars. Fresh AE capture: **0.0204481° RMS** over 30 stars. Both used October 23 2287 and the final 400k catalog and passed G5's ≤0.035° criterion.
- Full suite 34/34 PASS in 9.65 s; G1–G5 PASS; audit verdict CONTINUE. No persistent fallback or user-catalog changes.
