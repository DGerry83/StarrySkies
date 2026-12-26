# Progress Log: Starry Skies Plan Implementation
## Date: 2026-12-26

| Chunk | Status | Files Modified | Verification | Gate Verdicts | Notes |
|-------|--------|----------------|--------------|---------------|-------|
| C01 | Done; Milestone G1 PASS | `src/main.cpp` (D5 only); `PROGRESS_IMPLEMENTATION.md` | Configure exit 0; build exit 0 (0 errors, 0 warnings); `verify_plugin.py` PASS (exit 0, also post-build PASS) | Milestone G1: PASS (build/exports/metadata and runtime version-log); Implementation Gate G3 (C01 scope): PASS; Implementation Gate G2: PENDING; Implementation Gates G1/G4/G5: unchanged | D5 changed `.logName` to `.logFileName` only; frozen `GATES_IMPLEMENTATION.md` untouched; C01 build/deployment commits pushed |

### C01 Raw Evidence (2026-12-26)

- Pre-change checkpoint: `git rev-parse HEAD` = `74b62fa2baf4240223cdc9d72e583b12e99b16cb`; pre-edit backups at `build/c01_backup/main.cpp.orig` and `build/c01_backup/PROGRESS_IMPLEMENTATION.md.orig`.
- Source diff (`diff -u build/c01_backup/main.cpp.orig src/main.cpp`):
  ```diff
  -    F4SE::Init(a_f4se, { .logName = std::string(StarrySkies::LogFileName) });
  +    F4SE::Init(a_f4se, { .logFileName = std::string(StarrySkies::PluginName) });
  ```
