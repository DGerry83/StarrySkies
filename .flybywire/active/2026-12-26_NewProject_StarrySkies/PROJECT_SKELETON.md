# Starry Skies — Project Skeleton

Date: 2026-12-26  
Workflow: ProjectBootstrap Phase 3  
Verification status: **PASS** — Visual Studio 18 2026 MSVC RelWithDebInfo build and post-build export/PluginVersionData verification.

## Created structure

```text
Starry Skies/
├── src/
│   ├── main.cpp
│   ├── Composition.cpp
│   ├── Composition.h
│   ├── AppConfig.h
│   ├── Core/
│   │   ├── README.md
│   │   ├── Catalog/
│   │   ├── Rendering/
│   │   ├── Generation/
│   │   └── State/
│   ├── Application/
│   │   ├── README.md
│   │   ├── Catalog/
│   │   ├── Settings/
│   │   ├── Rendering/
│   │   ├── Generation/
│   │   ├── Presentation/
│   │   ├── Diagnostics/
│   │   └── Persistence/
│   └── Infrastructure/
│       ├── README.md
│       ├── F4SE/
│       ├── Rendering/
│       ├── Catalog/
│       ├── Persistence/
│       ├── Generation/
│       ├── UI/
│       └── Diagnostics/
├── tests/
│   ├── Core.Tests/
│   ├── Application.Tests/
│   └── Infrastructure.Tests/
├── assets/
│   ├── config/
│   ├── data/
│   ├── templates/
│   ├── catalogs/
│   └── translations/
├── shaders/
├── references/
│   └── README.md
├── docs/
│   ├── guides/
│   ├── plans/
│   ├── HANDOFF.md
│   └── PROGRESS_LOG.md
├── tools/
│   └── verify_plugin.py
├── licenses/
├── build/
├── dist/
├── .flybywire/
├── CMakeLists.txt
├── CMakePresets.json
├── vcpkg.json
├── .gitignore
├── LICENSE
├── DATA_LICENSE.txt
├── THIRD_PARTY_NOTICES.md
├── CHANGELOG.md
├── README.md
└── AGENTS.md
```

Empty future-component directories contain `.gitkeep` so the approved structure is preserved in Git. Tests and renderer features are added only with their milestone groups.

## Bootstrap files and responsibilities

| File | Purpose |
|---|---|
| `src/main.cpp` | Project-owned OG/AE Query + Load + Version metadata and F4SE initialization |
| `src/Composition.cpp` | Logs the plugin version after F4SE initialization; sole future concrete composition root |
| `src/Composition.h` | Composition entry declaration |
| `src/AppConfig.h` | Plugin identity, version, and log filename constants |
| `src/Core/README.md` | Core dependency rules and ownership |
| `src/Application/README.md` | Application dependency rules and ownership |
| `src/Infrastructure/README.md` | Infrastructure dependency rules and ownership |
| `CMakeLists.txt` | C++23 native DLL build with pinned CommonLibF4 AV and post-build verification |
| `CMakePresets.json` | Visual Studio 18 2026 MSVC/vcpkg RelWithDebInfo configuration |
| `vcpkg.json` | Root dependency manifest with exact builtin baseline |
| `tools/verify_plugin.py` | COFF export and packed OG/AE PluginVersionData checks |
| `README.md` | Project status, prerequisites, build commands, layout, runtime matrix, licensing |
| `AGENTS.md` | Specialized project layout, constraints, native pins, workflow, and verification commands |
| `LICENSE` | GPL-3.0 project license |
| `THIRD_PARTY_NOTICES.md` | Dependency provenance and notice locations |
| `DATA_LICENSE.txt` | HYG/Tycho-2 data terms |
| `licenses/` | Upstream license and copyright texts |
| `references/README.md` | Read-only external evidence policy |
| `CHANGELOG.md` | Initial skeleton/design change record |

## Dependency pins

- CommonLibF4 AV: `e337150ac993daaa9d089fcddf7a6ce9a6bad42f`
- vcpkg baseline: `e535aaceed8ce77d085ba4895cb6d3eae130722a`
- DMUI API: `acabd633c9d3b9c774247c635b6fe2a22f9807ea` (documented for later integration)
- TheStars: `1993eafb5f930ba3b36c513d7a7cae8932992e40`; pinned Core/STRC sources support G3 repository tests, while its standalone generator is excluded from the default build

