# Investigation Log: Sky Alignment and Catalog UI Simplification

## Date: 2026-12-27
## Status: Scope Checked
## Type: Feature

### Scope

- Align the HYG/J2000 real-sky catalog with a reference view from Fenway Park, Boston, at a recorded Fallout 4 date/time and camera orientation, using Stellarium as the independent reference.
- Preserve or deliberately revise the engine's daily and seasonal star rotation.
- Replace folder-oriented catalog browsing with one combined catalog dropdown, retain only Documents-user Save As, and remove user-facing recipe load/save and sidecar creation.

### Engine evidence

`C:/Users/Matt/source/repos/f4_decomp/src/f4staging/f4blk_140650000_8_f2.cpp:261-325` (`Stars::Update`, OG `0x140658fd0`) computes:

```text
time = hour / 24 + GetDaysPassed()
angle = fmod(time, fStarsRotateDays) * 2π / fStarsRotateDays
```

The axis is normalized from `(-0.09, 0.35, 1)`, approximately `(-0.0846, 0.3291, 0.9405)`. `fStarsRotateDays = 1.0027`. At the same hour on successive days, the angle changes by approximately `-0.96938°`; a full drift takes about 371.37 game days, not an astronomical sidereal year.

Starry Skies already reads the resulting `Stars.nif` current and previous world transforms, so fitting catalog metadata rotation can preserve this daily/annual motion without a second runtime rotator.

### Alignment candidates

1. **One-time vector fit plus existing engine rotation (leading)**
   - Record a reference game date/time, Fenway camera orientation, and bright-star correspondences.
   - Use Stellarium at the Fenway coordinates and same timestamp as the independent reference.
   - Fit one static catalog rotation using multiple bright stars (Kabsch or equivalent), then validate at a second date and camera direction.
   - Preserves existing engine transforms, motion vectors, and current/previous-frame behavior.

2. **Manual Stellarium comparison and slider adjustment**
   - Simpler tooling but slower, subjective, and less accurate than a multi-star fit.

3. **Custom astronomical rotation**
   - Replace the vanilla day period with the astronomical sidereal-day value `0.9972696` or compute rotation independently.
   - Provides an approximately 365-day seasonal cycle but changes vanilla behavior and requires separate validation.

### Stellarium reference workflow

