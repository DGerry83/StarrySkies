# AE 1.11.240 Native Site Ledger

## Status meanings

`unresolved` → `static-verified` → `implemented` → `build-passed` → `plugin-load-passed` → `in-game-passed`. OG behavior remains the verified baseline; no AE row advances from metadata alone.

| Site | OG evidence | AE evidence/state | Remaining verification |
|---|---|---|---|
| Runtime gate | `CanInstallOgType5Hook` permits only OG | **build-passed**: `CanInstallType5Hook` permits exact OG/AE only; NG/other versions remain rejected | Remote loader/runtime-family log |
| Type-5 render-dispatch entry | RVA `0x287ede0` → `0x287edef`, 15 bytes | **build-passed**: RVA `0x221f080` → `0x221f08f`, exact 15 bytes `40 53 55 48 83 EC 58 48 8B 59 18 48 8B E9 48`; setup/cleanup callers and five direct-call sites confirmed; trampoline/shutdown regression passes | Runtime pass eligibility, original call behavior, no double-draw |
| `BSSkyShaderProperty` vtable | RVA `0x30991e8` | **build-passed**: RVA `0x2916440`; constructor at `0x14221c600` installs it and initializes default type 8/fade/texture fields | Runtime property identity |
| Pass selection | Type `5` selects technique `3`; property type `0xA8` | **static-verified**: `GetRenderPasses` at `0x14221c300` preserves the same type/technique mapping | Runtime type-5 eligibility |
| Renderer shadow-state global | `CreateVariantId(33539,2704428,2704428)`; embedded context prefix `0x1B70`; projection `0x22D0` | **build-passed**: remote AE Address Library maps ID `2704428` to RVA `0x38E1398`; AV `BSGraphics::Context` and `RendererShadowState` retain `0x1B70` and `0x6D0/0x90` layouts | In-game camera matrices/basis/viewport and motion vectors |
| Renderer target layouts | AV target declarations and OG slot maps validated | **build-passed**: remote IDs renderer data `2704429` RVA `0x38E13A0`, target manager `2666735` RVA `0x2F4D750`; scene `1`, motion `32`, depth `1` retained | Actual bound RTV/DSV formats/ownership |
| Pass/property/geometry layouts | pass `0x08/0x10/0x18/0x48`; sky type `0xA8`; fade `0x70`; world/previous `0x70/0xC0` | **static-verified** through dispatch, pass selection, and AV property declarations | Runtime fade and current/previous transform behavior |
| Smooth-bloom logical targets | BrightPass `0x44`, blur `0x45` | **implemented/build-passed** through shared logical-target code | AE Original/Smooth visual and RenderDoc evidence |
| Loader metadata | Query + Load + Version, OG `1.10.163` and AE `1.11.240` | **build-passed** exports and packed metadata | Remote plugin load and Address Library logs |

## Deployment evidence

- Full standard suite: **34/34 PASS in 9.43 s**, including exact AE install, trampoline, protection, and shutdown checks.
- AE DLL SHA-256: `48110cdc6fb0045b47676f267f4bdf74ec4bc8ca5c66cd2d13ac0441d28459a9`.
- ZIP SHA-256: `c1e6b9b0b5c35dc0220634b67cfb1fd7d19ef591ead092bd1d64c0b4883e13aa`.
- Remote install: `C:\Modding\MO2\mods\StarrySkies-DEV`, 19 files; remote DLL and all catalog hashes match.
- AE program SHA-256: `fdcef37ac1230af6d0b0050eb2142b139ef3a867b37b9211fb6edfcc646072f8`, image base `0x140000000`.

## Runtime evidence and remaining gates

- **in-game-passed:** plugin load, type-5 eligibility, RealSky rendering, 250k/400k catalogs, catalog generation, settings load/modify, Original and Smooth bloom. RDC was not required for the fixes.
- **build-passed:** AE color map `0xDF4`, depth map `0xF88`, Blur15 vtable `0x29055C0`, and shared `GetEngineRenderTarget` mapping.
- Runtime log shows an initial catalog-load retry followed by successful 109,400-star rendering; no persistent bloom or generator errors.
- **in-game-passed:** save/reload, interior/exterior and weather transitions, and hourly sidereal motion. Captures A/B 72.1864 game-minutes apart measured **18.0960157°** versus expected **18.0960150°**, around the negative Fenway pole with **0.00000274° RMS** residual over 15 stars.
- **in-game-passed:** calendar year/month/day/hour drives direct `gameday` changes; day-23/day-30 captures measured **6.7320774°** versus expected **6.7320773°** around the correct pole. Starting-day continuity against the pre-fix baseline also passes. The eligible pass records the actual render thread for settings publication. Full suite **34/34 PASS in 10.26 s**. Local/remote DLL SHA-256 `901e399c53794fe7bd141e3244c49805a60520bfe9030e7e40814767fe11f2ee`; 19-file install and catalog hashes match.
- **user-tested:** missing-catalog vanilla fallback/restoration.
- **remaining:** a shared near-rigid absolute-alignment residual. AE is **0.22040° / 0.22600° RMS** at day 23/30; matched OG captures are **0.24227° / 0.24178° RMS**. Best-fit corrections are approximately 0.25° on both runtimes, ruling out an AE-specific port defect. Calendar motion passes on both. Do not alter catalog metadata merely to mask this residual. Evidence: `AE_CALENDAR_VERIFICATION.json` and `OG_CALENDAR_VERIFICATION.json`.
- **G9 complete:** the user also passed OG save/reload and interior/exterior/weather transitions, completing the planned OG 1.10.163 / AE 1.11.240 runtime matrix.
- Community Shaders remains off for the AE baseline; CS/upscaler compatibility is not claimed.
