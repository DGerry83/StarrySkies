# Chunk Map: Starry Skies
## Date: 2026-12-26
## Digest Reference: `PLAN_DIGEST.md`

### Chunk List

| ID | Name | Type | Files/Records | Est. Complexity | Milestone | Status |
|----|------|------|---------------|-----------------|-----------|--------|
| C01 | Native skeleton and metadata | Foundation | `src/main.cpp`, `src/Composition.*`, `src/AppConfig.h`, CMake/vcpkg files, `tools/verify_plugin.py` | Med | G1 | Done; G1 PASS |
| C02 | Catalog model and validator | Foundation | `src/Core/Catalog/Catalog.h`, `CatalogMetadata.h`, `StarRecord.h`, `CatalogValidator.h/.cpp` | Med | G2 | Done; G2 PASS |
| C03 | Catalog rotation | Foundation | `src/Core/Catalog/CatalogRotation.h/.cpp` | Low | G2 | Done; G2 PASS |
| C04 | Render settings and validator | Foundation | `src/Core/Rendering/RenderSettings.h`, `RenderSettingsValidator.h/.cpp` | Med | G2 | Done; G2 PASS |
| C05 | PSF and motion projection | Foundation | `src/Core/Rendering/StarProjection.h/.cpp`, `MotionVectorProjection.h/.cpp` | High | G2 | Done; G2 PASS |
| C06 | Recipe model and validator | Foundation | `src/Core/Generation/GenerationRecipe.h`, `RecipeValidator.h/.cpp` | Med | G2 | Done; G2 PASS |
| C07 | Renderer/catalog/generation state rules | Foundation | `src/Core/State/RendererState.h`, `CatalogState.h`, `GenerationState.h` | Med | G2 | Done; G2 PASS |
| C08 | Filesystem, atomic writer, and clock | Foundation | `src/Application/Persistence/I*.h`, `src/Infrastructure/Persistence/{WindowsFileSystem,AtomicFileWriter,MonotonicClock}.*` | High | G3 | Done; G3 PASS |
| C09 | STRC catalog repository | Vertical slice | `src/Application/Catalog/ICatalogRepository.h`, `src/Infrastructure/Catalog/StrcCatalogRepository.*`, TheStars pin | High | G3 | Done; G3 PASS |
| C10 | JSON settings and schema | Vertical slice | `src/Application/Settings/ISettingsRepository.h`, `src/Infrastructure/Persistence/JsonSettingsRepository.*`, `assets/config/settings.schema.json` | High | G3 | Done; G3 PASS |
| C11 | JSON recipe and schema | Vertical slice | `src/Infrastructure/Persistence/JsonRecipeRepository.*`, `assets/config/{default.recipe.json,recipe.schema.json}` | Med | G3 | Done; G3 PASS |
| C12 | Catalog load/save workflows | Consumer | `src/Application/Catalog/CatalogLoader.*`, `CatalogSaver.*` | High | G3 | Done; G3 PASS |
| C13 | Runtime support gate | Foundation | `src/Infrastructure/F4SE/RuntimeSupport.*`, loader metadata tests | High | G4 | Done; C13 PASS |
| C14 | OG type-5 hook and frame reader | Vertical slice | `src/Infrastructure/F4SE/StarRenderHook.*`, `EngineFrameReader.*` | High | G4 | Done; static/unit PASS |
| C15 | D3D state scope and pass-through proof | Integration | `src/Infrastructure/Rendering/D3D11StateScope.*`, pass-through capture/state tests | High | G4 | Done; milestone G4 PASS |
| C16 | Basic D3D catalog renderer | Vertical slice | `src/Infrastructure/Rendering/D3D11StarRenderer.*`, `shaders/StarSplat.*`, `StarMotion.pixel.hlsl`, `ShaderLayout.hlsli` | High | G5 | Done; WARP/static PASS |
| C17 | Render session and thread contract | Consumer | `src/Application/Rendering/IRenderBackend.h`, `IRenderThread.h`, `RenderSession.*` | High | G5 | Done; C17 PASS |
| C18 | RealSky rendering integration | Integration | RealSky asset, catalog-to-GPU publication, reference/capture tests | High | G5 | Done; milestone G5 PASS |
| C19 | Fallback and diagnostics | Consumer | `src/Application/Diagnostics/*`, `src/Infrastructure/Diagnostics/FileLogger.*` | Med | G6 | Done; C19 PASS |
| C20 | MVP verification and packaging | Integration | `0.1.0` captures, performance log, fallback matrix, `CHANGELOG.md`, package | High | G6 | Done; milestone G6 PASS |
| C21 | Settings service | Consumer | `src/Application/Settings/SettingsService.*` | High | G7 | Done; C21 PASS |
| C22 | Second bloom injection and custom renderer | Vertical slice | Removed by C24A after runtime review | High | G7 | Superseded; removed |
| C23 | DMUI bridge and strings | Foundation | `src/Infrastructure/UI/DmuiHostBridge.*`, `DmuiStrings.*`, `assets/translations/StarrySkies_en.txt` | High | G7 | Done |
| C24 | Rendering presenter and view | Vertical slice | `src/Application/Presentation/RenderingPresenter.*`, `src/Infrastructure/UI/DmuiRenderingView.*` | High | G7 | Done; revised by C24A |
| C24A | Game-only rendering simplification | Cleanup | Remove custom bloom/hook and irrelevant controls; migrate legacy settings | Med | G7 | Done; 23/23 CTests |
| C24B | Smooth bloom pyramid | Vertical slice | `D3D11SmoothBloomPipeline.*`, smooth shaders, selector/hook integration | High | G7 | Implemented; 31/31 CTests; OG comparison pending |
| C25 | Generation queue and executor | Vertical slice | `src/Application/Generation/GenerationJobQueue.*`, `src/Infrastructure/Generation/StandardGenerationExecutor.*` | High | G8 | Done; 25/25 CTests |
| C26 | Generator presenter and preview | Consumer | `src/Application/Presentation/{GeneratorPresenter,IUiPreview}.*` | High | G8 | Done; 27/27 CTests |
| C27 | Catalog browser presenter and view | Vertical slice | `src/Application/Presentation/CatalogBrowserPresenter.*`, `src/Infrastructure/UI/DmuiCatalogView.*` | High | G8 | Done; 13 cases/184 checks |
| C28 | Full generator view and workflows | Vertical slice | `src/Infrastructure/UI/DmuiGeneratorView.*`, generation/catalog integration | High | G8 | Done; 19 cases/513 checks |
| C29 | Generator parity and persistence verification | Integration | Deterministic parity, worker supersession, STRC/JSON/filesystem tests | High | G8 | Automated PASS; OG runtime pending |
| C30 | AE mapping and runtime verification | Vertical slice | AE addresses/hooks, runtime support matrix, AE in-game/captures | High | G9 | Pending |
| C31 | Compatibility and final release audit | Integration | CS/upscaler matrix, final docs/notices/package/source audit | High | G9 | Pending |

