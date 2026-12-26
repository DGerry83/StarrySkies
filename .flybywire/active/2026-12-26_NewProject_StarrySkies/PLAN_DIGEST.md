# Plan Digest: Starry Skies
## Date: 2026-12-26
## Source Plan: `.flybywire/active/2026-12-26_NewProject_StarrySkies/IMPLEMENTATION_PLAN.md`

### Goals (one-line summary each)
1. G1: Produce a metadata-correct native F4SE DLL and verify its exports and OG/AE `PluginVersionData`.
2. G2: Implement and test Core catalog, rendering, generation, and state rules.
3. G3: Implement STRC/JSON persistence with atomic, last-valid, and migration-safe behavior.
4. G4: Verify an OG type-5 vanilla-pass-through hook with no rendering or state change.
5. G5: Render RealSky once with linear HDR, skyline depth, and correct motion vectors.
6. G6: Complete the OG MVP with fallback, diagnostics, Game bloom, packaging, and artistic approval.
7. G7: Add persistent rendering settings and Game/Custom/Off bloom without double bloom.
8. G8: Add the full deterministic generator and safe catalog workflows.
9. G9: Verify AE and record CS/upscaler compatibility for `1.0.0`.

### Structural Sections
| Section | Summary | Files/Records Touched | Risk Level |
|---|---|---|---|
| 1. Overview | Runtime, dependencies, scope, OG MVP | Build/deployment docs and runtime matrix | High: unsupported-runtime claims must be gated |
| 2. State model | Catalog, settings, recipe, frame/job/UI/diagnostic/runtime entities | `src/Core`, `src/Application` state interfaces | High: lifetime/thread correctness |
| 3. Responsibilities | Forty single-purpose components across three layers | Planned source files in all layers | High: avoid renderer/UI god classes |
| 4. Data flow | File/engine/user input to GPU, persistence, UI, and logs | Repositories, hook, renderer, presenters, diagnostics | High: shared engine state and bloom order |
| 5. Interfaces | Twelve Application-owned external-capability interfaces | Application interface headers and Infrastructure adapters | High: keep native types behind boundaries |
| 6. Patterns | Plugin, state machine, repository, pipeline, MVP, composition root | Architecture and composition files | Med: direct calls remain preferred elsewhere |
| 7. Project structure | Complete source/test/asset/shader/doc tree | All planned project files | Med: dependency direction and ownership |
| 8. Dependencies/errors | Exact versions, fallback strategy, structured logging | Build manifests, runtime support, repositories, logger | High: invalid IDs, device loss, data preservation |
| 9. Milestones | G1–G9 sequential, independently verifiable groups | All components, tests, captures, package | High: no downstream work before prior gate passes |
| 10. Open questions | TheStars pin, expanded catalogs, second bloom injection, DMUI host version, HDR readback, performance targets | Future chunks and verification records | Med: defer without silently deciding |

### Files Requiring Changes
| File | Change Type | Plan Section | Depends On |
|---|---|---|---|
| `CMakeLists.txt`, `CMakePresets.json`, `vcpkg.json` | Modify as milestones add source/tests/assets | G1, G2, G3, G5, G7, G8 | Prior build gates |
| `src/main.cpp`, `src/Composition.*`, `src/AppConfig.h` | Modify lifecycle/composition only when required | G1, G4, G6, G9 | Metadata/build evidence |
| `src/Core/Catalog/*` | Add catalog models/validation/rotation | G2 | G1 |
| `src/Core/Rendering/*` | Add settings/PSF/motion rules | G2, G5, G7 | G1 |
| `src/Core/Generation/*` | Add recipe model/validation | G2, G8 | G1 |
| `src/Core/State/*` | Add explicit state rules | G2, G4–G9 | G1 |
| `src/Application/Catalog/*` | Add repository interface and load/save workflows | G3, G8 | G1–G2 |
| `src/Application/Settings/*` | Add settings repository/interface and service | G3, G7 | G1–G3 |
| `src/Application/Rendering/*` | Add render backend/thread interfaces and session | G4–G7 | G1–G4 |
| `src/Application/Generation/*` | Add generation executor and newest-wins queue | G8 | G1–G3, G7 |
| `src/Application/Presentation/*` | Add preview/error interfaces and MVP presenters | G7–G8 | G3, G6–G7 |
| `src/Application/Diagnostics/*` | Add diagnostics sink/service | G6–G9 | G5 |
| `src/Application/Persistence/*` | Add filesystem/atomic-write/clock interfaces | G3, G7–G8 | G1–G2 |
| `src/Infrastructure/F4SE/*` | Add runtime support, hook, frame reader, entry/metadata | G4–G6, G9 | G1–G3 |
| `src/Infrastructure/Rendering/*` | Add D3D renderer and state scope | G4–G7, G9 | G2–G4 |
| `src/Infrastructure/Catalog/*` | Add STRC repository adapter | G3, G8 | G2 and TheStars pin |
| `src/Infrastructure/Persistence/*` | Add JSON/filesystem/atomic writer/clock | G3, G7–G8 | G2 |
| `src/Infrastructure/Generation/*` | Add background executor | G8 | G2, G7 |
| `src/Infrastructure/UI/*` | Add DMUI bridge/views/strings | G7–G9 | G6 and DMUI API |
| `src/Infrastructure/Diagnostics/*` | Add file logger | G6–G9 | G5 |
| `shaders/*` | Add splat, motion, and custom bloom HLSL | G5, G7 | G4, G6 |
| `assets/config/*` | Add default recipe and settings/recipe schemas | G3, G7–G8 | G2 |
| `assets/catalogs/RealSky.bin` | Add attributed default catalog | G3/G5 | TheStars source asset and data notice |
| `assets/translations/StarrySkies_en.txt` | Add approved English strings | G7–G8 | `CONTENT_INVENTORY.md` |
| `tests/*` | Add layer-mirrored tests with milestones | G2–G9 | Components under test |
| `README.md`, `AGENTS.md`, `CHANGELOG.md`, `THIRD_PARTY_NOTICES.md`, `DATA_LICENSE.txt` | Keep build, status, compatibility, and notices current | All groups and release | Relevant evidence |