- Configure command: `"C:/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe" --preset windows-msvc-release` → exit 0 (`Configuring done (6.1s)`, `Generating done (0.7s)`; log `build/c01_configure.log`).
- Build command: `"C:/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe" --build --preset windows-msvc-release` → exit 0 (`MSBuild version 18.7.8+1ac568fee`, `main.cpp` compiled, `StarrySkies.dll` linked, post-build verifier `status: PASS`; log `build/c01_build.log`; `grep -c -i error` = 0, `grep -c -i warning` = 0).
- Independent verifier command: `python tools/verify_plugin.py --dll build/windows-msvc-release/bin/RelWithDebInfo/StarrySkies.dll --readobj "C:/Program Files/LLVM/bin/llvm-readobj.exe"` → exit 0 (`status: PASS`, log `build/c01_verifier.log`).
- Output DLL: `build/windows-msvc-release/bin/RelWithDebInfo/StarrySkies.dll`, size `605184` bytes, SHA-256 `01036cb67d519af89aefc8f304de25dc621c60f5e678fc560e93b94b70fc0154`.
- COFF exports (`llvm-readobj --coff-exports`): ordinal 1 `F4SEPlugin_Load`, ordinal 2 `F4SEPlugin_Query`, ordinal 3 `F4SEPlugin_Version`.
- Packed `PluginVersionData` binary scan (1 match): `data_version=1`, `plugin_version=0x00010000` (`0.1.0.0`), `author=b'DGerry83\x00'`, `address_independence=0x4`, `structure_independence=0x4`, `compat_nonzero=['0x10a0a30', '0x10b0f00']` (`1.10.163`, `1.11.240`), `first_zero_index=2`. NG compatible version and NG address/layout flag bits are absent (`CHUNK_MAP` matrix: OG 1.10.163 and AE 1.11.240 only).
- `PROJECT_SKELETON.md`: listed directory/file tree matches workspace; documented output `build/windows-msvc-release/bin/RelWithDebInfo/StarrySkies.dll` matches preset and `CMakeLists.txt` `RUNTIME_OUTPUT_DIRECTORY` output.
- Dependency pins verified: CommonLibF4 `e337150ac993daaa9d089fcddf7a6ce9a6bad42f` (`OG=ON`, `AE=ON`, `NG=OFF`, `VR=OFF`), vcpkg baseline `e535aaceed8ce77d085ba4895cb6d3eae130722a` (`nlohmann-json` 3.12.0, `fmt` 12.1.0, `spdlog` 1.16.0).
- Runtime log verified on 2026-12-26: `[2026-12-26 11:35:17.357] [Thread: 34156] [Information] [API] StarrySkies v0.1.0.0` and `[2026-12-26 11:35:17.411] [Thread: 34156] [Information] [Composition] StarrySkies version 0.1.0.0 initialized`. Milestone G1 is complete. Implementation Gate G2 remains PENDING until all chunk contracts exist.
| C02 | Done; G2 PASS | `src/Core/Catalog/{MathTypes.h,ValidationResult.h,CatalogMetadata.h,StarRecord.h,Catalog.h,CatalogValidator.h,CatalogValidator.cpp}` | Direct MSVC 0 warnings; 11 cases / 198 checks PASS; failure exit 1 verified | Implementation Gate G3 (C02 scope): PASS | No out-of-scope edits |
| C03 | Done; G2 PASS | `src/Core/Catalog/CatalogRotation.h/.cpp`, `tests/Core.Tests/CatalogRotationTests.cpp` | Direct MSVC 0 warnings; 9 cases / 142 checks PASS; failure exit 1 verified | Implementation Gate G3 (C03 scope): PASS | Exact Rz*Ry*Rx, no normalization |
| C04 | Done; G2 PASS | `src/Core/Rendering/RenderSettings.h`, `RenderSettingsValidator.h/.cpp`, `tests/Core.Tests/RenderSettingsTests.cpp` | Direct MSVC 0 warnings; 8 cases / 307 checks PASS | Implementation Gate G3 (C04 scope): PASS | Defaults/ranges/conversions/reset verified |
| C05 | Done; G2 PASS | `src/Core/Rendering/{StarProjection,MotionVectorProjection}.{h,cpp}`, `tests/Core.Tests/ProjectionTests.cpp` | Direct MSVC 0 warnings; 7 cases / 68 checks PASS | Implementation Gate G3 (C05 scope): PASS | PSF/culling/matrix/motion signs verified |
| C06 | Done; G2 PASS | `src/Core/Generation/{GenerationRecipe,RecipeValidator}.{h,cpp}`, `tests/Core.Tests/RecipeTests.cpp` | Direct MSVC 0 warnings; 225 checks PASS | Implementation Gate G3 (C06 scope): PASS | All 22 keys and cross-field rules verified |
| C07 | Done; G2 PASS | `src/Core/State/{RendererState,CatalogState,GenerationState}.h`, `tests/Core.Tests/StateTests.cpp` | Direct MSVC 0 warnings; 21 named PASS lines | Implementation Gate G3 (C07 scope): PASS | All legal/illegal transitions and publication gates verified |
| C08 | Done; C08 scope PASS | `src/Application/Persistence/*`, `src/Infrastructure/Persistence/*`, `tests/Infrastructure.Tests/PersistenceTests.cpp` | Direct MSVC 0 warnings; 12 cases / 102 checks PASS; real+injected write failures preserve bytes | Implementation Gate G3 (C08 scope): PASS | Atomic/root/clock primitives verified |
| C09 | Done; C09 scope PASS | `src/Application/Catalog/ICatalogRepository.h`, `src/Infrastructure/Catalog/StrcCatalogRepository.*`, `tests/Infrastructure.Tests/StrcRepositoryTests.cpp`, `assets/catalogs/RealSky.bin` | Direct MSVC `/W4 /WX` 0 warnings; 7 cases / 356 checks PASS | Implementation Gate G3 (C09 scope): PASS | Pinned STRC v4/v5/v6, RealSky 109400/492, protection and failed-write preservation |
| C10 | Done; C10 scope PASS | `src/Application/Settings/ISettingsRepository.h`, `src/Infrastructure/Persistence/JsonSettingsRepository.*`, `tests/Infrastructure.Tests/JsonSettingsRepositoryTests.cpp`, `assets/config/settings.schema.json` | Direct MSVC `/W4 /WX` 0 warnings; 13 cases / 731 checks PASS | Implementation Gate G3 (C10 scope): PASS | 18 root keys, future-schema preservation, explicit backup/migration, atomic failure cleanup |
| C11 | Done; C11 scope PASS | `src/Application/Generation/IRecipeRepository.h`, `src/Infrastructure/Persistence/JsonRecipeRepository.*`, `tests/Infrastructure.Tests/JsonRecipeRepositoryTests.cpp`, `assets/config/{default.recipe.json,recipe.schema.json}` | Direct MSVC `/W4 /WX` 0 warnings; 12 cases / 2439 checks PASS | Implementation Gate G3 (C11 scope): PASS | Exact 22-key recipe schema and deterministic byte-identical default saves |
| C12 | Done; C12 scope PASS | `src/Application/Catalog/{CatalogLoader.h,CatalogLoader.cpp,CatalogSaver.h,CatalogSaver.cpp}`, `tests/Application.Tests/CatalogUseCaseTests.cpp` | Direct MSVC `/std:c++latest /W4 /WX /permissive- /EHsc` 0 warnings; 11 cases / 201 checks PASS; exit 0 batch/direct | Implementation Gate G3 (C12 scope): PASS | RealSky 109400/492; per-instance fresh nonzero IDs; previous-ready retention; protection/root/atomic byte preservation |
| C13 | Done; C13 scope PASS | `src/Infrastructure/F4SE/RuntimeSupport.*`, `tests/Infrastructure.Tests/RuntimeSupportTests.cpp`, CMake integration | Focused MSVC 0 warnings; 39 cases / 243 checks PASS; standard CTest 12/12 PASS in 4.14s | Implementation Gate G3 (C13 scope): PASS | Exact OG/AE recognition; only OG 1.10.163.0 permits G4 hook; no globals/allocation/native calls |
| C14 | Done; static/unit scope PASS | `src/Infrastructure/F4SE/{StarRenderHook,EngineFrameReader}.*`, two focused test files, CMake integration | 575 focused checks; standard CTest 14/14 PASS in 3.59s | Implementation Gate G3 (C14 scope): PASS; milestone G4 runtime: PENDING | Exact 15B patch/29B trampoline; vtable-safe type-5 filter; original-once; rollback lifetime and zero-allocation frame reads verified |
| C15 | Done; milestone G4 PASS | `src/Infrastructure/Rendering/D3D11StateScope.*`, `D3D11StateScopeTests.cpp`, `src/Composition.*`, CMake integration | 346 focused WARP checks; standard CTest 15/15 PASS; OG log/visual/capture PASS (`C15_RUNTIME_EVIDENCE.md`) | Implementation Gate G3 (C15 scope): PASS; milestone G4: PASS; frozen integration gate G4: PENDING C16 | Event 15171 is the sole textured 2304-index star draw; valid/state/target checks true; vanilla pipeline preserved |
| C16 | Done; focused WARP/static scope PASS (runtime G5 pending C17/C18) | `src/Application/Rendering/{IRenderBackend,RenderFrame}.h`, `src/Infrastructure/Rendering/D3D11StarRenderer.*`, project shaders/tests, frame-reader and CMake integration | fxc vs/ps 0; 14 cases / 311 WARP checks PASS twice; standard CTest 16/16 PASS in 3.44s | Implementation Gate G3 (C16 scope): PASS; milestone G5: PENDING C17/C18; frozen integration gate G4: PENDING wiring | Single MRT draw, exact PSF/depth/motion, 48B StarData/272B cbuffer, full state restoration, zero allocations over 100 renders |
| C17 | Done; C17 scope PASS | `src/Application/Rendering/{IRenderThread,RenderSession}.{h,cpp}`, `tests/Application.Tests/RenderSessionTests.cpp` | Focused MSVC 0 warnings; 16 cases / 173 checks PASS; 0 steady-state allocations | Implementation Gate G3 (C17 scope): PASS; milestone G5: PENDING C18 | Ready/previous-ready/empty/fallback semantics, wrong-thread rejection, bounded Invoke, hook-before-backend shutdown |
| C18 | Done; milestone G5 PASS | `src/Infrastructure/F4SE/StarRenderHook.*`, expanded hook tests, `src/Composition.*`, CMake/RealSky deployment | 671 hook checks; standard CTest 17/17 PASS; OG RealSky log/capture PASS (`C18_RUNTIME_EVIDENCE.md`) | Implementation Gate G3 (C18 scope): PASS; milestone G5: PASS; frozen integration gate G4: PASS evidence | Event 12966 draws 109,400 instances with no vanilla texture double-draw; HDR/motion/depth targets and final output verified |
| C19 | Done; C19 scope PASS | `src/Application/Diagnostics/{IDiagnosticsSink.h,DiagnosticsService.*}`, `src/Infrastructure/Diagnostics/FileLogger.*`, Composition integration | Focused MSVC 0 warnings; 11 cases / 111 checks PASS; standard CTest 18/18 PASS in 5.47s | Implementation Gate G3 (C19 scope): PASS; milestone G6: PENDING C20 | Bounded 1000 ms structured publication, renderer/catalog state, contained sink failures, zero steady-state allocation |
| C20 | Done; milestone G6 PASS | `README.md`, `CHANGELOG.md`, `docs/{FALLBACK_MATRIX,PERFORMANCE}.md`, translation/package tools, release ZIP | Standard CTest 18/18 PASS; 169 translations PASS; ZIP audit 11 files PASS; user normal/fallback visual verification PASS | Implementation Gate G3 (C20 scope): PASS; milestone G6: PASS | User confirms correct normal rendering and silent vanilla restoration when RealSky is renamed; no issues detected |
| C21 | Done; C21 scope PASS | `src/Application/Settings/SettingsService.*`, `tests/Application.Tests/SettingsServiceTests.cpp` | Focused MSVC 0 warnings; 14 cases / 268 checks PASS; standard CTest 19/19 PASS in 4.58s | Implementation Gate G3 (C21 scope): PASS; milestone G7: PENDING C22–C24 | Last-valid settings, full 18-key persistence, 500 ms debounce, forced/shutdown flush, failed-save preservation |
| C22–C31 | Pending | - | - | - | - |