### Dependency Graph

```text
C01 ──► C02/C03/C04/C05/C06/C07
C08 + C02/C04/C06 ──► C09/C10/C11 ──► C12
C01 ──► C13 ──► C14 ──► C15
C03 + C05 + C09 + C12 + C15 ──► C16 ──► C17 ──► C18 ──► C19 ──► C20
C04 + C10 + C20 ──► C21
C16 + C17 + C20 ──► C22
C19 + C20 ──► C23
C21 + C22 + C23 ──► C24
C06 + C24 ──► C25
C11 + C12 + C25 ──► C26
C12 + C23 ──► C27
C16 + C26 + C27 ──► C28 ──► C29
C29 ──► C30 ──► C31
```

Hard arrows require completed verification. C02–C07 may proceed in parallel after C01. C08–C11 may proceed in parallel after their Core dependencies and C08. C13 may proceed in parallel with remaining G3 work, but C15 requires C14 and C16–C18 require all required G3/G4 dependencies. G7/G8/G9 groups are sequential.

### Interface Contracts Between Chunks

| From | To | Contract | Rationale |
|---|---|---|---|
| C02 | C09/C12/C16 | `Catalog`, `CatalogMetadata`, `StarRecord`, and catalog invariants | One catalog domain model for files and rendering |
| C03 | C05/C16 | Ordered `CatalogRotation` | Shared direction/orientation semantics |
| C04 | C10/C16/C21/C24 | `RenderSettings` and validation | One settings schema for rendering and UI |
| C05 | C16 | `StarProjection` and `MotionVectorProjection` | Shared PSF and motion math |
| C06 | C11/C25/C26 | `GenerationRecipe` and validation | One deterministic recipe contract |
| C07 | C17/C19/C25 | Explicit state enums and legal transitions | Shared lifecycle behavior |
| C08 | C09/C10/C11/C12 | `IFileSystem`, `IAtomicFileWriter`, `IClock` | Safe persistence and testable time |
| C09 | C12/C16/C18 | `ICatalogRepository` and validated catalogs | STRC access without filesystem leakage |
| C10 | C21 | `ISettingsRepository` | Atomic versioned settings |
| C11 | C25/C26 | `IRecipeRepository` | TheStars-compatible recipes |
| C12 | C16/C18/C27 | Active/previous catalog state | Preserve last-valid catalog during workflows |
| C13 | C14/C30 | Runtime support gate and address policy | No unsupported initialization |
| C14 | C15/C17 | `StarRenderPassContext` and `EngineFrame` | Type-5 eligibility and frame data |
| C15 | C16/C17/C22 | `D3D11StateScope` | Exact state restoration on every exit |
| C16 | C17/C18/C22/C28 | `IRenderBackend` and render metrics | One renderer for basic/custom/generator output |
| C17 | C18/C22 | `IRenderThread` | Immediate-context owner-thread confinement |
| C18 | C19/C20/C21/C25 | Verified basic render path and renderer state | Stable baseline before advanced work |
| C19 | C20/C23 | `IDiagnosticsSink` and bounded snapshots | Shared logging and diagnostics |
| C20 | C21/C22/C23/C30 | Verified `0.1.0` MVP | Advanced work starts from a verified baseline |
| C21 | C24 | `SettingsService` | Validated/debounced settings application |
| C22 | C24 | Post-extraction injection and custom bloom contract | Game/Custom/Off without double bloom |
| C23 | C24/C27/C28 | `DmuiHostBridge` and translation inventory | One optional UI lifecycle and string source |
| C24 | C25/C26 | Verified settings UI and persistence | Generator starts after settings behavior is proven |
| C25 | C26/C28 | `IGenerationExecutor` and newest-wins jobs | Background generation with cancellation |
| C26 | C28 | `IUiPreview` and preview/revert state | Safe generated-catalog preview |
| C27 | C28 | Catalog browser state and save-root policy | Shared catalog workflows |
| C28 | C29 | Full generator UI and generated outputs | End-to-end generator verification |
| C29 | C30 | Verified generator and persistence | Release candidate for AE work |
| C30 | C31 | Verified AE behavior and support matrix | Final compatibility audit |

