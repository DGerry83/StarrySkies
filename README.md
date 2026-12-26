# Starry Skies

Starry Skies is a Fallout 4 mod that replaces the vanilla textured star dome with real-time catalog-driven Gaussian splats. Later milestones add optional Dear Modding UI rendering controls and deterministic in-game catalog authoring.

The approved design is in `.flybywire/active/2026-12-26_DesignSpec_StarrySkies/DESIGN_SPEC.md`. Agent onboarding is in `AGENTS.md`.

## Current State

The repository contains the verified native skeleton and G2 Core implementation. G1 build/loader/runtime checks and all six Core CTest targets pass. Catalog rendering, engine hooks, DMUI pages, and the generator are implemented through the gated milestones in `.flybywire/active/2026-12-26_NewProject_StarrySkies/IMPLEMENTATION_PLAN.md`.

Run the Core suite with `ctest --test-dir build/windows-msvc-release -C RelWithDebInfo --output-on-failure`.

## Runtime Support

- OG Fallout 4 1.10.163
- AE Fallout 4 1.11.240
- NG and MS Store/Game Pass are unsupported

Runtime requirements are matching F4SE and Address Library. Dear Modding UI is optional. Community Shaders is not required; baseline development and testing use it disabled.

## Build

Requirements:

- CMake 4.3 or newer
- Visual Studio 18 2026 with MSVC
- Python 3.11 or newer
- `C:/vcpkg`
- Internet access for the pinned CommonLibF4 and vcpkg dependencies during first configure

Configure and build:

```bash
cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release
```

When CMake is not on PATH, invoke:

```text
C:/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe
```

The build writes `build/windows-msvc-release/bin/RelWithDebInfo/StarrySkies.dll` and automatically verifies exports and OG/AE `PluginVersionData`. Run the verifier independently with:

```bash
python tools/verify_plugin.py --dll build/windows-msvc-release/bin/RelWithDebInfo/StarrySkies.dll --readobj "C:/Program Files/LLVM/bin/llvm-readobj.exe"
```

No runtime/plugin-load verification is implied by a successful build.

## MO2 Development Install

`dist/StarrySkies-DEV/` is an MO2 mod root. Symlink that folder into the MO2 mods directory so rebuilt DLLs at `F4SE/Plugins/StarrySkies.dll` populate the load order immediately. The staged DLL is hash-verified against the build output.

## Repository Layout

- `src/Core/`: catalog, rendering, generation, and state rules
- `src/Application/`: use cases, presenters, and interfaces
- `src/Infrastructure/`: F4SE, D3D11, DMUI, persistence, and logging
- `tests/`: layer-mirrored tests, added with their milestones
- `assets/`: catalogs, schemas, translations, static data/templates
- `shaders/`: HLSL sources
- `docs/`: project handoff, progress, and plans
- `.flybywire/`: design and workflow artifacts

## License and Data

Starry Skies is GPL-3.0. See `LICENSE`, `THIRD_PARTY_NOTICES.md`, and `DATA_LICENSE.txt`. TheStars code is MIT. HYG data is CC BY-SA 4.0; optional expanded catalog data also carries Tycho-2 CC BY-NC 3.0 IGO terms. Expanded catalog packaging will be decided before Nexus release.
