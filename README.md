# Starry Skies

Starry Skies replaces Fallout 4's textured star dome with real-time catalog-driven Gaussian splats. The unpublished **1.1.0 development version** renders HYG and HYG + Tycho-2 star catalogs with corrected Gregorian calendar/sidereal rotation and motion, linear HDR color, skyline depth occlusion, motion vectors, Original or Smooth bloom, optional Dear Modding UI pages, and optional Community Shaders post-upscale composition.

## Runtime support and requirements

- Verified runtimes: Fallout 4 **1.10.163 (OG)** and **1.11.240 (AE)**.
- NG and MS Store/Game Pass are unsupported.
- Matching **F4SE** and **Address Library** are required for your runtime.
- **Dear Modding UI** (minimum host version **0.2.5**) provides the optional Rendering, Catalogs, and Generator pages via its raw C ABI. It is optional for basic rendering and is not linked or redistributed by Starry Skies.
- **Community Shaders** is not a dependency. Normal Community Shaders rendering and frame generation have been tested working on both OG and AE.

### Community Shaders and upscaling

Community Shaders remains optional. Rendering without Community Shaders preserves the normal Starry Skies path, and upscaling-off behavior is unchanged.

**The full crisp post-upscale star and cloud-transmittance fix is not available with the current public Community Shaders Nexus release.** It requires a future Community Shaders release containing the celestial-composition interop that is being prepared for owner review. Starry Skies 1.1.0 detects that support dynamically; with an older Community Shaders build it keeps stars in the original pre-upscale path instead.

Starry Skies 1.1.0 will remain unpublished until the Community Shaders PR is merged and the corresponding update is released on Nexus. The OG post-upscale path has passed FSR runtime and visual testing with upscaling on and off; AE continues to use the existing immediate path pending its separate native mapping.

## Install

The current published package is `StarrySkies-1.0.1-win-x64.zip`. It contains exactly one top-level `StarrySkies/` folder, with `F4SE/`, `StarrySkies/`, `Interface/`, documentation, and license notices inside it. **No 1.1.0 release archive is published while the required Community Shaders update is pending.**

- **MO2:** Install `StarrySkies-1.0.1-win-x64.zip` directly in Mod Organizer 2 and enable the mod. The single `StarrySkies/` folder is the mod root expected by MO2.
- **Manual:** Copy the contents of the archive's `StarrySkies/` directory into the Fallout 4 `Data/` directory (merge into, do not replace, the existing `Data/` folder). Keep `README.md`, `CHANGELOG.md`, `LICENSE`, `DATA_LICENSE.txt`, and `THIRD_PARTY_NOTICES.md` for reference.

Install F4SE and Address Library separately for your exact game version. Install Dear Modding UI 0.2.5 or newer separately if you want the settings, catalog, and generator UI.

Main payload files inside the top-level `StarrySkies/` folder:

- `F4SE/Plugins/StarrySkies.dll`
- `StarrySkies/Catalogs/RealSky.bin` (109,400 stars)
- `StarrySkies/Catalogs/hyg_v42_tycho2_250k.bin` (250,000 stars, default)
- `StarrySkies/Catalogs/hyg_v42_tycho2_400k.bin` (400,000 stars)
- `StarrySkies/Config/` schemas and defaults
- `Interface/Translations/StarrySkies_en.txt`

The archive also includes dependency license notices (`licenses/`) and the upstream HYG and Tycho-2 data notices.

For development, `dist/StarrySkies-DEV/` is an MO2 mod root with no `Data/` subfolder. Symlink that directory into the MO2 mods directory so rebuilt artifacts populate the load order immediately.

## Features and default behavior

### Fresh defaults

On a fresh install with no existing settings file:

- Default catalog: `hyg_v42_tycho2_250k.bin` (250,000 stars). Built-ins also include RealSky (`RealSky.bin`, 109,400 stars) and expanded `hyg_v42_tycho2_400k.bin` (400,000 stars).
- Exposure: **5.0 EV**.
- Star sizing: **Legacy** mode with Gaussian sigma **0.5 px** (Angular sizing is also available).
- Bloom: **Smooth** (quarter resolution).

Existing saved settings take precedence over fresh defaults. **Reset to Defaults** resets rendering settings while preserving the selected catalog.

### Rendering, sky motion, and fallback

Stars are drawn as catalog-driven Gaussian splats in one instanced MRT draw with linear HDR color, skyline depth testing (depth writes disabled), and alpha-weighted motion vectors. Internal TheStars bloom, ACES, and sRGB conversion are disabled; the game owns downstream tonemapping and output conversion.

Sky orientation and motion use the game's calendar (`Calendar` year/month/day/hour with Gregorian leap-year handling) and sidereal rotation (period `0.997269566` days around the celestial pole), replacing only Starry Skies' own sky transform so star positions and time-lapse motion match the real sky. Previous-frame time advances by the corresponding sidereal delta so motion vectors stay consistent.

Original and Smooth bloom options are exposed on the Rendering page:

- **Original** uses the unmodified game bloom path.
- **Smooth** reads actual BrightPass output at quarter resolution and runs a 13-tap downsample (four bilinear taps for 1:1 input) / 3×3 tent-upsample pyramid with normalized geometric level weights, compositing back into the original bloom chain before Blur15 so the original horizontal blur and composite run unchanged.

