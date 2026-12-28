# AE/G9 Investigation

## Date: 2026-12-28
## Status: AE runtime verification nearly complete; seasonal calendar fix awaiting capture
## Type: PlanImplementation

### Current findings

- The AV DLL already advertises only OG 1.10.163 and AE 1.11.240 and passes Query/Load/Version metadata inspection. No AE feature is considered verified from that evidence.
- The OG-only runtime gate deliberately rejects AE until native mappings are established.
- Required AE surface is inventoried in `AE_SITE_LEDGER.md`: type-5 entry/continuation and vtable, renderer shadow-state/global layout, pass/property/geometry layouts, render-target layouts and logical IDs, and Smooth-bloom targets.
- NV-Remote workflow is reviewed: package an install-root ZIP, transfer through `C:\AgentStaging`, back up the remote install, extract remotely, verify hashes, and pull logs/captures. Local commands use `pwsh -File`; remote script blocks target PowerShell 5.1 and credentials come from `NVREMOTE_AGENT_PW`.

### Access

- AE 1.11.240 is the active Ghidra program; call `get_program_info` before further native analysis and stop before switching to OG.
- Remote scripts read `NVREMOTE_AGENT_PW` from the process or persisted user/machine environment. The deployment was supplied from the existing NV-Remote profile without recording the credential in this repository.

### Static AE verification and implementation

- AE program identity verified before Ghidra operations: `Fallout4.exe`, image base `0x140000000`, SHA-256 `fdcef37ac1230af6d0b0050eb2142b139ef3a867b37b9211fb6edfcc646072f8`.
- Rejected a false geometry-byte match at `0x1402bdb62`: it was list cleanup, not render dispatch. The actual dispatch is RVA `0x221f080`, continuation `0x221f08f`, with exact 15-byte entry and the same linked checks and `+0x158` geometry-type switch as OG. Direct callers at `0x1421f4366`, `0x1421f7805`, `0x1422200b5`, `0x142220156`, and `0x1422201c7` establish dispatch between shader virtual `+0x38` and `+0x40`.
- `BSSkyShaderProperty` constructor at `0x14221c600` installs vtable RVA `0x2916440`; `GetRenderPasses` at `0x14221c300` confirms property `+0xA8` type 5 → technique 3.
- Remote Address Library `version-1-11-240-0.bin` maps global context ID `2704428` to RVA `0x38E1398`, renderer data `2704429` to `0x38E13A0`, and target manager `2666735` to `0x2F4D750`. AV declarations preserve embedded context `0x1B70`, shadow camera data `0x6D0`, projection `0x90`, and target maps.
- Implemented AE-specific entry bytes/RVAs and a shared OG/AE runtime gate while keeping `CanInstallOgType5Hook` semantics unchanged. Full standard suite passes **34/34 in 9.43 s**, including exact AE install/trampoline/protection/shutdown. An initial test-only failure was traced to the mock accepting only the OG address and corrected by making the test seam runtime-aware.

### Remote environment and deployment

- Remote confirmed AE `1.11.240.0` at `C:\Program Files (x86)\Steam\steamapps\common\Fallout 4\Fallout4.exe`, MO2 at `C:\Modding\MO2`, Address Library, F4SE, and DMUI. Community Shaders was not present in the mod list.
- Packaged `dist/StarrySkies-DEV` as `StarrySkies-AE-dev.zip` (23,584,832 bytes), SHA-256 `c1e6b9b0b5c35dc0220634b67cfb1fd7d19ef591ead092bd1d64c0b4883e13aa`, and installed it to `C:\Modding\MO2\mods\StarrySkies-DEV` through AgentStaging. Remote reports 19 files and matching hashes for the DLL and all catalogs.
- Built/deployed DLL SHA-256 `48110cdc6fb0045b47676f267f4bdf74ec4bc8ca5c66cd2d13ac0441d28459a9`; exports and OG/AE metadata pass. RealSky SHA-256 `70e8e485012b2b539098838c52233d4483ebcce8d94c525d425f6f3af45e0c81`; 250k/400k staged hashes also match.
- Next: enable the MO2 mod, inspect plugin load, and perform the in-game AE rendering checklist.

### AE runtime failure resolution and working feature set

- First AE run installed the hook and found the type-5 pass but returned `valid=false`. Scene/motion/depth map corrections were isolated through one-time diagnostics: color IDs `0xDF4`, depth IDs `0xF88`. The AV shared layout did not match the actual AE target maps; documented alternatives were validated against physical views rather than accepted blindly.
- After those corrections, RealSky and generator/catalog workflows rendered. Smooth bloom then required its own mappings: AE Blur15 vtable `0x29055C0` from remote Address Library and the shared `GetEngineRenderTarget` color map at `0xDF4`. Original and Smooth now both work, as do 250k and 400k catalogs and settings load/modify. No RDC was needed for these fixes.
- Latest log shows one initial catalog-load retry (`render failed code=1`) followed by successful 109,400-instance rendering. No persistent bloom or generator errors remain.
- Remaining targeted AE checks: missing-catalog fallback/restoration, sidereal motion over time, save/reload, and interior/weather scheduling/fade. RDC is optional unless these reveal an issue.

### Runtime verification and calendar correction

- User passed save/reload and interior/exterior/weather transitions. A/B captures separated by 72.1864 game-minutes measured **18.0960157°**, expected **18.0960150°**, around the negative Fenway pole with **0.00000274° RMS** residual across 15 common stars. Absolute alignment still has **0.26543° / 0.27137° RMS** residuals and is not masked through metadata changes.
- `set gameday` did not alter `GetDaysPassed()`, so the sky remained fixed. Replaced that time source with calendar year/month/day/hour relative to 287-10-23, using 365-day years. Corrected test expectations to exact double-precision hour arithmetic rather than the old engine's single-precision `daysPassed` values. Full suite **34/34 PASS in 10.26 s**.
- Recorded the actual eligible render thread to fix settings publication when dispatch and star rendering use different threads. Added remote alignment/settings pull helpers. Local and remote AE DLL SHA-256 `901e399c53794fe7bd141e3244c49805a60520bfe9030e7e40814767fe11f2ee`; remote 19-file install and catalog hashes match. Next: seasonal capture and missing-catalog fallback/restoration.