### C21 Evidence

- Missing settings use defaults without an immediate write; invalid/future schemas produce a warning while preserving source bytes. Valid edits use last-valid in-memory state and full 18-key atomic writes.
- Preview width is 320–520 and current page is one of rendering/catalogs/generator/diagnostics per the C10 schema. All bloom enum values validate. Reset affects only RenderSettings.
- Debounce uses the latest edit at `>=500 ms`; forced/shutdown flush and failed-save dirty preservation pass. Standard CTest passes 19/19 in 4.58s and zero steady-state allocations are measured.
| C22–C31 | Pending | - | - | - | - |

### C20 Implementation Evidence

- Public documentation covers installation, requirements, defaults, diagnostics, fallback, OG-only MVP verification, and deferred AE/CS/upscaler/custom/generator work.
- `tools/generate_translations.py` emits and validates 169 unique IDs with UTF-16LE BOM and `$key<TAB>value` lines. The approved tables contain 169 IDs; no 170th key was invented.
- `tools/package_release.py` produced `dist/StarrySkies-0.1.0-win-x64.zip` with 11 required entries and audited install paths, hashes, integrity, and exclusions. DLL SHA-256 is `e9b56b410999e839f4ccd97d3e40ef57035c0e0ecd0decdd75bf70d10269db31`; RealSky is `609ab60a011b35ed70886901527f6a7fbe8cd090d43b650b9fadfa2c7337afa1`.
- `docs/FALLBACK_MATRIX.md` separates automated and runtime evidence. `docs/PERFORMANCE.md` records vanilla timing, submission/upload counts, zero steady-state allocation, and replay/readback limitations without a numeric target.

