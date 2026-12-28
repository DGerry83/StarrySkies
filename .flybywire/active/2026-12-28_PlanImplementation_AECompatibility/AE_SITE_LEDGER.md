# AE 1.11.240 Native Site Ledger

## Status meanings

`unresolved` → `static-verified` → `implemented` → `build-passed` → `plugin-load-passed` → `in-game-passed`. OG behavior remains the verified baseline; no AE row advances from metadata alone.

| Site | OG evidence | AE state | Required verification |
|---|---|---|---|
| Runtime gate | `RuntimeFamily::AE` recognized; `CanInstallOgType5Hook` rejects it | unresolved | Replace OG-only gate with explicit OG/AE hook support after mappings exist; keep NG/other versions rejected |
| Type-5 render-dispatch entry | RVA `0x287ede0`, continuation `0x287edef`, 15 bytes `40 53 41 56 48 83 EC 58 48 8B 59 18 4C 8B F1` | unresolved | AE owner identity, entry/continuation bytes, instruction boundaries, pass argument shape, thread |
| `BSSkyShaderProperty` vtable | RVA `0x30991e8` | unresolved | AE table identity and property eligibility |
| Renderer shadow-state global | `CreateVariantId(33539,2704428,2704428)`; embedded context prefix `0x1B70`; projection at `0x22D0` | unresolved | AE ID/address, context layout, unjittered current/previous VP, camera basis, viewport |
| Renderer target layouts | `RendererData`, `RenderTargetManager`, target view offsets validated in OG | unresolved | Verify AV AE declarations and actual AE target ownership; scene logical `1`, motion `32`, depth `1` |
| Pass/property/geometry layouts | pass `0x08/0x10/0x18/0x48`; sky type `0xA8`; fade `0x70`; world/previous `0x70/0xC0` | unresolved | Verify AE structure layouts and type-5/fade values |
| Smooth-bloom logical targets | BrightPass `0x44`, blur `0x45`; original Blur15/composite preserved | unresolved | Verify AE target IDs/formats and Smooth output visually/capture |
| Loader metadata | Query + Load + Version, OG `1.10.163` and AE `1.11.240` | build-passed | Remote plugin load and Address Library logs; no feature claim from load alone |

## Deployment evidence required

- Zip the install-root package through NV-Remote to `C:\AgentStaging`.
- Back up the remote AE installation, extract, compare DLL/catalog hashes, and record package hash.
- Verify plugin load, save/load, RealSky rendering, EV/PSF, catalog selection/generator, Original and Smooth bloom, sidereal motion, fallback, and RenderDoc star-draw state.
- Keep Community Shaders off for the AE baseline. Record CS/upscaler status separately rather than claiming compatibility.