## Verification evidence

- Build preset: `windows-msvc-release`, Visual Studio 18 2026, RelWithDebInfo.
- Output: `build/windows-msvc-release/bin/RelWithDebInfo/StarrySkies.dll`.
- SHA-256: `e9b56b410999e839f4ccd97d3e40ef57035c0e0ecd0decdd75bf70d10269db31` (775,680 bytes).
- COFF exports: `F4SEPlugin_Query`, `F4SEPlugin_Load`, `F4SEPlugin_Version`.
- Packed compatible runtimes: 1.10.163 and 1.11.240; address/layout independence bits verified.
- Verifier: `tools/verify_plugin.py`, executed independently and as a post-build step.
- MO2 deployment: `dist/StarrySkies-DEV/F4SE/Plugins/StarrySkies.dll`, with the same SHA-256 as the built DLL (`e9b56b410999e839f4ccd97d3e40ef57035c0e0ecd0decdd75bf70d10269db31`). Symlink `dist/StarrySkies-DEV/` into the MO2 mods directory.
- Runtime verification: OG F4SE log confirms `StarrySkies v0.1.0.0` and `StarrySkies version 0.1.0.0 initialized` on 2026-12-26 at 11:35:17. Milestone G1 is complete.
- G2 verification: all six CTest targets pass, covering 198 catalog checks, 142 rotation checks, 307 settings checks, 68 projection checks, 225 recipe checks, and 21 state PASS lines.
- C08 verification: 102 persistence checks across 12 cases pass, including atomic replacement, fault cleanup, original-byte preservation, canonical roots, and monotonic time.
- G3 verification: standard CMake/CTest passes all 11 targets. Repository/workflow coverage adds 356 STRC checks, 731 settings checks, 2,439 recipe checks, and 201 catalog workflow checks. TheStars is integrated at `1993eafb5f930ba3b36c513d7a7cae8932992e40` for Core/STRC tests; its standalone generator is excluded.
- G4 implementation: C13–C15 add exact runtime gating, OG type-5 pass-through/frame reading, and D3D state capture/restoration. Standard CTest passes all 15 targets, including 575 C14 focused checks and 346 real-WARP C15 checks. Built/staged DLL SHA-256 is `e9b56b410999e839f4ccd97d3e40ef57035c0e0ecd0decdd75bf70d10269db31`. OG runtime log, visual verification, and RenderDoc pipeline verification pass. Milestone G4 is complete.
- C16 adds the project-owned D3D11 Gaussian renderer, Application backend/frame contracts, and embedded fxc-generated MRT shaders. Real-WARP verification passes 311 checks.
- C17/C18 add session orchestration, consumed/original dispatch, thread gating, and RealSky Composition. Standard CTest passes all 17 targets. Built/staged DLL SHA-256 is `e9b56b410999e839f4ccd97d3e40ef57035c0e0ecd0decdd75bf70d10269db31` (775,680 bytes). OG RealSky runtime/capture verification passes. Milestone G5 is complete.
- C19 adds bounded structured diagnostics; C20 adds fallback/performance records, 169 English translation IDs, and the audited 11-file `StarrySkies-0.1.0-win-x64.zip`. Standard CTest passes all 18 targets. Approved catalog deployment is `StarrySkies/Catalogs/RealSky.bin`. OG normal/missing-catalog fallback verification is pending.

Build issues resolved during verification: replaced unsupported clang-cl flags with the supported MSVC generator, selected RelWithDebInfo explicitly, included AV's required preamble, suppressed only AV's C4267/C4244 header warnings, used an explicit `std::string` log filename, corrected the verifier's AV patch-field bit shift, and changed F4SE initialization to `.logFileName = std::string(PluginName)` so the runtime log resolves to `F4SE/StarrySkies.log`.

## Runtime scope

The plugin initializes F4SE, logs the version, and installs the exact-OG vanilla pass-through hook after runtime and byte verification. It does not yet draw catalogs or register DMUI pages. OG runtime pass-through log/capture verification and all AE feature mapping remain pending.