### Milestone Mapping

| Milestone | Chunks Advancing It | Verification Gate |
|---|---|---|
| G1 | C01 | Build/export/metadata pass; runtime version-log inspection remains a separate in-game criterion |
| G2 | C02–C07 | Core valid/invalid/cross-field/deterministic tests pass |
| G3 | C08–C12 | RealSky loads; STRC/JSON round-trips; failed writes preserve data |
| G4 | C13–C15 | Only type-5 passes are intercepted; vanilla output/state unchanged |
| G5 | C16–C18 | RealSky renders once with correct orientation/color/depth/motion and no double-draw |
| G6 | C19–C20 | `0.1.0` MVP gates pass; fallback, diagnostics, captures, packaging complete |
| G7 | C21–C24A | Settings persist; rendering uses Game bloom only; obsolete controls/pipeline removed |
| G8 | C25–C29 | All 21 fields work; newest wins; catalogs/recipes save safely |
| G9 | C30–C31 | OG/AE functionality and compatibility/package/source audits pass |

### Cross-Cutting Concerns

- Strict Core ← Application ← Infrastructure dependency direction and `Composition.cpp` as sole construction root.
- OG before AE; NG never installs hooks. Every Ghidra context/switch requires explicit user approval and identity verification.
- Preserve vanilla NIF scheduling and vanilla fallback; no second device, custom baseline property, runtime download, or save-game writes.
- Every native chunk must answer process-global-state, hot-path allocation, and resource-acquisition symmetry checks from `reference/08-native-interop.md`.
- Every D3D change must restore state on success and all failure paths. Depth and motion vectors are mandatory.
- No runtime catalog downloads and no moving TheStars branch. Record the stable full commit before integration.
- Rollback is limited to chunk-owned files and uses normal file edits/backups; no reset/rebase or deletion of unrelated work.
- Tests mirror layer boundaries and exercise public interfaces. High-risk C14, C22, and C30 require separate user checkpoints.
- No scaffolding is expected beyond metadata-only interfaces and the C14 pass-through hook; all temporary stubs must be listed in `INTEGRATION_CONTRACT.md` and removed in Phase 4.
- Commit and push each verified chunk. Do not start a later milestone until all chunks in the prior milestone pass.

### Chunking Decisions & Rationale

- C01 is already built and will be reviewed rather than reimplemented.
- C02–C07 are separate small Core units so independent validation and tests can be delegated in parallel.
- Persistence is split by format (STRC, settings JSON, recipe JSON) and by platform primitive (filesystem/atomic writer/clock) to isolate failure behavior.
- C14 and C22 are separate high-risk native injection chunks rather than being hidden inside a renderer god class.
- C16–C18 separate the renderer, orchestration, and end-to-end RealSky proof so failures are localized.
- C21–C24 separate settings logic, bloom injection, DMUI readiness, and presentation to avoid UI/native coupling.
- C25–C29 separate background generation, preview, catalog browsing, full UI, and parity verification.
- C30 is isolated because AE requires an explicit tab handoff and independent native evidence.
- C31 is the only final compatibility/package audit; it does not hide runtime verification in documentation.
