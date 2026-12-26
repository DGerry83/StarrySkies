# Planning Worksheet: Starry Skies
## Date: 2026-12-26
## Design Spec Reference: `.flybywire/active/2026-12-26_DesignSpec_StarrySkies/DESIGN_SPEC.md`

### Step 1 — Core Entities and State

| Entity | Identity | Attributes | Relationships | Lifetime |
|---|---|---|---|---|
| `CatalogId` | Nonzero 128-bit runtime ID, assigned on publication | High/Low unsigned integers | Identifies one in-memory `Catalog` | Transient; not stored in STRC |
| `Catalog` | Runtime `CatalogId`; file path when persisted | Metadata, ordered `StarRecord` collection, origin | Owns records and metadata; references source path | Persistent when saved; transient while previewed |
| `CatalogMetadata` | Owned by catalog | Display name, origin, read-only flag, procedural flag, Euler rotation, creation timestamp, generation parameters | Describes one catalog | Persistent in STRC |
| `StarRecord` | Origin-qualified `SourceRecordId` | HIP/source ordinal, direction XYZ, apparent magnitude, linear RGB, temperature, distance, spectral class, hero flag | Contained by one catalog | Persistent in STRC |
| `RenderSettings` | No independent identity; one active settings snapshot | EV, size mode, angular/legacy sigma, bloom mode/pipeline/threshold/intensity, extinction, dimming | Used by `RenderSession`; persisted in `settings.json` | Persistent |
| `GenerationRecipe` | Schema v1 + algorithm v1 | Seed and all 21 editable generation fields | Produces catalogs; stored in settings or sidecar JSON | Persistent |
| `CatalogDraft` | Current presenter draft ID | Recipe, rotation, dirty/protection state, optional result catalog | References active/previous catalogs and recipe | Transient until saved |
| `EngineFrame` | Monotonically increasing engine frame sequence | Current/previous sky transforms, camera projection, viewport, current RT/DSV/motion target | Consumed by `RenderSession` | Transient per frame |
| `StarRenderPassContext` | Engine pass pointer plus frame sequence | Shader, property, geometry, technique, sky object type | Identifies eligible vanilla type-5 passes | Transient per pass |
| `RendererState` | Single active renderer state value | `Initializing`, `Active`, `VanillaFallback`, `UnsupportedRuntime` | Owned by `RenderSession` | Transient |
| `CatalogLoadState` | Active catalog path or empty default | `Loading`, `Ready`, `Failed`, active/previous catalog | Owned by catalog use cases | Transient |
| `GenerationJob` | Nonzero job ID | Recipe snapshot, progress, cancellation flag, result/error, state | Owned by `GenerationJobQueue`; produces one catalog | Transient |
| `UiState` | One persisted UI snapshot | Scale, preview visibility/layout, current page, selected catalog | Consumed by presenters/DMUI adapter | Persistent subset |
| `DiagnosticsSnapshot` | Frame sequence plus sample timestamps | GPU/CPU timings, counts, target dimensions, compatibility state, validity flags | Published by renderer and diagnostics components | Transient |
| `RuntimeInfo` | Running executable version | OG/AE version, F4SE version, Address Library readiness, CS/upscaler observations | Read by composition and diagnostics | Transient |
| `FileLocation` | Canonical filesystem path | Root classification, normalized path, extension | Used by repositories/browser | Persistent as path text |

Value objects and enumerations:

- `EulerDegrees`: finite X/Y/Z rotation, each 0–360 degrees.
- `BloomMode`: `Game`, `Custom`, `Off`.
- `CustomBloomPipeline`: `Classic`, `SoftHdr`.
- `StarSizeMode`: `Angular`, `Legacy`.
- `RendererStatus`, `CatalogStatus`, `GenerationStatus`, `DmuiStatus`: explicit states from the approved spec.
- `RuntimeVersion`: OG 1.10.163 or AE 1.11.240; all others unsupported.
- `Result<T>`: value or structured error with code, message, path/field, platform code, source line.
- `RenderTargetSnapshot`: non-owning engine RTV/DSV/motion-view pointers and dimensions, valid only during one hook call.

### Step 2 — Behaviors and Responsibilities