### New Schema / Assets
| Key | Type | Purpose | Defined In Plan Section |
|---|---|---|---|
| `settings.schema.json` | JSON Schema v1 | Validate settings, UI state, active catalog, diagnostics, current recipe | Assets/config; G3/G7 |
| `default.recipe.json` | TheStars recipe schema/algorithm v1 | Deterministic default generation preset | Assets/config; G3/G8 |
| `recipe.schema.json` | TheStars JSON Schema | Validate all 21 generation fields plus algorithm metadata | Assets/config; G3/G8 |
| `RealSky.bin` | STRC | Default real-sky catalog with HYG attribution | Assets/catalogs; G3/G5 |
| `StarrySkies_en.txt` | DMUI translations | English UI strings for all pages and workflows | Assets/translations; G7–G8 |
| `PluginVersionData` | Native binary metadata | OG/AE loader compatibility and independence bits | `src/main.cpp`; G1 |
| Motion target | R16G16_FLOAT engine target | Current/previous star motion output | D3D renderer; G5 |

### External Dependencies
| Dependency | Required? | How Verified |
|---|---|---|
| Visual Studio 18 2026 / CMake 4.3.1 | Yes | Skeleton configured and built successfully |
| Python 3.11+ and LLVM `llvm-readobj` | Yes | `tools/verify_plugin.py` passed |
| CommonLibF4 AV `e337150…` | Yes | FetchContent clone configured and linked; Query/Load/Version verified |
| vcpkg baseline `e535aace…` | Yes | fmt, spdlog, nlohmann/json restored/installed and linked |
| Address Library matching runtime | Runtime only | Required by design; no in-game claim yet |
| DMUI API `acabd633…` | Optional runtime | Vendored precedent and public API inspected; headers available |
| TheStars stable later pin | Later source integration | Not needed for G1; source tree and default assets available |
| OG unpacked executable | G4 native verification | Ghidra identity/hash verified and disassembly captured |
| RenderDoc captures | G4–G7, G9 | Clear/cloudy captures analyzed; clear star event/timing/state established |

### Risk Flags
- OG `0x14287ede0` is a candidate, not a verified hook; G4 must prove identity, calling shape, thread, and no-op behavior.
- D3D state is shared with the engine and CS; every exit path requires exact restoration.
- Motion vectors and depth are mandatory to avoid skyline and TAA/upscaler artifacts.
- Custom/Off bloom needs a second injection site after extraction; no such site has been verified yet.
- AE addresses/layouts require separate Ghidra handoff and verification, never OG reuse.
- AV metadata has known OG+AE template pitfalls; project-owned metadata is already verified.
- TheStars is under active optimization; do not integrate a moving branch or assume proposed optimizations exist.
- Current intermediate HDR readback is unreliable on this host; an alternative verification path may be needed.
- Early performance is informational, and the vanilla star baseline is only about 10–16 μs.

### Open Questions
- Exact TheStars integration pin after active optimization work.
- Expanded catalog bundling versus download links just before Nexus release.
- Custom/Off second bloom injection site before G7.
- Tested minimum DMUI host version for compatible ABI 2.x.
- Reliable numerical HDR readback method for implementation captures.
- Representative numeric performance budgets after in-game measurements.

### Plan-Specific Invariants
1. Strict Core ← Application ← Infrastructure dependencies; `Composition.cpp` is the only concrete construction root.
2. OG 1.10.163 and AE 1.11.240 only; NG and unverified runtimes never install hooks.
3. Retain vanilla NIF scheduling and vanilla fallback; no custom baseline property/ESP or second device.
4. Render only on the immediate-context owner thread, with full state restoration and mandatory depth/motion vectors.
5. Preserve original assets and use only confirmed settings/catalog paths for writes; no runtime downloads.
6. TheStars integrates only at an explicit stable full-commit pin after active optimization work.
7. CS is not a dependency; harden CS-off first and document later compatibility without guaranteed upscaler fixes.
8. Every Ghidra OG/AE context or switch requires an explicit user request and identity verification.
9. Commit and push each verified chunk; never start a later milestone before the previous gate passes.