### C19 Evidence

- `DiagnosticsService` publishes the first record immediately and then at most once per 1000 ms with deterministic dedupe and backward-clock handling. Sink exceptions do not alter rendering or advance anchors.
- `FileLogger` appends timestamp, sequence, renderer/catalog states, counts, dimensions, device-loss/platform values, and explicit unmeasured GPU/visible fields using a 1024-byte buffer and zero steady-state allocations.
- `RenderSession::GetCatalogStatus` and Composition publication run after session Render on both outcomes. Standard CTest passes 18/18 in 5.47s; focused diagnostics tests pass 111 checks with open/write/close symmetry.

### C18 Implementation Evidence

- Hook defaults to original once. Dispatch consumes only after session success; valid-empty consumes with zero draw. Frame reads occur for diagnostics or dispatch sinks, and HookRenderThread accepts only the recorded engine dispatch thread.
- Composition constructs C09/C12/C16/C17 dependencies, resolves `<mod-root>/assets/catalogs`, initializes embedded shaders, and publishes RealSky on the first eligible pass. First metrics/failure logs are bounded; failures return vanilla.
- Standard CTest passes 17/17 in 3.59s. Built/staged DLL SHA-256 is `65f057885f1ea3790c556bdc07c06ba8414648aefda56c64bc6dd8e02f0ff27e` (777,728 bytes). RealSky is staged with SHA-256 `609ab60a011b35ed70886901527f6a7fbe8cd090d43b650b9fadfa2c7337afa1`.
- OG runtime/capture and user artistic review remain pending. Shutdown uninstalls before backend cleanup.

### First RealSky Runtime Failure and Fix