| Component | Single-Sentence Responsibility | Command / Query / Both | Layer |
|---|---|---|---|
| `CatalogValidator` | Enforces catalog invariants. | Query | Core |
| `CatalogRotation` | Applies ordered catalog Euler rotation to star directions. | Both | Core |
| `RenderSettingsValidator` | Enforces render setting invariants. | Query | Core |
| `RecipeValidator` | Enforces generation recipe invariants. | Query | Core |
| `StarProjection` | Projects catalog directions into screen-space PSF geometry. | Query | Core |
| `MotionVectorProjection` | Computes current/previous clip-space deltas in the engine convention. | Query | Core |
| `ProceduralCatalogGenerator` | Produces deterministic catalogs from validated recipes. | Command | Core |
| `RendererStateMachine` | Defines legal renderer transitions. | Both | Core |
| `GenerationStateMachine` | Defines legal generation publication states. | Both | Core |
| `CatalogLoader` | Publishes valid catalogs from persisted sources. | Command | Application |
| `CatalogSaver` | Persists catalog snapshots including their metadata. | Command | Application |
| `SettingsService` | Coordinates validated settings state across sessions. | Both | Application |
| `RenderSession` | Coordinates one eligible frame's catalog rendering. | Both | Application |
| `GenerationJobQueue` | Controls newest-request-wins generation jobs. | Both | Application |
| `RenderingPresenter` | Presents validated rendering state to a passive view. | Both | Application |
| `GeneratorPresenter` | Presents draft generation workflows to a passive view. | Both | Application |
| `CatalogBrowserPresenter` | Presents catalog browsing workflows to a passive view. | Both | Application |
| `DiagnosticsService` | Publishes validity-tagged diagnostic snapshots. | Query | Application |
| `PluginEntry` | Delegates F4SE lifecycle messages to the composition root. | Command | Infrastructure |
| `PluginMetadata` | Supplies OG/AE loader metadata. | Query | Infrastructure |
| `StarRenderHook` | Intercepts eligible type-5 geometry dispatch for catalog rendering. | Both | Infrastructure |
| `EngineFrameReader` | Reads the engine state required for one star frame. | Query | Infrastructure |
| `RuntimeSupport` | Gates runtime-specific native initialization. | Query | Infrastructure |
| `D3D11StarRenderer` | Renders catalog splats with optional custom bloom. | Command | Infrastructure |
| `D3D11StateScope` | Restores modified D3D11 state on every exit path. | Both | Infrastructure |
| `StrcCatalogRepository` | Persists catalogs through TheStars STRC infrastructure. | Both | Infrastructure |
| `JsonSettingsRepository` | Persists versioned application settings. | Both | Infrastructure |
| `JsonRecipeRepository` | Persists TheStars-compatible generation recipes. | Both | Infrastructure |
| `WindowsFileSystem` | Provides canonical filesystem operations. | Both | Infrastructure |
| `AtomicFileWriter` | Implements atomic file replacement semantics. | Command | Infrastructure |
| `StandardGenerationExecutor` | Executes generation jobs with cooperative cancellation. | Command | Infrastructure |
| `MonotonicClock` | Supplies monotonic timestamps. | Query | Infrastructure |
| `DmuiHostBridge` | Controls DMUI host readiness. | Both | Infrastructure |
| `DmuiRenderingView` | Draws the passive rendering page. | Both | Infrastructure |
| `DmuiCatalogView` | Draws the passive catalog browser. | Both | Infrastructure |
| `DmuiGeneratorView` | Draws the passive generator workspace. | Both | Infrastructure |
| `DmuiDiagnosticsView` | Draws diagnostic snapshots. | Query | Infrastructure |
| `DmuiStrings` | Supplies approved translation strings. | Query | Infrastructure |
| `FileLogger` | Writes structured diagnostic events off the render hot path. | Command | Infrastructure |
| `Composition` | Wires concrete dependencies for the entry point. | Command | Infrastructure |

### Step 3 — Data Flow

