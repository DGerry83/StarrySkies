# HANDOFF — Starry Skies

## Current state (2026-12-26)

- Fallout 4 mod repository on `master`, routed through FlyByWire V3. Design, ProjectBootstrap, and implementation milestones G1–G6 are complete. RealSky renders 109,400 catalog stars in OG with skyline depth, motion vectors, no vanilla double-draw, and confirmed silent vanilla fallback when the catalog is renamed.
- G7 implementation is built and staged for OG runtime verification: C22 Game/Custom/Off bloom, C23 optional DMUI raw C ABI host bridge, C24 rendering presenter/page, and a background settings save worker.
- DMUI registers one Rendering page at F4SE `PostPostLoad`. Controls cover exposure, Angular/Legacy PSF sigma, bloom ownership/pipeline/threshold/intensity, extinction, dimming, UI scale preference, detailed diagnostics, and Reset to Defaults. Valid edits publish immediately; settings persist to `Documents/My Games/Fallout4/F4SE/StarrySkies/settings.json` after 500 ms.
- Custom/Off suppress the vanilla type-5 sphere only with valid catalog/frame state and render after bloom extraction at the OG downsample-shader vtable RVA `0x308df98`. Custom uses private HDR/bloom targets and Classic or Soft output; Off draws into the borrowed scene target. The original downsample always runs.
- Standard MSVC build and all **24 CTest targets pass in 4.78 s**. C23/C24 focused suites passed 36 cases and 1,910 checks; translation generation verifies 169 strings. Integration evidence: `.flybywire/active/2026-12-26_NewProject_StarrySkies/INTEGRATION_REPORT_C22_C24.md`.
- Built and deployed DLL SHA-256: `36050b49a046961442c0a961ea9a638d09901d83212865cbebcef5fc8c54c124`. Deployed exports and OG/AE PluginVersionData pass `tools/verify_plugin.py`.
- MO2 development deployment is refreshed at `dist/StarrySkies-DEV/F4SE/Plugins/StarrySkies.dll`, `StarrySkies/Catalogs/RealSky.bin`, and `Interface/Translations/StarrySkies_en.txt`, with no `Data` wrapper.

## Next runtime checkpoint

1. On OG 1.10.163 with Community Shaders off, confirm the Starry Skies Rendering page appears in Dear Modding UI and all controls show the expected values and enabled/disabled states.
2. Change exposure, PSF sizing, extinction, and dimming; confirm immediate visual changes. Restart and confirm persistence in `settings.json`; test Reset to Defaults.
3. Exercise Game, Custom Classic, Custom Soft, and Off. Check for missing stars, doubled stars, double bloom, unexpected game-bloom contribution, or rendering corruption. Obtain a RenderDoc capture for Custom and Off if behavior differs from expectations.
4. Check the F4SE log for `[UI] Dear Modding UI rendering page registered` and post-extraction render/failure messages. Test missing-DMUI behavior separately; only the custom page should be absent.
5. Record results in `docs/PROGRESS_LOG.md` and the G7 runtime evidence artifact before proceeding to G8. AE remains metadata-only until its native renderer mapping is implemented and verified.

## Standing constraints

- Release matrix is OG 1.10.163 and AE 1.11.240 only; NG unsupported. Community Shaders remains off for baseline hardening. CS/upscaler compatibility is a later test regime.
- TheStars is pinned to `1993eafb5f930ba3b36c513d7a7cae8932992e40`; CommonLibF4 AV to `e337150ac993daaa9d089fcddf7a6ce9a6bad42f`; DMUI API to `acabd633c9d3b9c774247c635b6fe2a22f9807ea`, ABI 2.2.
- Strict Core ← Application ← Infrastructure; `src/Composition.cpp` is the only production concrete-infrastructure construction site. UI and callback storage remains alive through process exit because DMUI has no unregister ABI.
- Commit and push every completed chunk to private `DGerry83/StarrySkies`. Remind the user to snapshot deployable milestones into the next `VersionBackup/v<N>`.
- Final catalog/Tycho-2 packaging remains deferred until just before Nexus release. Early performance measurements are informational.
