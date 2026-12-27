# Starry Skies

Starry Skies replaces Fallout 4's textured star dome with real-time catalog-driven Gaussian splats. Version 0.1.0 renders the 109,400-star RealSky catalog with engine sky rotation/fade, linear HDR color, skyline depth occlusion, motion vectors, and the existing game bloom chain.

## Runtime support and requirements

- Verified MVP runtime: Fallout 4 **1.10.163 (OG)**.
- AE 1.11.240 has loader metadata only; its renderer mapping and in-game behavior are not verified in 0.1.0.
- NG and MS Store/Game Pass are unsupported.
- Matching F4SE and Address Library are required.
- Dear Modding UI is optional and is not used by the basic renderer.
- Community Shaders is not a dependency. The verified baseline uses it disabled; CS-on and FSR/DLSS behavior have not been evaluated.

## Install

Install `StarrySkies-0.1.0-win-x64.zip` with MO2, or extract its `Data/` directory into the Fallout 4 directory. Do not extract an additional `Data/` wrapper around the package contents.

Required files include:

- `Data/F4SE/Plugins/StarrySkies.dll`
- `Data/StarrySkies/Catalogs/RealSky.bin`
- `Data/StarrySkies/Config/` schemas
- `Data/Interface/Translations/StarrySkies_en.txt`
- `README.md`, `CHANGELOG.md`, `LICENSE`, `DATA_LICENSE.txt`, and `THIRD_PARTY_NOTICES.md`

For development, `dist/StarrySkies-DEV/` is an MO2 mod root with no `Data/` subfolder. Symlink that directory into the MO2 mods directory so rebuilt artifacts populate the load order immediately.

## Default behavior

RealSky loads automatically on the first eligible outdoor star pass. Defaults are 3.0 EV exposure, 0.5-pixel Gaussian sigma in Legacy mode, and Game bloom. Internal TheStars bloom, ACES, and sRGB conversion are disabled; the game owns downstream tonemapping and output conversion.

The vanilla sphere draw is suppressed only after a successful catalog render. Valid empty catalogs intentionally render no stars. Missing/invalid catalogs, unsupported runtimes, invalid frames/targets, wrong-thread execution, and renderer/device failures use vanilla stars. No save-game data is modified.

Runtime events appear in `Documents/My Games/Fallout4/F4SE/StarrySkies.log`. Structured renderer/catalog metrics appear in `Documents/My Games/Fallout4/F4SE/StarrySkies/StarrySkiesDiagnostics.log`, with publication limited to one record per second. GPU timing and visible-star counts are marked `not measured` when no valid measurement exists.

The optional Dear Modding UI rendering page exposes exposure, Angular/Legacy PSF sizing, a bloom-quality selector, and Reset to Defaults. Valid edits apply immediately and persist to `Documents/My Games/Fallout4/F4SE/StarrySkies/settings.json` after a 500 ms debounce. **Original** uses the existing Game bloom path. **Smooth 1/4 res** and **Smooth 1/2 res** use a 13-tap downsample / 3×3 tent-upsample mip pyramid with normalized level weights, then retain the original composite and tonemapping. Legacy Custom/Off settings migrate back to Original automatically.

The current development build also includes Catalogs and Generator pages with all 21 generation fields, background deterministic generation, automatic preview/revert, a focused preview overlay, and user/game catalog browsing. **New** starts an empty, unprotected Procedural Sky. Catalog Save/Save As operations live only in Catalogs. Save As opens a filename dialog, then an overwrite confirmation, and always writes a `.bin` catalog and `<stem>.recipe.json` sidecar under `Documents/My Games/Fallout4/F4SE/StarrySkies/Catalogs` regardless of the folder being browsed. These workflows are ready for OG runtime verification. AE renderer verification remains deferred.

## Build

Requirements:

- CMake 4.3 or newer
- Visual Studio 18 2026 with MSVC
- Python 3.11 or newer
- Windows SDK `fxc.exe`
- `C:/vcpkg`
- Internet access for pinned CommonLibF4, TheStars, and vcpkg dependencies during first configure

Configure and build:

```bash
cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release
```

If CMake is not on PATH, use:

```text
C:/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe
```

The build writes `build/windows-msvc-release/bin/RelWithDebInfo/StarrySkies.dll`, compiles embedded shaders, and verifies exports and OG/AE `PluginVersionData`. Run all 31 tests and the independent verifier with:

```bash
ctest --test-dir build/windows-msvc-release -C RelWithDebInfo --output-on-failure
python tools/verify_plugin.py --dll build/windows-msvc-release/bin/RelWithDebInfo/StarrySkies.dll --readobj "C:/Program Files/LLVM/bin/llvm-readobj.exe"
```

Generate and validate the 169-string English translation asset with:

```bash
python tools/generate_translations.py
```

Corresponding source: <https://github.com/DGerry83/StarrySkies>. Dependency pins are recorded in `THIRD_PARTY_NOTICES.md`.

## License and data

Starry Skies is GPL-3.0. See `LICENSE` and `THIRD_PARTY_NOTICES.md`. TheStars code is MIT. HYG catalog data is CC BY-SA 4.0; see `DATA_LICENSE.txt`. Expanded Tycho-2 catalog packaging is deferred and is not included in 0.1.0.