```
RealSky.bin / user STRC --(bytes)--> StrcCatalogRepository --(Catalog)--> CatalogValidator
  --(validated Catalog)--> CatalogLoader --(published Catalog)--> D3D11StarRenderer

settings.json --(JSON)--> JsonSettingsRepository --(settings/recipe/UI)--> SettingsService
  --(validated snapshot)--> RenderingPresenter / RenderSession / Dmui views

F4SE load --(runtime version)--> RuntimeSupport --(support decision)--> Composition
  --(metadata/lifecycle)--> PluginEntry --(PostPostLoad)--> DmuiHostBridge

Engine type-5 pass --(StarRenderPassContext)--> StarRenderHook
  --(pass context)--> EngineFrameReader --(EngineFrame + RenderTargetSnapshot)--> RenderSession
  --(Catalog + RenderSettings + EngineFrame)--> D3D11StarRenderer
  --(linear HDR + motion vectors)--> Engine scene/motion targets
  --(unchanged original state)--> D3D11StateScope --> Next engine pass

Game bloom mode: splats -> game bloom extraction -> game blur -> game tonemap/LUT
Custom mode: splats -> TheStars custom linear bloom -> post-game-extraction scene -> game tonemap/LUT
Off mode: splats -> post-game-extraction scene -> game tonemap/LUT

GeneratorPresenter --(GenerationRecipe)--> GenerationJobQueue
  --(job snapshot)--> StandardGenerationExecutor --> ProceduralCatalogGenerator
  --(catalog/result/progress)--> GenerationJobQueue --> GeneratorPresenter
  --(preview catalog)--> D3D11StarRenderer
  --(save snapshot)--> CatalogSaver / JsonRecipeRepository --> user catalog directory

RenderSession / renderer / jobs --(metrics and state)--> DiagnosticsService
  --(DiagnosticsSnapshot)--> DmuiDiagnosticsView + FileLogger
```

Splits are direct calls to the renderer, persistence, and diagnostics consumers; no internal event bus is warranted. External F4SE and DMUI callbacks terminate at adapters, then use the same direct application interfaces.

### Step 4 — Boundaries and Interfaces

| Interface | Defined In | Implemented By | Consumed By | Purpose |
|---|---|---|---|---|
| `ICatalogRepository` | Application | `StrcCatalogRepository` | `CatalogLoader`, `CatalogSaver`, `CatalogBrowserPresenter` | Catalog load/save/enumerate/delete without filesystem coupling |
| `ISettingsRepository` | Application | `JsonSettingsRepository` | `SettingsService` | Versioned settings persistence |
| `IRecipeRepository` | Application | `JsonRecipeRepository` | `GeneratorPresenter` | Recipe load/save compatibility |
| `IFileSystem` | Application | `WindowsFileSystem` | Repositories and browser | Canonical paths, existence, directories, deletion |
| `IAtomicFileWriter` | Application | `AtomicFileWriter` | JSON/STRC repositories | Atomic replacement and failure preservation |
| `IRenderBackend` | Application | `D3D11StarRenderer` | `RenderSession` | One catalog/frame render invocation without D3D types |
| `IRenderThread` | Application | `StarRenderHook` | `RenderSession`, catalog/generation publication | Confines GPU work to the immediate-context owner thread |
| `IGenerationExecutor` | Application | `StandardGenerationExecutor` | `GenerationJobQueue` | Background generation with cooperative cancellation |
| `IClock` | Application | `MonotonicClock` | Settings debounce, diagnostics, job timing | Testable monotonic time |
| `IDiagnosticsSink` | Application | `FileLogger`, `DmuiDiagnosticsView` | `DiagnosticsService` | Structured diagnostics without UI/log coupling |
| `IUiPreview` | Application | `DmuiGeneratorView` | `GeneratorPresenter` | Preview/revert presentation without DMUI types |
| `IErrorPresenter` | Application | `DmuiHostBridge`, `FileLogger` | Application workflows | Error notification without presentation dependencies |

Every external capability has an Application-owned interface. Core has no cross-layer interface dependency. Infrastructure adapters implement these interfaces; Application components consume them through constructors.

### Step 5 — Pattern Selection