- The 16:18 runtime log showed renderer initialization failed during F4SE Load because the D3D device was unavailable. No catalog runtime was constructed; the hook correctly stayed in vanilla pass-through mode.
- `StarrySkies_02.rdc` event `12817` confirms the vanilla 2,304-index textured sphere, with no instanced catalog draw.
- Renderer construction is now deferred to the first eligible star dispatch, while the render-thread adapter and dispatch sink are registered before installation. The independent `g_renderThread` is latched before deferred publication. Initialization failure remains one-shot with vanilla fallback.
- Standard CTest passes 17/17 in 3.57s. Corrected built/staged DLL SHA-256 is `a5a7b9cb2d08c04a45792310d1663793f8057c96504b7e2467c9999946638b1e`; staged verifier passes.
- Corrected runtime log confirms `catalogStars=109400`, `instances=109400`, `didDraw=true`, and `uploaded=true` at sequence `9948745`, with valid frame/state/target diagnostics and no fallback.
- `StarrySkies_03.rdc` event `12966` is `DrawInstanced(6,109400)` with 48-byte catalog data, 272-byte constants, HDR scene/motion/depth targets, and no vanilla star texture. Final output and user visual review confirm RealSky. Milestone G5 and the frozen integration-build G4 criterion pass; full evidence is in `C18_RUNTIME_EVIDENCE.md`.

### C17 Evidence

- Synchronous bounded publication preserves previous-ready ActiveCatalog data and rejects wrong-thread work without executing tasks. Ready/empty consume; missing catalog, invalid settings/frame, backend/device errors, and wrong thread return vanilla with zero extra backend calls.
- Shutdown is latched after one backend call even on error, with hook uninstall required first. Metrics/statistics remain allocation-free and renderer state is separate.
- Focused tests pass 16 cases and 173 checks with zero allocations over 200 steady-state operations. Parent standard target is `Application.RenderSession`.

### C16 Evidence

- Renderer uses one `DrawInstanced(6, count)` for linear HDR scene and alpha-weighted motion. `SRC_ALPHA+ONE`, `LESS_EQUAL` with writes off, and quad depth `1.0` pass WARP depth tests: cleared 1.0 renders; 0.999/0.5 occlude; depth unchanged.
- Current/previous FO4 row-vector matrices and separate sky rotations produce correct camera/sky motion, including previous behind/offscreen and translation invariance. Sky row `.w` poison and translation do not affect output.
- Upload applies catalog rotation once, preserves last good resources on failure, and treats valid empty as successful zero draw. Hot-path allocations are zero over 100 varied renders.
- Standard fxc generation and CMake integration pass; all 16 CTest targets pass in 3.44s. C16 makes no in-game claim; C17/C18 supplies orchestration and RealSky.

### C15 Implementation Evidence

- Real WARP tests passed 346 checks: every captured state group, non-empty VS/PS class instances, 30/30 mutation detection, non-restoring comparison, null/reuse/overflow/exception/reader paths, and 64/64 tracked object reference balances. Snapshot size is 7,984 bytes; steady-state allocations are zero.
- Composition installs only after C13 OG permission and registers bounded first-dispatch/first-eligible/frame diagnostics. The first eligible reader is wrapped in before/after non-restoring state snapshots. Scene/motion/depth logical pointers are compared with the game's bound views with balanced releases.
- Standard CMake/CTest passes 15/15 in 3.86s. Built and staged `StarrySkies.dll` both have SHA-256 `96ffee4f9e392a308d95a10b5f920f3d38c77a421c4203027f54dee2987b6933`; staged Query + Load + Version and OG/AE metadata verification pass.
- Deployment is ready at `dist/StarrySkies-DEV/F4SE/Plugins/StarrySkies.dll`. No OG runtime result or matched pass-through capture has been supplied yet; milestone G4 remains pending.

### First OG Runtime Failure and Fix

- `crash-2026-12-26-14-18-44.log` confirmed an access violation in `EngineFrameReader::Read`: the old camera pointer was `0x1B70`, causing a read at `0x22D0`. Hook installation and the first eligible type-5 dispatch had already succeeded.
- The reader now resolves OG Address Library ID `33539` for `BSGraphics::Context` and uses its embedded `RendererShadowState +0x1B70`. `RendererData` is no longer used for camera state. The pure reader takes an explicit shadow-state pointer, and its regression fixture poisons the old field with `0x1B70`.
- Standard CTest passes 15/15 in 3.84s after the fix. Corrected built/staged DLL SHA-256 is `7bc6f2f4986f8dfccbcc6622150388dab704a48794dd14b697330e02cbc07301` (627,200 bytes); staged metadata verification passes.
- Corrected OG runtime log at 14:41:12 confirms first eligible sequence `530327`, `valid=true`, `readerStateEqual=true`, and `boundTargetsMatch=true` on thread `26076`. User visual review reports the scene looked correct with no crash.
- `D:/FalloutRenderDocDumps/StarrySkies_01.rdc` identifies event `15171` as the only use of the 2048² star texture and only 2,304-index textured star draw. Scene `R11G11B10_FLOAT`, motion `R16G16_FLOAT`, depth `D24S8_TYPELESS`, vanilla shader math, and downstream bloom/post passes are preserved. Final output inspection passes. Milestone G4 is complete; full evidence is in `C15_RUNTIME_EVIDENCE.md`.