The vanilla sphere draw is suppressed only after a successful catalog render. Valid empty catalogs intentionally render no stars. Missing/invalid catalogs, unsupported runtimes, invalid frames/targets, wrong-thread execution, and renderer/device failures fall back to vanilla stars. No save-game data is modified.

### Dear Modding UI pages (optional)

With Dear Modding UI 0.2.5+ installed, Starry Skies registers Rendering, Catalogs, and Generator pages directly under Starry Skies, plus a focused Generator preview overlay (`app.open` and `app.togglePreview`):

- **Rendering:** Exposure, Angular/Legacy size mode and sigma, Original/Smooth bloom quality, default-off Diagnostic Logging, Reset to Defaults, and a Capture Alignment Reference diagnostic button. Valid edits apply immediately and persist to `Documents/My Games/Fallout4/F4SE/StarrySkies/settings.json` after a 500 ms debounce; startup settings are applied on the first star frame.
- **Catalogs:** One combined Game/Documents catalog selector with immediate load on selection and duplicate-name disambiguation when needed. Built-in/protected catalogs cannot be overwritten or deleted. **Save As** prompts for a filename and confirms overwrite, then writes only a `.bin` file under `Documents/My Games/Fallout4/F4SE/StarrySkies/Catalogs`. User saves never write recipe sidecars, and existing sidecar files on disk are left untouched.
- **Generator:** Deterministic procedural generation from the pinned TheStars generator using all **21 fields**, running on a background worker with newest-request-wins completion. **New** starts an empty, unprotected Procedural Sky and preserves the previous catalog for **Revert**. Includes Generate/Cancel, automatic preview, a focused preview overlay, and read-only/protection unlock confirmations. User-facing recipe load/save is not part of the UI; generator settings persist internally in `settings.json`.

### Logs

Runtime events appear in `Documents/My Games/Fallout4/F4SE/StarrySkies.log`. Warnings and errors are always recorded. **Diagnostic Logging** is available on the Rendering page and as `diagnostics.logging` in `settings.json`; it defaults to off. When enabled, detailed hook/frame messages and structured renderer/catalog metrics are written, including `Documents/My Games/Fallout4/F4SE/StarrySkies/StarrySkiesDiagnostics.log` at most once per second. GPU timing and visible-star counts are marked `not measured` when no valid measurement exists.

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

The build writes `build/windows-msvc-release/bin/RelWithDebInfo/StarrySkies.dll` and compiles embedded shaders. Run the full standard suite (38 test targets) and the independent plugin verifier (COFF exports and packed OG/AE `PluginVersionData`) with:

```bash
ctest --test-dir build/windows-msvc-release -C RelWithDebInfo --output-on-failure
python tools/verify_plugin.py --dll build/windows-msvc-release/bin/RelWithDebInfo/StarrySkies.dll --readobj "C:/Program Files/LLVM/bin/llvm-readobj.exe"
```

Generate and validate the 171-string English translation asset with:

```bash
python tools/generate_translations.py
```

## License and data

Starry Skies source code is licensed under **GPL-3.0**; corresponding source is available at <https://github.com/DGerry83/StarrySkies>. See `LICENSE` and `THIRD_PARTY_NOTICES.md` (dependency MIT/GPL notices and pins are included in the release archive and source tree).

TheStars code is **MIT** (`licenses/TheStars-MIT.txt`). Dear Modding UI API headers/notices are **GPL-3.0**; the DMUI host itself is optional and not redistributed.

Catalog data licenses are detailed in `DATA_LICENSE.txt`:

- **RealSky (`RealSky.bin`, 109,400 stars):** Derived from the HYG Database (`hyg_v42.csv`), licensed **CC BY-SA 4.0**. Copyright Astronexus (HYG Database); source <https://github.com/astronexus/HYG-Database>. HYG includes data associated with the **ESA Hipparcos** mission; credit goes to Astronexus and ESA/Hipparcos.
- **Expanded 250k and 400k catalogs (`hyg_v42_tycho2_250k.bin`, `hyg_v42_tycho2_400k.bin`):** Combine HYG v42 (**CC BY-SA 4.0**, Astronexus attribution and ShareAlike obligations apply to HYG-derived rows) with non-Hipparcos **Tycho-2** rows (**CC BY-NC 3.0 IGO**, including an explicit **NonCommercial** restriction on Tycho-2-derived rows and the combined expanded catalogs). These expanded catalogs are **not** CC BY-SA 4.0-only and must comply with both licenses.
  - Tycho-2 source: CDS VizieR catalogue **I/259/tyc2**, <https://cdsarc.cds.unistra.fr/viz-bin/cat/I/259>
  - Citation: **Hog et al., 2000** — references `2000A&A...355L..27H` and `2000A&A...357..367H`
  - License text: <https://creativecommons.org/licenses/by-nc/3.0/igo/>

Upstream verbatim data notices (`hyg_v42_tycho2_NOTICE.txt` and `Tycho2_ReadMe.txt`) and dependency license notices are included with the distribution.