| Problem / Concern | Selected Pattern | Justification |
|---|---|---|
| F4SE-hosted lifecycle | Plugin architecture | The game loads and drives the native plugin lifecycle |
| Renderer/catalog/generator/DMUI modes | State machine | Each has distinct modes and explicit transitions |
| STRC/JSON persistence | Repository | Data access needs centralized interfaces and test substitution |
| Catalog/render/bloom processing | Pipeline | Ordered stages transform data and can skip optional bloom stages |
| Settings/generator presentation | MVP | Complex UI state benefits from testable presenters and passive views |
| Native dependency construction | Composition root | Multiple platform dependencies require one explicit wiring site |
| Direct renderer/catalog/diagnostics fan-out | None (direct calls) | Known consumers and sequential flow do not justify an event bus |
| Catalog records | None (ordered data set) | Homogeneous records do not require ECS |

### Step 6 — Project Layout

```
Starry Skies/
├── src/
│   ├── main.cpp
│   ├── Composition.cpp
│   ├── AppConfig.h
│   ├── Core/
│   │   ├── README.md
│   │   ├── Catalog/
│   │   │   ├── Catalog.h
│   │   │   ├── CatalogMetadata.h
│   │   │   ├── StarRecord.h
│   │   │   ├── CatalogValidator.h
│   │   │   ├── CatalogValidator.cpp
│   │   │   ├── CatalogRotation.h
│   │   │   └── CatalogRotation.cpp
│   │   ├── Rendering/
│   │   │   ├── RenderSettings.h
│   │   │   ├── RenderSettingsValidator.h
│   │   │   ├── RenderSettingsValidator.cpp
│   │   │   ├── StarProjection.h
│   │   │   ├── StarProjection.cpp
│   │   │   ├── MotionVectorProjection.h
│   │   │   └── MotionVectorProjection.cpp
│   │   ├── Generation/
│   │   │   ├── GenerationRecipe.h
│   │   │   ├── RecipeValidator.h
│   │   │   └── RecipeValidator.cpp
│   │   └── State/
│   │       ├── RendererState.h
│   │       ├── CatalogState.h
│   │       └── GenerationState.h
│   ├── Application/
│   │   ├── README.md
│   │   ├── Catalog/
│   │   │   ├── ICatalogRepository.h
│   │   │   ├── CatalogLoader.h
│   │   │   ├── CatalogLoader.cpp
│   │   │   ├── CatalogSaver.h
│   │   │   └── CatalogSaver.cpp
│   │   ├── Settings/
│   │   │   ├── ISettingsRepository.h
│   │   │   ├── SettingsService.h
│   │   │   └── SettingsService.cpp
│   │   ├── Rendering/
│   │   │   ├── IRenderBackend.h
│   │   │   ├── IRenderThread.h
│   │   │   ├── RenderSession.h
│   │   │   └── RenderSession.cpp
│   │   ├── Generation/
│   │   │   ├── IGenerationExecutor.h
│   │   │   ├── GenerationJobQueue.h
│   │   │   └── GenerationJobQueue.cpp
│   │   ├── Presentation/
│   │   │   ├── IUiPreview.h
│   │   │   ├── IErrorPresenter.h
│   │   │   ├── RenderingPresenter.h
│   │   │   ├── RenderingPresenter.cpp
│   │   │   ├── GeneratorPresenter.h
│   │   │   ├── GeneratorPresenter.cpp
│   │   │   ├── CatalogBrowserPresenter.h
│   │   │   └── CatalogBrowserPresenter.cpp
│   │   ├── Diagnostics/
│   │   │   ├── IDiagnosticsSink.h
│   │   │   ├── DiagnosticsService.h
│   │   │   └── DiagnosticsService.cpp
│   │   └── Persistence/
│   │       ├── IFileSystem.h
│   │       ├── IAtomicFileWriter.h
│   │       └── IClock.h
│   └── Infrastructure/
│       ├── README.md
│       ├── F4SE/
│       │   ├── PluginEntry.h
│       │   ├── PluginEntry.cpp
│       │   ├── PluginMetadata.h
│       │   ├── PluginMetadata.cpp
│       │   ├── RuntimeSupport.h
│       │   ├── RuntimeSupport.cpp
│       │   ├── StarRenderHook.h
│       │   ├── StarRenderHook.cpp
│       │   ├── EngineFrameReader.h
│       │   └── EngineFrameReader.cpp
│       ├── Rendering/
│       │   ├── D3D11StarRenderer.h
│       │   ├── D3D11StarRenderer.cpp
│       │   ├── D3D11StateScope.h
│       │   └── D3D11StateScope.cpp
│       ├── Catalog/
│       │   ├── StrcCatalogRepository.h
│       │   └── StrcCatalogRepository.cpp
│       ├── Persistence/
│       │   ├── JsonSettingsRepository.h
│       │   ├── JsonSettingsRepository.cpp
│       │   ├── JsonRecipeRepository.h
│       │   ├── JsonRecipeRepository.cpp
│       │   ├── WindowsFileSystem.h
│       │   ├── WindowsFileSystem.cpp
│       │   ├── AtomicFileWriter.h
│       │   ├── AtomicFileWriter.cpp
│       │   ├── MonotonicClock.h
│       │   └── MonotonicClock.cpp
│       ├── Generation/
│       │   ├── StandardGenerationExecutor.h
│       │   └── StandardGenerationExecutor.cpp
│       ├── UI/
│       │   ├── DmuiHostBridge.h
│       │   ├── DmuiHostBridge.cpp
│       │   ├── DmuiRenderingView.h
│       │   ├── DmuiRenderingView.cpp
│       │   ├── DmuiCatalogView.h
│       │   ├── DmuiCatalogView.cpp
│       │   ├── DmuiGeneratorView.h
│       │   ├── DmuiGeneratorView.cpp
│       │   ├── DmuiDiagnosticsView.h
│       │   ├── DmuiDiagnosticsView.cpp
│       │   ├── DmuiStrings.h
│       │   └── DmuiStrings.cpp
│       └── Diagnostics/
│           ├── FileLogger.h
│           └── FileLogger.cpp
├── shaders/
│   ├── StarSplat.vert.hlsl
│   ├── StarSplat.pixel.hlsl
│   ├── StarMotion.pixel.hlsl
│   ├── SoftPrefilter.hlsl
│   ├── BlurX.hlsl
│   ├── BlurY.hlsl
│   ├── SoftComposite.hlsl
│   └── ShaderLayout.hlsli
├── tests/
│   ├── Core.Tests/
│   ├── Application.Tests/
│   └── Infrastructure.Tests/
├── assets/
│   ├── config/
│   │   ├── default.recipe.json
│   │   ├── recipe.schema.json
│   │   └── settings.schema.json
│   ├── catalogs/
│   │   └── RealSky.bin
│   └── translations/
│       └── StarrySkies_en.txt
├── references/
│   └── README.md
├── docs/
│   ├── guides/
│   ├── plans/
│   ├── HANDOFF.md
│   └── PROGRESS_LOG.md
├── .flybywire/
│   ├── active/
│   ├── finished/
│   ├── archive/
│   ├── knowledge/
│   └── indices/
├── build/
├── dist/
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

Every Core entity and behavior appears only in Core. Application use cases and interfaces appear only in Application. Engine/UI/render/file concrete classes appear only in Infrastructure. The composition root is the only concrete construction site.

### Step 7 — Dependencies and Risks

| Dependency | Version | Purpose | Risk Level |
|---|---|---|---|
| Fallout 4 OG | 1.10.163 | MVP engine/render target | High: native hook/lifecycle correctness |
| Fallout 4 AE | 1.11.240 | Later release target | High: independent address/layout verification required |
| F4SE | Matching OG 0.6.x / AE 0.7.x | Plugin lifecycle/messaging | Medium: exact runtime matching required |
| Address Library | Matching game database | Address resolution | High: missing/invalid IDs can terminate |
| CommonLibF4 AV | Candidate `e337150ac993daaa9d089fcddf7a6ce9a6bad42f` | Native types/hooks/runtime support | High: metadata template and runtime-ID pitfalls |
| TheStars | Later stable full-commit pin | Catalog/render/generator implementation | Medium: active upstream optimization and source-only infrastructure |
| DMUI API | `acabd633c9d3b9c774247c635b6fe2a22f9807ea`, ABI 2.2 | Optional in-game UI | Medium: ABI/readiness/file-picker limitations |
| D3D11 | Engine immediate context | HDR splats/motion/bloom | High: shared state, render-thread and device lifetime |
| CMake | 4.3+ | Native build configuration | Low |
| vcpkg fmt/spdlog | Pinned baseline at bootstrap | AV logging | Low |
| nlohmann/json | 3.12.0 | JSON persistence | Low |
| MSVC or clang-cl | VS18 2026 or compatible clang-cl | C++23 compilation | Low |
| Community Shaders | Tested version recorded later | Optional compatibility | Medium: binding-stage interactions |
| FSR/DLSS | Status recorded later | Optional upscalers | Medium: subpixel/motion-vector sensitivity |

Error strategy:

- Return `Result<T>` with structured errors across Application/Infrastructure operations; F4SE callbacks translate failures into `VanillaFallback` and logs.
- Missing/invalid default catalog, renderer/device failure, or unsupported runtime degrades to vanilla stars.
- Invalid user settings/recipes preserve last-valid data and report field/path details; unknown future schemas are preserved.
- Save failures preserve active data and report an unsuccessful save; no silent deletion or retry loops.
- DMUI absence/ABI mismatch disables only custom UI.
- CS/upscaler issues are logged and documented, not silently patched.

Logging:

- Target: versioned plain-text log under the Starry Skies Documents directory plus DMUI diagnostics when available.
- Levels: error, warning, info; debug only in developer builds or opt-in diagnostics.
- Format: timestamp, severity, component, event, structured path/field/platform code where applicable.
- No per-frame formatting/flushing in the hook; publish bounded snapshots to an off-hot-path sink.

### Step 8 — Verification Checkpoints (Sequential Milestones)

Milestones are sequential gates. Do not start milestone N until N-1 passes. Each maps to one PlanImplementation chunk group.

| # | Milestone | Components | Verification | Success Criteria | PlanImplementation Chunk Group |
|---|---|---|---|---|---|
| 1 | Skeleton and loader metadata build | `main`, `Composition`, `PluginMetadata`, empty layered interfaces, build config | Configure, compile, link, inspect COFF/VersionData | Build writes version to log; Query + Load + Version exports and OG/AE metadata are correct | G1 |
| 2 | Core state and validation | Catalog/settings/recipe models, validators, rotation/projection/state rules | Core unit tests | All valid/invalid/cross-field/deterministic cases pass | G2 |
| 3 | Persistence round-trips | STRC/JSON repositories, atomic writer, filesystem abstractions | Repository and fault-injection tests | RealSky loads; settings/recipes/catalogs round-trip; failed writes preserve data | G3 |
| 4 | OG vanilla pass-through hook | `RuntimeSupport`, `StarRenderHook`, `EngineFrameReader`, state scope | OG loader/runtime and capture comparison | Hook identifies only type-5 passes and vanilla output is unchanged with no state delta | G4 |
| 5 | OG basic catalog renderer | `RenderSession`, `D3D11StarRenderer`, linear splats, depth, motion vectors | OG in-game and matched captures | RealSky renders once with correct orientation/color/depth/motion and no double-draw | G5 |
| 6 | MVP fallback and diagnostics | Fallback states, diagnostics sink, Game bloom verification, profiling | Failure tests, captures, artistic review, packaging audit | `0.1.0` MVP gates pass; failures use vanilla and metrics/docs are present | G6 |
| 7 | Rendering settings and bloom modes | Settings service/UI, second injection, Custom/Off bloom | UI/persistence and matched bloom captures | Settings persist and Game/Custom/Off behave without double bloom | G7 |
| 8 | Generator and catalog workflows | Job queue, generator/catalog presenters/views, recipes, preview/revert | Deterministic parity, worker, UI, filesystem tests | All 21 fields work; newest wins; catalogs/recipes save safely | G8 |
| 9 | AE and compatibility verification | AE address mapping, runtime matrix, CS/upscaler documentation | AE in-game/captures and compatibility matrix | OG/AE functionality verified; CS/upscaler status documented for `1.0.0` | G9 |

The MVP in the approved specification is achievable through G6 only. G7–G9 are deferred milestone groups.
