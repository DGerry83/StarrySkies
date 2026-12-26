# Starry Skies — Phase 2 Dependency and Integration Research

Date: 2026-12-26

## Dear Modding UI

Public state inspected read-only on 2026-12-26:

- Host: `Dear-Modding-FO4/DearModdingUI`, main `d4a6962777432d8877266997a10bb003de704a91` (`v0.2.6-dev.29`); latest stable tag observed: `v0.2.5` at `c8796ef90b8c972ae4a73f77113c9ab1cb7197d2`.
- API: `Dear-Modding-FO4/DearModdingUI-API`, main `acabd633c9d3b9c774247c635b6fe2a22f9807ea`, ABI **2.2**, GPL-3.0.
- The separate `abi3` branches are older/different and are not served by public main. Target main ABI 2.x, with minor negotiation down to 0 as supported by the client contract.
- Client discovery uses `GetModuleHandleW(L"DearModdingUI.dll")` and `GetProcAddress(..., "DMUI_GetAPI")`; no host-DLL link or Dear ImGui compilation is required.
- Registration belongs at F4SE `PostPostLoad`. Categories/pages must be registered before host registration closes. `onHostReady` reports actual backend readiness.
- Drawing callbacks run on the render thread. The renderer must remain independent of DMUI availability and ABI mismatch.
- ABI 2.2 supplies sliders, numeric input, toggles, combos, text input, tables, custom draw lists, images, progress bars, dialogs, and notifications.
- DMUI has no file-picker dialog. `CONFIRM` and `TEXT_ENTRY` are the built-in dialog kinds. Starry Skies needs an in-DMUI directory browser or its own OS-dialog adapter; presentation choice is deferred to the UI phase.
- Background generation, cancellation, progress state, recipes, preview production, and all catalog logic remain Starry Skies responsibilities.

Local precedent `FO4_TrueAim/vendor/dearmoddingui-api/` pins the same API commit and its provenance hashes were independently verified by the research subagent.

## CommonLibF4 AV and loader metadata

Local pin: `e337150ac993daaa9d089fcddf7a6ce9a6bad42f` in `C:/Users/Matt/source/repos/FO4ModdingDocs&Resources/02-F4SE-Plugin-Development/02-CommonLibF4/CommonLibF4-LucaDotGit-AV`.

- MIT license; CMake 4.3+, C++23, MSVC or clang-cl, vcpkg with fmt/spdlog.
- Explicitly set `COMMONLIB_RUNTIME_NG=OFF`; OG and AE remain enabled. VR is off.
- Runtime requirements: matching F4SE and Address Library database. Missing IDs can terminate at this AV pin, so gate unsupported runtime lookups before resolution.
- Standard exports are Query + Load + Version. Preload is unnecessary for the selected lifecycle.
- The upstream `res/XsePluginInfo.cpp.in` cannot be used unchanged for this matrix:
  - OG-only configurations can omit Version even though AV resolves it internally.
  - Its Query body rejects AE when OG and AE are both enabled.
  - NG-off/AE-on can generate a leading comma in `CompatibleVersions`.
  - This pin only defines `RUNTIME_LATEST_AE` as 1.11.191; AE 1.11.240 must be explicit.
- Starry Skies therefore needs project-owned metadata with Query + Load + Version and explicit OG 1.10.163 / AE 1.11.240 compatibility, followed by COFF-export and VersionData inspection.

## TheStars integration

From `TheStars/docs/INTEGRATION.md` at the researched source snapshot:

- Use source-tree `add_subdirectory` to access `TheStars::Infrastructure`, including STRC and JSON repositories. Installed packages do not export that target or its headers.
- Core has no third-party dependencies; D3D11 links Core, `d3d11`, and `dxgi`. Infrastructure privately uses nlohmann/json.
- The renderer requires the caller's immediate context and an owner thread. Deferred contexts are rejected and public renderer methods are not concurrently callable.
- `Render` restores captured caller D3D11 state on success and failure, but Starry Skies must verify its additional second-target/motion-vector and engine-hook state requirements.
- `ToneMapping::Off` plus `OutputTransform::Linear` is the supported consumer path for an engine that already tonemaps/encodes HDR.
- Catalog loading/validation can happen away from the renderer, but `SetCatalog`, `ResizeTarget`, `Render`, statistics, destruction, and other renderer methods belong to the immediate-context owner thread.
- Device removal is latched and caller recreation is required. Starry Skies will disable itself and restore vanilla rendering rather than create a second device.

## Compatibility boundary

- F4SE and Address Library are required for the native plugin.
- DMUI is optional; missing/incompatible DMUI disables only custom UI.
- Community Shaders is **not a dependency**. It is an optional compatibility/interoperability target after the CS-off renderer is hardened.
- FSR/DLSS status is documented for users; upscaler fixes are not a release-blocking requirement.
- Runtime catalog downloads are outside the architecture. Any optional catalog package/link decision is deferred until just before Nexus release.