- Use Fenway Gate D at `42.34553, -71.09817` ([OpenStreetMap node](https://www.openstreetmap.org/node/12387148948)), corroborated by the [MLB ballpark guide](https://www.mlb.com/redsox/ballpark/information/guide). Gate D is the practical entrance behind home plate; small location uncertainty has negligible stellar effect.
- Use the actual in-game timestamp and camera orientation rather than assuming a vault-exit time. Time error dominates GPS error.
- Disable atmosphere, landscape, fog, and light-pollution effects. Pause Stellarium time and use perspective projection/FOV matched to the game.
- Export 6–12 bright-star geometric altitude/azimuth values using `core.getObjectInfo`, with `core.output`/`core.saveOutputAs` for CSV. Relevant official APIs: [StelMainScriptAPI](https://github.com/Stellarium/stellarium/blob/master/src/scripting/StelMainScriptAPI.hpp) and [StelObject information](https://github.com/Stellarium/stellarium/blob/master/src/core/StelObject.cpp).
- Solve one proper 3D rotation with the recorded `SkyTransformSnapshot.RotationRows` included in the forward model. Decompose into Starry Skies' X-then-Y-then-Z metadata convention and keep it fixed afterward.
- Validate at another camera direction and at a second date at the same hour. A fixed metadata rotation cannot also correct a separate engine-axis error; if a real sidereal year is required, evaluate `fStarsRotateDays = 0.9972696` separately from alignment.

### Alignment capture implementation

- Rendering now includes **Capture Alignment Reference**. It writes `Documents/My Games/Fallout4/F4SE/StarrySkies/alignment-reference.json` with exact camera vectors/matrices, computed yaw/pitch/roll/FOV, player position, game timestamp, current/previous sky transforms, catalog rotation, and up to 32 bright visible hero stars with source IDs and projected pixels.
- The output also includes Fenway Gate D coordinates for Stellarium setup. This supplies the correspondence data needed for the one-time vector fit without requiring RenderDoc pixels.
- Camera basis extraction and JSON/projection/writer-failure tests pass. Full suite: 32/32 targets in 9.53 s. Deployed SHA-256: `64145115a3b0abb6481e97c086e95a5f396e2c6906550a20289444666c918cf3`.

### Alignment fit result

- Stellarium 26.3 generated `alignment-stellarium.csv` and `fenway-alignment.png` from the Fenway JSON. All 31 valid HIP lookups resolved.
- Kabsch fitting of original HYG directions to Stellarium geometric ENU directions gives **X=42.984204889862355°, Y=0.05747375317745635°, Z=293.11497030396646°**. RMS angular error is **0.0203857811°**, maximum **0.0899547639°**.
- `RealSky.bin` now contains this metadata rotation and remains protected. Canonical and deployed SHA-256: `874fa54f77deaa81bdd04bd833ae2c0548286c999969d52e6839846d49e37ac6`. Full suite: 32/32 PASS in 10.05 s. OG visual confirmation is pending.
- Evidence: `ALIGNMENT_FIT.json` and `alignment-stellarium.csv` in this session folder.

### Alignment convention correction and latest verification

- The initial matrix fit exposed a row/column convention error during metadata application. Direct refits now use the renderer's column-vector Euler decomposition and evaluate `catalogDirection @ fittedRotation.T`.
- Current catalog rotation is **X=346.9296509982928°, Y=41.32209626232743°, Z=70.68938960200951°**. Latest direct Stellarium verification is **0.1079042849° RMS / 0.5447566859° maximum** across 30 valid HIP correspondences. `RealSky.bin` remains protected; canonical/deployed SHA-256 is `b9c40781d1c92f4cd48cbfc048dbc450c5812d088c86e09e8a57947c6845caf6`.
- Full suite: 32/32 PASS in 9.73 s. Labeled comparison files are `build/alignment-annotated.png`, `build/alignment-comparison.png`, and `build/alignment-comparison.csv`.

### Actual star-layer comparison and proper-rotation refit

- The capture button now also writes `alignment-stars.bmp`. Annotating the actual rendered pixels confirms that current HIP projections land on their stars. The user identified the Big Dipper and questioned whether its handle was mirrored.
- A fresh Stellarium export for the exact captured camera/time includes all seven bright Big Dipper stars. Three signed scalar-triple-product checks have matching signs and nearly equal magnitudes in the renderer and Stellarium. A proper Kabsch fit has determinant +1 and reaches **0.0356820° RMS / 0.1651981° maximum** over 30 HIP stars; reflecting any axis before fitting leaves **23.7643846° RMS**. The catalog is rotated incorrectly, not mirrored.
- The earlier Stellarium coordinate export is superseded by the exact-time export and screenshot `build/stellarium-output/fenway-current.png`. Actual/expected annotations are `build/alignment-stars-actual.png`, `build/alignment-stars-expected.png`, and `build/alignment-current-comparison.png`; numeric evidence is `build/alignment-current-analysis.json`.
- Corrected metadata rotation is **X=4.6975296351298566°, Y=316.9161353936861°, Z=263.102279400213°**. After STRC float serialization, direct verification is **0.0357750° RMS / 0.1654304° maximum**. Only header bytes 52–63 changed; all 109,400 records and protection flags are preserved. Canonical/deployed SHA-256: `cb4a31e5410ca6e5ec9c37d3675b82e25ba8153e9089026c812fc7b34d191ce8`. Full suite: 32/32 PASS in 11.05 s. OG visual/capture validation is next.

### Second-direction Orion capture and handedness correction

- The next OG capture faced azimuth **111.737°** (ESE), pitch **12.828°**, at 02:44:26.557. HIP IDs positively identify Orion: Betelgeuse, Rigel, Bellatrix, Mintaka, Alnilam, Alnitak, and Saiph. Annotation: `build/alignment-orion-annotated.png`.
- This independent view showed that the preceding fit had omitted `SkyTransformSnapshot.RotationRows` and therefore did not validate world-space placement. It also retained TheStars' deliberate HYG `(x,-y,z)` conversion. Restoring original HYG handedness requires negating catalog Y before fitting a proper rotation; Euler rotations alone cannot correct that reflection globally.
- Direct catalog-vs-Stellarium J2000 verification is **0.06550° RMS / 0.32486° maximum**. With Y restored, engine sky rows included, and Stellarium ENU mapped to FO4 `[east,north,up]`, the proper fit is **0.06283° RMS / 0.31250° maximum** over 32 stars. Serialized world-space verification is identical to float precision.
- `RealSky.bin` now negates every star direction Y and uses **X=359.46727375040643°, Y=8.302044244657578°, Z=301.2155628133704°**. Canonical/deployed SHA-256: `f8271be10744444e22ae0801f72424c83453158e240e4509703cc074f1c76dee`. A Sirius direction regression pins the restored handedness. Full suite: 32/32 PASS in 12.25 s. OG visual/capture validation is next. This result supersedes the preceding local pre-sky fits and their no-mirroring conclusion.

### UI scope

- Combined Game/Documents dropdown with immediate catalog load.
- No folder selection or destination picker; Save As remains Documents-only.
- Remove user-facing recipe load/save and new `.recipe.json` sidecars while preserving existing files.
- Keep protected/read-only behavior, overwrite/delete confirmations, New/Generate/Revert, rotation editing, and preview.

### Risks

- Exact vault-exit time and Fenway entrance GPS must not be invented; use a recorded reference save/timestamp.
- HYG J2000 coordinates and Stellarium apparent coordinates must use an explicit epoch/convention.
- A single reference view cannot validate seasonal motion; use a second date at the same hour.
- Recipe and catalog presenter/UI responsibilities must remain separated, and existing user files must not be deleted.

### Sidereal motion investigation and replacement

- Decompiled `Stars::Update` at OG `0x140658fd0` uses normalized axis `[-0.09,0.35,1]`, altitude about 70°, rather than Fenway's celestial pole at 42.34553°. It computes `time = GetDaysPassed() + hour/24`; capture values prove `GetDaysPassed()` already includes the same fractional hour, so vanilla rotates at twice the daily rate.
- Initial Stellarium exports were invalid for exact-time fitting: `core.getObjectInfo` returns cached alt/az until a frame advances. A single-process probe with `core.wait(1)` after every `setDate` produced changing positions and explicit matching local/UTC/JD values. Independent GMST arithmetic agreed with the live values. All earlier no-wait exports and alignment residuals are superseded.
- With live references, a fixed catalog fit at 02:35 is **0.0121418° RMS / 0.0303529° maximum** over 31 stars. Negative sidereal rotation around `[0,cos(42.34553°),sin(42.34553°)]` predicts four independent live-probe stars at 02:44 with **0.0117836° RMS / 0.0160556° maximum**; the opposite direction fails at 3.24° RMS.
- `RealSky.bin` restores original HYG handedness and uses absolute-phase rotation **X=18.103867348878214°, Y=313.4615345474359°, Z=245.0877661161458°**. Canonical/deployed SHA-256: `70e8e485012b2b539098838c52233d4483ebcce8d94c525d425f6f3af45e0c81`.
- `Core/Rendering/SiderealSky` implements axis-angle, absolute sidereal time, and previous-calendar-time estimation. `Infrastructure/F4SE/SiderealSkyAdapter` replaces only Starry Skies' current/previous transforms at Composition, preserving translations/scales and the raw engine reader. Previous calendar time uses half the vanilla angular delta to remove its 2× time-of-day factor. Full suite: **34/34 PASS in 11.87 s**. Built/deployed DLL SHA-256 `e0ee85a405bf199a085ca3c9543a31f7160e3a053bb3dd84974ae38b6345c040`. OG visual/motion validation is next.

### Sidereal runtime transpose correction

- The first OG sidereal capture at 02:15:04 used the new catalog/DLL and looked correct to the user at accelerated time, but live-reference comparison produced **52.52° RMS**. The adapter had stored the world matrix directly even though the renderer computes `rows^T * direction`; this applied the inverse rotation.
- `SiderealSkyAdapter` now stores the transpose for current and previous matrices. Applying that correction to the captured `rotatedDirection` values yields **0.102° RMS** against the live 32-star reference. Full suite: **34/34 PASS in 10.00 s**. Built/deployed DLL SHA-256 `b7a9791ab9019ee3201e2a2236ace6bf1ca76612fd3331863e56aafc4aef3718`. Fresh OG verification and a second time-separated capture remain required.

### Final OG absolute and time-separated verification

- Preserved capture A at 02:18:05.418 and B at 03:18:45.492, 60.6665 game-minutes apart. Live Stellarium references were generated with a frame wait at each timestamp.
- Absolute world-space alignment: A **0.0151372° RMS / 0.0531069° maximum** over 30 stars; B **0.0147636° RMS / 0.0533561° maximum** over 32 stars.
- Across 26 common stars, measured rotation is **15.2081502°** versus expected **15.2081508°**. Measured axis is the negative Fenway pole to float precision; fit residual is **0.00000296° RMS**. This validates the actual OG rotation axis and sidereal rate independently of camera direction. OG alignment/motion work is complete. Next major chunk: AE/G9.