### C14 Evidence

- Exact OG entry/continuation and calling shape are implemented as a vanilla pass-through. Only a matching `BSSkyShaderProperty` vtable permits the derived `+0xA8` read; wrong/null vtables produce no derived-field read and still call the original once.
- Parent review corrected rollback failure to retain the trampoline and installed metadata until shutdown retries, preventing a possible jump into freed memory. Six rollback-failure scenarios pass with zero premature frees.
- Raw transforms/projection/viewport and logical scene/motion/depth target resolution use stack values and borrowed views with zero COM calls. C14 focused total: 437 hook + 138 frame checks = 575, zero failures.
- Standard CMake/CTest passes 14/14 in 3.59s. C14 is linked but has no Composition install caller; runtime thread/state/output proof remains C15.

### C13 Evidence

- Exact four-component comparisons recognize OG 1.10.163.0 and AE 1.11.240.0. NG, VR, other patches, nonzero builds, default/invalid versions are unsupported. AE cannot authorize the unmapped OG hook.
- Initial standard integration failed because the DLL lacked the project `src` include path and AV headers required external-warning treatment. Corrected CMake configure/build passed; CTest passed 12/12 in 4.14s and the post-build plugin verifier passed.
- Native-interop verdicts: no process-global mutation, zero allocation, and no acquired resources. Milestone G4 remains open for C14/C15.

### C09–C12 Focused Evidence

- C09 loaded the byte-exact pinned RealSky asset (SHA-256 `609ab60a011b35ed70886901527f6a7fbe8cd090d43b650b9fadfa2c7337afa1`, 5,251,456 bytes), handled v4/v5/v6, rejected malformed data, and preserved original bytes on save failures.
- C10 passed 731 checks across 13 cases, including all 18 settings keys, schema/default parity, future-version refusal, explicit backup-then-save migration, malformed input, and write-failure preservation.
- C11 passed 2,439 checks across 12 cases, including exact pinned asset parity, all 22 generation keys, deterministic default serialization, validation, and atomic cleanup.
- C12 passed 201 checks across 11 cases. Successful loads publish fresh nonzero per-loader IDs; failures retain the previous ready catalog. Save As, existing-target protection, writable-user-root confinement, and real/injected failed-write preservation passed.
- Standard CMake configure and RelWithDebInfo build passed with 11 Starry Skies test targets. The pinned TheStars checkout is exactly `1993eafb5f930ba3b36c513d7a7cae8932992e40`; its standalone generator and tests are excluded from the default build.
- Initial CTest run passed 10/11; C11 exited `0xc0000409` because its default asset root was CTest's build working directory. Passing the source root explicitly passed all 2,439 checks. C11 now uses CMake's `STARRYSKIES_SOURCE_DIR` definition when no argument is supplied.
- Final CTest: 11/11 PASS, 0 failures, 3.45s. Independent `verify_plugin.py`: PASS with Query + Load + Version and OG 1.10.163/AE 1.11.240 metadata. Milestone G3 is complete.

### C08 Raw Evidence

- Direct MSVC build exit 0 with `/W4 /WX`; test exit 0 with 12/12 named cases and 102 checks.
- Covered results, canonical roots, directories, deletion, normal/replacement writes, overwrite refusal, failed create/write/flush/close/replace, and monotonic time.
- Every failure preserves original bytes and cleans temp files; junction escape refused.

### G2 Integration Evidence

- Standard CMake build completed with all six test targets: `Core.Catalog`, `Core.CatalogRotation`, `Core.RenderSettings`, `Core.Projection`, `Core.Recipe`, `Core.State`.
- CTest result: 6/6 PASS, 0 failures, total 0.09s. Full plugin verifier also PASS.
- Initial integration include-path error (`Core/State/CatalogState.h`) was corrected by adding `src` to test include directories; final build has no errors.
- Milestone G2 is complete. Implementation Gate G2 remains PENDING until all chunk contracts exist.

### Blockers
- None.

### Decisions Made
- C01 reviews the existing skeleton rather than reimplementing it.
- Visual Studio 18 2026 MSVC is the supported build configuration; clang-cl is not used.
