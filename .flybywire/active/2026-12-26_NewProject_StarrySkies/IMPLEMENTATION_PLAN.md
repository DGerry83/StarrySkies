# Starry Skies Implementation Plan

## 1. Overview

### 1.1 Project Name
Starry Skies.

### 1.2 Description
Starry Skies replaces Fallout 4's textured star dome with catalog-driven Gaussian splats while preserving engine weather and using validated sidereal rotation, depth, HDR bloom, tonemapping, and motion vectors. Later milestones add optional DMUI rendering controls and deterministic in-game catalog generation with safe STRC/JSON persistence.

### 1.3 Target Platform & Runtime
- OS: Windows 10/11 x64, Steam Fallout 4 with D3D11.
- Runtime: native C++23 F4SE plugin using an engine-owned immediate D3D11 context.
- Distribution: one `StarrySkies.dll` plus catalogs, schemas, translations, documentation, and notices in a versioned `Data/`-root zip.
- Versions: OG 1.10.163 and AE 1.11.240 only; NG and MS Store/Game Pass are unsupported. MVP is OG-only.

### 1.4 Language & Dependencies
- Primary language: C++23 with HLSL shader model 5.0.
- Core framework/engine: TheStars Core and source-tree Infrastructure at a later stable full-commit pin.
- External libraries: F4SE, Address Library, CommonLibF4 AV, DMUI raw C ABI 2.x, fmt/spdlog, nlohmann/json 3.12.0, D3D11/DXGI.
- Build tools: CMake 4.3+, vcpkg, MSVC or clang-cl.
- Forbidden/restricted technologies: second D3D device, deferred rendering context, Papyrus frame loop, runtime downloads, NG support, custom baseline NIF/property/ESP, or unverified CS interop.

### 1.5 Scope
- **In scope**: STRC catalogs, Gaussian splats, engine scheduling/fade, astronomical sidereal rotation, depth and motion vectors, Game/Custom/Off bloom, OG/AE integration, optional DMUI settings/generator/diagnostics, atomic settings/recipes/catalogs, and compatibility documentation.
- **Out of scope**: NG, physical atmospheric simulation, second device, custom baseline property, runtime downloads, mandatory CS/upscaler fixes, placeholder assets, save-game edits, and premature numeric performance targets.
- **MVP**: OG RealSky with no vanilla double-draw, linear HDR Game bloom, correct depth/motion, vanilla fallback, diagnostics, and capture/artistic verification through milestone G6.
- **Deferred**: `0.2.0` settings and Custom/Off bloom, `0.3.0` generator UI, and `1.0.0` verified AE plus compatibility documentation.

---

## 2. State Model (Step 1 Output)

### Entity: `CatalogId`
- Identity: Nonzero 128-bit runtime identifier assigned during catalog publication.
- Lifetime: Transient; never stored in STRC.
- Attributes:
  - `High`: unsigned 64-bit high component.
  - `Low`: unsigned 64-bit low component.
- Relationships:
  - Identifies one in-memory `Catalog`.

### Entity: `Catalog`
- Identity: Runtime `CatalogId`; canonical file path when persisted.
- Lifetime: Persistent when saved; transient while previewed.
- Attributes:
  - `Metadata`: display name, origin, protection/procedural flags, rotation, creation timestamp, generation parameters.
  - `Stars`: ordered `StarRecord` collection.
  - `SourcePath`: optional canonical source path.
- Relationships:
  - Owns `CatalogMetadata` and `StarRecord` entries.
  - References source file location when loaded from disk.

### Entity: `CatalogMetadata`
- Identity: Owned by one catalog rather than independently identified.
- Lifetime: Persistent in STRC.
- Attributes:
  - `DisplayName`: UTF-8 catalog name.
  - `Origin`: catalog source classification.
  - `ReadOnly`: overwrite/edit protection flag.
  - `IsProcedural`: procedural-origin flag.
  - `Rotation`: X/Y/Z Euler degrees.
  - `CreatedUtc`: creation timestamp text.
  - `GenerationParameters`: source generation metadata.
- Relationships:
  - Describes exactly one `Catalog`.

### Entity: `StarRecord`
- Identity: Origin-qualified `SourceRecordId`, using HIP or source ordinal.
- Lifetime: Persistent in STRC.
- Attributes:
  - `Direction`: unit XYZ vector.
  - `ApparentMagnitude`: floating-point magnitude.
  - `Color`: linear RGB values.
  - `TemperatureK`: optional color-temperature value.
  - `DistancePc`: optional distance value.
  - `Spectral`: spectral classification or unknown.
  - `Hero`: prominent-star flag.
- Relationships:
  - Contained by one `Catalog`.

### Entity: `RenderSettings`
- Identity: One active validated settings snapshot.
- Lifetime: Persistent in `settings.json`.
- Attributes:
  - `Exposure`: EV stops.
  - `SizeMode`: angular or legacy.
  - `AngularSigma` / `LegacyPixelSigma`: PSF widths.
  - `BloomMode`: Game, Custom, Off.
  - `CustomBloomPipeline`: Classic or SoftHdr.
  - `BloomThreshold` / `BloomIntensity`: custom bloom values.
  - `Extinction` / `Dimming`: flat attenuation strengths.
- Relationships:
  - Consumed by `RenderSession` and `RenderingPresenter`.

### Entity: `GenerationRecipe`
- Identity: Schema v1 and algorithm v1 recipe.
- Lifetime: Persistent in settings or recipe sidecar JSON.
- Attributes:
  - `Seed`: deterministic seed.
  - `Settings`: all 21 editable generation fields.
  - `AlgorithmVersion`: fixed at 1.
- Relationships:
  - Produces one `Catalog` when executed.

### Entity: `CatalogDraft`
- Identity: Current generator-presenter draft.
- Lifetime: Transient until saved.
- Attributes:
  - `Recipe`: editable generation recipe.
  - `Rotation`: current view rotation.
  - `Dirty`: unsaved-change flag.
  - `ProtectionUnlocked`: temporary in-memory unlock.
  - `PreviewCatalog`: optional generated catalog.
- Relationships:
  - References active/previous catalogs and the current recipe.

### Entity: `EngineFrame`
- Identity: Monotonically increasing engine frame sequence.
- Lifetime: Transient per frame.
- Attributes:
  - `CurrentSkyTransform`: current engine sky transform.
  - `PreviousSkyTransform`: previous engine sky transform.
  - `CameraProjection`: camera/projection values.
  - `Viewport`: target dimensions.
  - `Targets`: current scene, motion, and depth view pointers.
- Relationships:
  - Consumed by `RenderSession` and motion-vector calculation.

### Entity: `StarRenderPassContext`
- Identity: Engine render-pass pointer plus frame sequence.
- Lifetime: Transient per pass.
- Attributes:
  - `Shader`: engine shader pointer.
  - `Property`: sky shader-property pointer.
  - `Geometry`: engine geometry pointer.
  - `Technique`: pass technique.
  - `SkyObjectType`: eligibility discriminator.
- Relationships:
  - Read by `StarRenderHook` and `EngineFrameReader`.

### Entity: `RendererState`
- Identity: Single active renderer state.
- Lifetime: Transient.
- Attributes:
  - `Value`: `Initializing`, `Active`, `VanillaFallback`, or `UnsupportedRuntime`.
  - `Reason`: optional structured failure reason.
- Relationships:
  - Owned by `RenderSession`.

### Entity: `CatalogLoadState`
- Identity: Active catalog path or empty default marker.
- Lifetime: Transient.
- Attributes:
  - `Status`: `Loading`, `Ready`, or `Failed`.
  - `ActiveCatalog`: currently renderable catalog.
  - `PreviousCatalog`: last valid catalog retained during loads.
  - `Error`: optional structured failure.
- Relationships:
  - Owned by catalog use cases and consumed by `RenderSession`.

### Entity: `GenerationJob`
- Identity: Nonzero job ID.
- Lifetime: Transient.
- Attributes:
  - `Recipe`: immutable recipe snapshot.
  - `Progress`: completion fraction.
  - `CancellationRequested`: cooperative cancellation flag.
  - `Result`: optional generated catalog.
  - `Error`: optional structured error.
  - `Status`: generation state.
- Relationships:
  - Owned by `GenerationJobQueue` and presented by `GeneratorPresenter`.

### Entity: `UiState`
- Identity: One persisted UI snapshot.
- Lifetime: Persistent subset in `settings.json`.
- Attributes:
  - `Scale`: 100/125/150/200 percent.
  - `PreviewState`: visibility and panel width.
  - `CurrentPage`: selected page.
  - `SelectedCatalog`: optional selection path.
- Relationships:
  - Consumed by presenters and DMUI views.

### Entity: `DiagnosticsSnapshot`
- Identity: Frame sequence plus sample timestamps.
- Lifetime: Transient.
- Attributes:
  - `GpuPassTimes`: validity-tagged per-pass timings.
  - `HookCpuTime`: render-hook CPU timing.
  - `Counts`: catalog/visible star counts.
  - `TargetDimensions`: render-target size.
  - `Compatibility`: runtime, CS, and upscaler observations.
  - `Validity`: per-metric validity/staleness flags.
- Relationships:
  - Published by `DiagnosticsService` to log/DMUI sinks.

### Entity: `RuntimeInfo`
- Identity: Running executable version.
- Lifetime: Transient.
- Attributes:
  - `GameVersion`: OG/AE version or unsupported.
  - `F4seVersion`: loaded F4SE version.
  - `AddressLibraryReady`: database/readiness status.
  - `CommunityShadersObserved`: compatibility observation.
  - `UpscalerObserved`: compatibility observation.
- Relationships:
  - Read by `Composition`, `RuntimeSupport`, and `DiagnosticsService`.

### Entity: `FileLocation`
- Identity: Canonical filesystem path.
- Lifetime: Persistent as path text.
- Attributes:
  - `Root`: built-in, user-catalog, settings, or log root.
  - `Path`: normalized absolute path.
  - `Extension`: expected file extension.
- Relationships:
  - Used by repositories and the catalog browser.

### Value Object / Enum: `EulerDegrees`
- Finite X/Y/Z rotation with each component constrained to 0–360 degrees.

### Value Object / Enum: `BloomMode`, `CustomBloomPipeline`, and `StarSizeMode`
- BloomMode: `Game`, `Custom`, `Off`.
- CustomBloomPipeline: `Classic`, `SoftHdr`.
- StarSizeMode: `Angular`, `Legacy`.

### Value Object / Enum: `RendererStatus`, `CatalogStatus`, `GenerationStatus`, and `DmuiStatus`
- Explicit state values from the approved design specification.

### Value Object / Enum: `RuntimeVersion`
- OG 1.10.163 or AE 1.11.240; all other versions are unsupported.

### Value Object / Enum: `Result<T>`
- Contains either a value or structured error code, message, optional path/field, platform code, and source line.

### Value Object / Enum: `RenderTargetSnapshot`
- Non-owning scene/motion/depth view pointers and target dimensions, valid only during one render-hook invocation.

---

## 3. Component Responsibilities (Step 2 Output)

### Component: `CatalogValidator`
- Responsibility: Enforces catalog invariants.
- Layer: Core.
- Type: Domain validator.
- Collaborators: `Catalog`, `CatalogMetadata`, `StarRecord`.
- State access: Reads catalog data without mutation.

### Component: `CatalogRotation`
- Responsibility: Applies ordered catalog Euler rotation to star directions.
- Layer: Core.
- Type: Domain calculation.
- Collaborators: `CatalogMetadata`, `StarRecord`.
- State access: Reads rotation and directions; writes computed directions.

### Component: `RenderSettingsValidator`
- Responsibility: Enforces render setting invariants.
- Layer: Core.
- Type: Domain validator.
- Collaborators: `RenderSettings`.
- State access: Reads settings without mutation.

### Component: `RecipeValidator`
- Responsibility: Enforces generation recipe invariants.
- Layer: Core.
- Type: Domain validator.
- Collaborators: `GenerationRecipe`.
- State access: Reads recipe without mutation.

### Component: `StarProjection`
- Responsibility: Projects catalog directions into screen-space PSF geometry.
- Layer: Core.
- Type: Domain calculation.
- Collaborators: `CatalogRotation`, `EngineFrame`.
- State access: Reads directions, settings, and frame data.

### Component: `MotionVectorProjection`
- Responsibility: Computes current/previous clip-space deltas in the engine convention.
- Layer: Core.
- Type: Domain calculation.
- Collaborators: `EngineFrame`, `StarProjection`.
- State access: Reads current/previous transforms and projected positions.

### Component: `ProceduralCatalogGenerator`
- Responsibility: Produces deterministic catalogs from validated recipes.
- Layer: Core.
- Type: Domain generator.
- Collaborators: `GenerationRecipe`, `Catalog`.
- State access: Reads recipe; writes generated catalog.

### Component: `RendererStateMachine`
- Responsibility: Defines legal renderer transitions.
- Layer: Core.
- Type: State rules.
- Collaborators: `RendererState`.
- State access: Reads current state and writes validated transitions.

### Component: `GenerationStateMachine`
- Responsibility: Defines legal generation publication states.
- Layer: Core.
- Type: State rules.
- Collaborators: `GenerationJob`.
- State access: Reads job state and writes validated transitions.

### Component: `CatalogLoader`
- Responsibility: Publishes valid catalogs from persisted sources.
- Layer: Application.
- Type: Use case.
- Collaborators: `ICatalogRepository`, `CatalogValidator`, `CatalogLoadState`.
- State access: Writes active/previous catalog load state.

### Component: `CatalogSaver`
- Responsibility: Persists catalog snapshots including their metadata.
- Layer: Application.
- Type: Use case.
- Collaborators: `ICatalogRepository`, `CatalogValidator`, `CatalogDraft`.
- State access: Reads snapshot; writes persisted catalog state.

### Component: `SettingsService`
- Responsibility: Coordinates validated settings state across sessions.
- Layer: Application.
- Type: Use case.
- Collaborators: `ISettingsRepository`, `RenderSettingsValidator`, `IClock`.
- State access: Reads and writes settings, UI state, diagnostics preference, and current recipe.

### Component: `RenderSession`
- Responsibility: Coordinates one eligible frame's catalog rendering.
- Layer: Application.
- Type: Use case.
- Collaborators: `IRenderBackend`, `IRenderThread`, `CatalogLoadState`, `RenderSettings`, `EngineFrame`.
- State access: Reads active state; writes renderer state and frame diagnostics.

### Component: `GenerationJobQueue`
- Responsibility: Controls newest-request-wins generation jobs.
- Layer: Application.
- Type: Use case.
- Collaborators: `IGenerationExecutor`, `GenerationStateMachine`, `GenerationJob`.
- State access: Writes job states, progress, cancellation, results, and errors.

### Component: `RenderingPresenter`
- Responsibility: Presents validated rendering state to a passive view.
- Layer: Application.
- Type: Presenter.
- Collaborators: `SettingsService`, `RenderSettingsValidator`, `IErrorPresenter`.
- State access: Reads settings; writes validated settings edits.

### Component: `GeneratorPresenter`
- Responsibility: Presents draft generation workflows to a passive view.
- Layer: Application.
- Type: Presenter.
- Collaborators: `GenerationJobQueue`, `CatalogSaver`, `IRecipeRepository`, `IUiPreview`.
- State access: Reads and writes drafts, jobs, preview state, and save state.

### Component: `CatalogBrowserPresenter`
- Responsibility: Presents catalog browsing workflows to a passive view.
- Layer: Application.
- Type: Presenter.
- Collaborators: `ICatalogRepository`, `CatalogLoader`, `CatalogSaver`, `IFileSystem`.
- State access: Reads and writes catalog selections and protection workflows.

### Component: `DiagnosticsService`
- Responsibility: Publishes validity-tagged diagnostic snapshots.
- Layer: Application.
- Type: Query service.
- Collaborators: `IDiagnosticsSink`, `DiagnosticsSnapshot`, `IClock`.
- State access: Reads metrics and writes published snapshots.

### Component: `PluginEntry`
- Responsibility: Delegates F4SE lifecycle messages to the composition root.
- Layer: Infrastructure.
- Type: Host adapter.
- Collaborators: `Composition`, `DmuiHostBridge`.
- State access: Writes lifecycle state.

### Component: `PluginMetadata`
- Responsibility: Supplies OG/AE loader metadata.
- Layer: Infrastructure.
- Type: Metadata provider.
- Collaborators: `RuntimeSupport`.
- State access: Reads static metadata.

### Component: `StarRenderHook`
- Responsibility: Intercepts eligible type-5 geometry dispatch for catalog rendering.
- Layer: Infrastructure.
- Type: Engine hook adapter.
- Collaborators: `EngineFrameReader`, `RenderSession`, `D3D11StateScope`.
- State access: Reads pass state and writes rendering outcome.

### Component: `EngineFrameReader`
- Responsibility: Reads the engine state required for one star frame.
- Layer: Infrastructure.
- Type: Engine state adapter.
- Collaborators: `StarRenderPassContext`, `EngineFrame`, `RenderTargetSnapshot`.
- State access: Reads property, geometry, transforms, and target state.

### Component: `RuntimeSupport`
- Responsibility: Gates runtime-specific native initialization.
- Layer: Infrastructure.
- Type: Compatibility policy.
- Collaborators: `RuntimeInfo`, `PluginEntry`.
- State access: Reads runtime data and writes support status.

### Component: `D3D11StarRenderer`
- Responsibility: Renders catalog splats with optional custom bloom.
- Layer: Infrastructure.
- Type: Render backend.
- Collaborators: `StarProjection`, `MotionVectorProjection`, `D3D11StateScope`.
- State access: Reads catalog/settings/frame; writes GPU targets and metrics.

### Component: `D3D11StateScope`
- Responsibility: Restores modified D3D11 state on every exit path.
- Layer: Infrastructure.
- Type: Resource/state guard.
- Collaborators: `D3D11StarRenderer`, `StarRenderHook`.
- State access: Captures and restores context state.

### Component: `StrcCatalogRepository`
- Responsibility: Persists catalogs through TheStars STRC infrastructure.
- Layer: Infrastructure.
- Type: Repository.
- Collaborators: `IAtomicFileWriter`, `IFileSystem`.
- State access: Reads and writes STRC files and catalog lists.

### Component: `JsonSettingsRepository`
- Responsibility: Persists versioned application settings.
- Layer: Infrastructure.
- Type: Repository.
- Collaborators: `IAtomicFileWriter`, `IFileSystem`.
- State access: Reads and writes settings JSON and migration backups.

### Component: `JsonRecipeRepository`
- Responsibility: Persists TheStars-compatible generation recipes.
- Layer: Infrastructure.
- Type: Repository.
- Collaborators: `IAtomicFileWriter`, `RecipeValidator`.
- State access: Reads and writes recipe JSON.

### Component: `WindowsFileSystem`
- Responsibility: Provides canonical filesystem operations.
- Layer: Infrastructure.
- Type: Filesystem adapter.
- Collaborators: Repositories and `CatalogBrowserPresenter`.
- State access: Reads and writes normalized paths and directories.

### Component: `AtomicFileWriter`
- Responsibility: Implements atomic file replacement semantics.
- Layer: Infrastructure.
- Type: Persistence primitive.
- Collaborators: STRC/JSON repositories.
- State access: Writes temporary files and replaces targets only after successful flush/close.

### Component: `StandardGenerationExecutor`
- Responsibility: Executes generation jobs with cooperative cancellation.
- Layer: Infrastructure.
- Type: Worker executor.
- Collaborators: `GenerationJobQueue`, `ProceduralCatalogGenerator`.
- State access: Reads job snapshots and writes progress/results.

### Component: `MonotonicClock`
- Responsibility: Supplies monotonic timestamps.
- Layer: Infrastructure.
- Type: Platform clock.
- Collaborators: `SettingsService`, `GenerationJobQueue`, `DiagnosticsService`.
- State access: Reads no application state.

### Component: `DmuiHostBridge`
- Responsibility: Controls DMUI host readiness.
- Layer: Infrastructure.
- Type: UI host adapter.
- Collaborators: `PluginEntry`, DMUI API, presenters, `FileLogger`.
- State access: Writes DMUI registration/readiness state.

### Component: `DmuiRenderingView`
- Responsibility: Draws the passive rendering page.
- Layer: Infrastructure.
- Type: Passive view.
- Collaborators: `RenderingPresenter`, `DmuiStrings`.
- State access: Reads presenter snapshots and forwards actions.

### Component: `DmuiCatalogView`
- Responsibility: Draws the passive catalog browser.
- Layer: Infrastructure.
- Type: Passive view.
- Collaborators: `CatalogBrowserPresenter`, `DmuiStrings`.
- State access: Reads selections and forwards browser actions.

### Component: `DmuiGeneratorView`
- Responsibility: Draws the passive generator workspace.
- Layer: Infrastructure.
- Type: Passive view.
- Collaborators: `GeneratorPresenter`, `DmuiStrings`.
- State access: Reads draft/progress and forwards generation actions.

### Component: `CatalogPreviewHandoff`
- Responsibility: Hands latest preview/revert requests to the engine render thread.
- Layer: Infrastructure.
- Type: Preview adapter.
- Collaborators: `GeneratorPresenter`, `RenderSession`.
- State access: Writes pending requests on caller threads and consumes them once on the render thread.

### Component: `DmuiDiagnosticsView`
- Responsibility: Draws diagnostic snapshots.
- Layer: Infrastructure.
- Type: Passive view and diagnostics sink.
- Collaborators: `DiagnosticsService`, `DmuiStrings`.
- State access: Reads diagnostic snapshots.

### Component: `DmuiStrings`
- Responsibility: Supplies approved translation strings.
- Layer: Infrastructure.
- Type: String repository.
- Collaborators: All DMUI views.
- State access: Reads static translation data.

### Component: `FileLogger`
- Responsibility: Writes structured diagnostic events off the render hot path.
- Layer: Infrastructure.
- Type: Diagnostics sink.
- Collaborators: `DiagnosticsService`, `WindowsFileSystem`.
- State access: Writes log files.

### Component: `Composition`
- Responsibility: Wires concrete dependencies for the entry point.
- Layer: Infrastructure.
- Type: Composition root.
- Collaborators: All concrete infrastructure components.
- State access: Owns application/component lifetimes.

---

## 4. Data Flow Diagram (Step 3 Output)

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

Game bloom: splats -> game extraction -> game blur -> game tonemap/LUT
Custom bloom: splats -> TheStars linear bloom -> post-extraction scene -> game tonemap/LUT
Off bloom: splats -> post-extraction scene -> game tonemap/LUT

GeneratorPresenter --(GenerationRecipe)--> GenerationJobQueue
  --(job snapshot)--> StandardGenerationExecutor --> ProceduralCatalogGenerator
  --(catalog/result/progress)--> GenerationJobQueue --> GeneratorPresenter
  --(preview catalog)--> D3D11StarRenderer
  --(save snapshot)--> CatalogSaver / JsonRecipeRepository --> user catalog directory

RenderSession / renderer / jobs --(metrics and state)--> DiagnosticsService
  --(DiagnosticsSnapshot)--> DmuiDiagnosticsView + FileLogger
```

Known splits use direct calls. External F4SE and DMUI callbacks terminate at adapters and then use Application interfaces; no internal event bus is introduced.

---

## 5. Interface Definitions (Step 4 Output)

### Interface: `ICatalogRepository`
- Defined in layer: Application.
- Implemented by: `StrcCatalogRepository` (Infrastructure).
- Consumed by: `CatalogLoader`, `CatalogSaver`, `CatalogBrowserPresenter`.
- Methods:
  - `Load(path) -> Result<Catalog>`: Decode and return one catalog.
  - `Save(path, catalog, overwritePolicy) -> Result<SaveReceipt>`: Persist one validated catalog.
  - `Enumerate(directory) -> Result<CatalogSummaryList>`: List valid catalog summaries.
  - `Delete(path) -> Result<Unit>`: Delete an eligible user catalog.

### Interface: `ISettingsRepository`
- Defined in layer: Application.
- Implemented by: `JsonSettingsRepository` (Infrastructure).
- Consumed by: `SettingsService`.
- Methods:
  - `Load(path) -> Result<SettingsSnapshot>`: Read a versioned settings snapshot.
  - `Save(path, snapshot) -> Result<SaveReceipt>`: Atomically persist settings.
  - `Backup(path) -> Result<BackupReceipt>`: Create a migration backup.

### Interface: `IRecipeRepository`
- Defined in layer: Application.
- Implemented by: `JsonRecipeRepository` (Infrastructure).
- Consumed by: `GeneratorPresenter`.
- Methods:
  - `Load(path) -> Result<GenerationRecipe>`: Read one compatible recipe.
  - `Save(path, recipe) -> Result<SaveReceipt>`: Atomically persist one recipe.

### Interface: `IFileSystem`
- Defined in layer: Application.
- Implemented by: `WindowsFileSystem` (Infrastructure).
- Consumed by: Repositories and `CatalogBrowserPresenter`.
- Methods:
  - `Exists(path) -> bool`: Test path existence.
  - `IsDirectory(path) -> bool`: Classify a directory.
  - `CreateDirectories(path) -> Result<Unit>`: Create permitted directories.
  - `Canonical(path) -> Result<FileLocation>`: Normalize and classify a path.
  - `DeleteFile(path) -> Result<Unit>`: Delete an eligible file.

### Interface: `IAtomicFileWriter`
- Defined in layer: Application.
- Implemented by: `AtomicFileWriter` (Infrastructure).
- Consumed by: STRC/JSON repositories.
- Methods:
  - `WriteAtomic(path, bytes, overwrite) -> Result<SaveReceipt>`: Flush and replace a file without partial output.

### Interface: `IRenderBackend`
- Defined in layer: Application.
- Implemented by: `D3D11StarRenderer` (Infrastructure).
- Consumed by: `RenderSession`.
- Methods:
  - `UploadCatalog(catalog) -> Result<Unit>`: Replace GPU catalog data on the render thread.
  - `Resize(targetSnapshot) -> Result<Unit>`: Match engine target dimensions.
  - `Render(catalog, settings, engineFrame) -> Result<RenderMetrics>`: Render one frame.
  - `ReadStatistics() -> DiagnosticsSnapshot`: Return current renderer metrics.
  - `Shutdown() -> Result<Unit>`: Release renderer resources on the owner thread.

### Interface: `IRenderThread`
- Defined in layer: Application.
- Implemented by: `StarRenderHook` (Infrastructure).
- Consumed by: `RenderSession`, catalog and generation publication workflows.
- Methods:
  - `IsRenderThread() -> bool`: Verify owner-thread execution.
  - `Invoke(task) -> Result<Unit>`: Execute bounded render-thread work.
  - `Reject(reason) -> Unit`: Enter vanilla fallback without installing further work.

### Interface: `IGenerationExecutor`
- Defined in layer: Application.
- Implemented by: `StandardGenerationExecutor` (Infrastructure).
- Consumed by: `GenerationJobQueue`.
- Methods:
  - `Start(jobSnapshot) -> Result<JobId>`: Start background generation.
  - `Cancel(jobId) -> Result<Unit>`: Request cooperative cancellation.
  - `Poll() -> GenerationEvents`: Retrieve completed/progress events without blocking rendering.
  - `JoinAll() -> Result<Unit>`: Stop and join workers before shutdown/persistence.

### Interface: `IClock`
- Defined in layer: Application.
- Implemented by: `MonotonicClock` (Infrastructure).
- Consumed by: `SettingsService`, `GenerationJobQueue`, `DiagnosticsService`.
- Methods:
  - `NowMilliseconds() -> double`: Return monotonic time.

### Interface: `IDiagnosticsSink`
- Defined in layer: Application.
- Implemented by: `FileLogger`, `DmuiDiagnosticsView` (Infrastructure).
- Consumed by: `DiagnosticsService`.
- Methods:
  - `Publish(snapshot) -> Unit`: Accept one bounded diagnostic snapshot.

### Interface: `IUiPreview`
- Defined in layer: Application.
- Implemented by: `CatalogPreviewHandoff` (Infrastructure).
- Consumed by: `GeneratorPresenter`.
- Methods:
  - `ShowPreview(catalog) -> Result<Unit>`: Display a generated catalog.
  - `RevertPreview(previousCatalog) -> Result<Unit>`: Restore the previous catalog.
  - `ShowProgress(progress) -> Unit`: Display current job progress.

### Interface: `IErrorPresenter`
- Defined in layer: Application.
- Implemented by: `DmuiHostBridge`, `FileLogger` (Infrastructure).
- Consumed by: Application workflows.
- Methods:
  - `Notify(error) -> Unit`: Present structured failure context without throwing across host callbacks.

---

## 6. Pattern Selection (Step 5 Output)

| Problem / Concern | Selected Pattern | Justification |
|---|---|---|
| F4SE-hosted lifecycle | Plugin architecture | The game loads and drives the native plugin lifecycle |
| Renderer/catalog/generator/DMUI modes | State Machine | Distinct modes require explicit transitions |
| STRC/JSON persistence | Repository | Persistence needs centralized interfaces and test substitution |
| Catalog/render/bloom stages | Pipeline | Ordered processing stages have explicit skip rules |
| Settings/generator UI | MVP | Complex UI state needs testable presenters and passive views |
| Native dependency construction | Composition root | Multiple platform dependencies require one wiring site |
| Renderer/catalog/diagnostics fan-out | None (direct calls) | Known sequential consumers do not justify an event bus |
| Catalog records | None (ordered data set) | Homogeneous records do not require ECS |

---

## 7. Project Structure (Step 6 Output)

```text
src/
  main.cpp
  Composition.cpp
  Composition.h
  AppConfig.h
  Core/
    README.md
    Catalog/
      Catalog.h
      CatalogMetadata.h
      StarRecord.h
      CatalogValidator.h
      CatalogValidator.cpp
      CatalogRotation.h
      CatalogRotation.cpp
    Rendering/
      RenderSettings.h
      RenderSettingsValidator.h
      RenderSettingsValidator.cpp
      StarProjection.h
      StarProjection.cpp
      MotionVectorProjection.h
      MotionVectorProjection.cpp
    Generation/
      GenerationRecipe.h
      RecipeValidator.h
      RecipeValidator.cpp
    State/
      RendererState.h
      CatalogState.h
      GenerationState.h
  Application/
    README.md
    Catalog/
      ICatalogRepository.h
      CatalogLoader.h
      CatalogLoader.cpp
      CatalogSaver.h
      CatalogSaver.cpp
    Settings/
      ISettingsRepository.h
      SettingsService.h
      SettingsService.cpp
    Rendering/
      IRenderBackend.h
      IRenderThread.h
      RenderSession.h
      RenderSession.cpp
    Generation/
      IGenerationExecutor.h
      GenerationJobQueue.h
      GenerationJobQueue.cpp
    Presentation/
      IUiPreview.h
      IErrorPresenter.h
      RenderingPresenter.h
      RenderingPresenter.cpp
      GeneratorPresenter.h
      GeneratorPresenter.cpp
      CatalogBrowserPresenter.h
      CatalogBrowserPresenter.cpp
    Diagnostics/
      IDiagnosticsSink.h
      DiagnosticsService.h
      DiagnosticsService.cpp
    Persistence/
      IFileSystem.h
      IAtomicFileWriter.h
      IClock.h
  Infrastructure/
    README.md
    F4SE/
      RuntimeSupport.h
      RuntimeSupport.cpp
      StarRenderHook.h
      StarRenderHook.cpp
      EngineFrameReader.h
      EngineFrameReader.cpp
    Rendering/
      D3D11StarRenderer.h
      D3D11StarRenderer.cpp
      D3D11StateScope.h
      D3D11StateScope.cpp
    Catalog/
      StrcCatalogRepository.h
      StrcCatalogRepository.cpp
    Persistence/
      JsonSettingsRepository.h
      JsonSettingsRepository.cpp
      JsonRecipeRepository.h
      JsonRecipeRepository.cpp
      WindowsFileSystem.h
      WindowsFileSystem.cpp
      AtomicFileWriter.h
      AtomicFileWriter.cpp
      MonotonicClock.h
      MonotonicClock.cpp
    Generation/
      StandardGenerationExecutor.h
      StandardGenerationExecutor.cpp
    UI/
      DmuiHostBridge.h
      DmuiHostBridge.cpp
      DmuiRenderingView.h
      DmuiRenderingView.cpp
      DmuiCatalogView.h
      DmuiCatalogView.cpp
      DmuiGeneratorView.h
      DmuiGeneratorView.cpp
      DmuiDiagnosticsView.h
      DmuiDiagnosticsView.cpp
      DmuiStrings.h
      DmuiStrings.cpp
    Diagnostics/
      FileLogger.h
      FileLogger.cpp
shaders/
  StarSplat.vert.hlsl
  StarSplat.pixel.hlsl
  StarMotion.pixel.hlsl
  SoftPrefilter.hlsl
  BlurX.hlsl
  BlurY.hlsl
  SoftComposite.hlsl
  ShaderLayout.hlsli
tests/
  Core.Tests/
  Application.Tests/
  Infrastructure.Tests/
assets/
  config/
    default.recipe.json
    recipe.schema.json
    settings.schema.json
  catalogs/
    RealSky.bin
  translations/
    StarrySkies_en.txt
references/
  README.md
docs/
  guides/
  plans/
  HANDOFF.md
  PROGRESS_LOG.md
.flybywire/
  active/
  finished/
  archive/
  knowledge/
  indices/
build/
dist/
CMakeLists.txt
CMakePresets.json
vcpkg.json
.gitignore
LICENSE
DATA_LICENSE.txt
THIRD_PARTY_NOTICES.md
CHANGELOG.md
README.md
AGENTS.md
```

### File-to-responsibility map

| File Path | Contains | Responsibility |
|---|---|---|
| `src/main.cpp` | `PluginEntry`, `PluginMetadata` | F4SE exports, Query/Load/Version, and lifecycle initialization |
| `src/Composition.cpp` | `Composition` | Constructs concrete dependencies |
| `src/Composition.h` | Composition declaration | Declares the composition initialization entry |
| `src/AppConfig.h` | Named constants | Versions, paths, descriptors, build configuration |
| `src/Core/Catalog/Catalog.h` | `Catalog` | Catalog aggregate |
| `src/Core/Catalog/CatalogMetadata.h` | `CatalogMetadata` | Catalog metadata model |
| `src/Core/Catalog/StarRecord.h` | `StarRecord` | Star record model |
| `src/Core/Catalog/CatalogValidator.h/.cpp` | `CatalogValidator` | Catalog invariant enforcement |
| `src/Core/Catalog/CatalogRotation.h/.cpp` | `CatalogRotation` | Ordered direction rotation |
| `src/Core/Rendering/RenderSettings.h` | `RenderSettings` | Rendering settings model |
| `src/Core/Rendering/RenderSettingsValidator.h/.cpp` | `RenderSettingsValidator` | Rendering invariant enforcement |
| `src/Core/Rendering/StarProjection.h/.cpp` | `StarProjection` | Screen-space PSF projection |
| `src/Core/Rendering/MotionVectorProjection.h/.cpp` | `MotionVectorProjection` | Current/previous motion deltas |
| `src/Core/Generation/GenerationRecipe.h` | `GenerationRecipe` | Recipe model |
| `src/Core/Generation/RecipeValidator.h/.cpp` | `RecipeValidator` | Recipe invariant enforcement |
| `src/Core/State/RendererState.h` | `RendererStateMachine` | Renderer transitions |
| `src/Core/State/CatalogState.h` | `CatalogLoadState` | Catalog load states |
| `src/Core/State/GenerationState.h` | `GenerationStateMachine` | Generation publication states |
| `src/Application/Catalog/ICatalogRepository.h` | `ICatalogRepository` | Catalog persistence boundary |
| `src/Application/Catalog/CatalogLoader.h/.cpp` | `CatalogLoader` | Valid catalog publication |
| `src/Application/Catalog/CatalogSaver.h/.cpp` | `CatalogSaver` | Catalog snapshot persistence |
| `src/Application/Settings/ISettingsRepository.h` | `ISettingsRepository` | Settings persistence boundary |
| `src/Application/Settings/SettingsService.h/.cpp` | `SettingsService` | Settings lifecycle |
| `src/Application/Rendering/IRenderBackend.h` | `IRenderBackend` | Render backend boundary |
| `src/Application/Rendering/IRenderThread.h` | `IRenderThread` | Render-thread boundary |
| `src/Application/Rendering/RenderSession.h/.cpp` | `RenderSession` | Eligible-frame rendering |
| `src/Application/Generation/IGenerationExecutor.h` | `IGenerationExecutor` | Background execution boundary |
| `src/Application/Generation/GenerationJobQueue.h/.cpp` | `GenerationJobQueue` | Newest-request-wins jobs |
| `src/Application/Presentation/IUiPreview.h` | `IUiPreview` | Preview presentation boundary |
| `src/Application/Presentation/IErrorPresenter.h` | `IErrorPresenter` | Error presentation boundary |
| `src/Application/Presentation/RenderingPresenter.h/.cpp` | `RenderingPresenter` | Rendering UI state |
| `src/Application/Presentation/GeneratorPresenter.h/.cpp` | `GeneratorPresenter` | Generator UI workflows |
| `src/Application/Presentation/CatalogBrowserPresenter.h/.cpp` | `CatalogBrowserPresenter` | Catalog browser workflows |
| `src/Application/Diagnostics/IDiagnosticsSink.h` | `IDiagnosticsSink` | Diagnostics output boundary |
| `src/Application/Diagnostics/DiagnosticsService.h/.cpp` | `DiagnosticsService` | Diagnostic publication |
| `src/Application/Persistence/IFileSystem.h` | `IFileSystem` | Filesystem boundary |
| `src/Application/Persistence/IAtomicFileWriter.h` | `IAtomicFileWriter` | Atomic-write boundary |
| `src/Application/Persistence/IClock.h` | `IClock` | Monotonic-time boundary |
| `src/Infrastructure/F4SE/RuntimeSupport.h/.cpp` | `RuntimeSupport` | Runtime support gating |
| `src/Infrastructure/F4SE/StarRenderHook.h/.cpp` | `StarRenderHook` | Type-5 dispatch interception |
| `src/Infrastructure/F4SE/EngineFrameReader.h/.cpp` | `EngineFrameReader` | Engine frame-state reading |
| `src/Infrastructure/Rendering/D3D11StarRenderer.h/.cpp` | `D3D11StarRenderer` | Catalog rendering |
| `src/Infrastructure/Rendering/D3D11StateScope.h/.cpp` | `D3D11StateScope` | D3D state restoration |
| `src/Infrastructure/Catalog/StrcCatalogRepository.h/.cpp` | `StrcCatalogRepository` | STRC persistence |
| `src/Infrastructure/Persistence/JsonSettingsRepository.h/.cpp` | `JsonSettingsRepository` | Settings persistence |
| `src/Infrastructure/Persistence/JsonRecipeRepository.h/.cpp` | `JsonRecipeRepository` | Recipe persistence |
| `src/Infrastructure/Persistence/WindowsFileSystem.h/.cpp` | `WindowsFileSystem` | Canonical filesystem operations |
| `src/Infrastructure/Persistence/AtomicFileWriter.h/.cpp` | `AtomicFileWriter` | Atomic replacement |
| `src/Infrastructure/Persistence/MonotonicClock.h/.cpp` | `MonotonicClock` | Monotonic time |
| `src/Infrastructure/Generation/StandardGenerationExecutor.h/.cpp` | `StandardGenerationExecutor` | Background generation |
| `src/Infrastructure/UI/DmuiHostBridge.h/.cpp` | `DmuiHostBridge` | DMUI readiness |
| `src/Infrastructure/UI/DmuiRenderingView.h/.cpp` | `DmuiRenderingView` | Rendering page |
| `src/Infrastructure/UI/DmuiCatalogView.h/.cpp` | `DmuiCatalogView` | Catalog browser |
| `src/Infrastructure/UI/DmuiGeneratorView.h/.cpp` | `DmuiGeneratorView` | Generator workspace |
| `src/Infrastructure/UI/DmuiDiagnosticsView.h/.cpp` | `DmuiDiagnosticsView` | Diagnostics page |
| `src/Infrastructure/UI/DmuiStrings.h/.cpp` | `DmuiStrings` | Translation inventory |
| `src/Infrastructure/Diagnostics/FileLogger.h/.cpp` | `FileLogger` | Structured log output |
| `shaders/StarSplat.vert.hlsl` | Splat vertex shader | PSF geometry and current/previous projection |
| `shaders/StarSplat.pixel.hlsl` | Splat pixel shader | Gaussian color and alpha |
| `shaders/StarMotion.pixel.hlsl` | Motion pixel shader | R16G16 motion-vector output |
| `shaders/SoftPrefilter.hlsl` | Bloom prefilter | Custom bloom threshold/downsample |
| `shaders/BlurX.hlsl` | Horizontal blur | Custom bloom horizontal pass |
| `shaders/BlurY.hlsl` | Vertical blur | Custom bloom vertical pass |
| `shaders/SoftComposite.hlsl` | Soft composite | Linear star/bloom composition |
| `shaders/ShaderLayout.hlsli` | Shared shader layout | GPU data/constants shared by shaders |

`references/README.md` documents read-only external evidence without importing it into dependency direction. Tests mirror `Core`, `Application`, and `Infrastructure` public interfaces. No concrete infrastructure is instantiated outside `Composition.cpp`.

---

## 8. Dependencies & Error Handling (Step 7 Output)

### External Dependencies

| Library / API | Version | Purpose | Risk Level |
|---|---|---|---|
| Fallout 4 OG | 1.10.163 | MVP engine target | High: native hook correctness |
| Fallout 4 AE | 1.11.240 | Later engine target | High: independent mapping required |
| F4SE | OG 0.6.x / AE 0.7.x | Plugin lifecycle | Medium: exact matching required |
| Address Library | Matching game database | Address resolution | High: invalid IDs can terminate |
| CommonLibF4 AV | Candidate `e337150ac993daaa9d089fcddf7a6ce9a6bad42f` | Native interfaces/hooks | High: metadata/runtime pitfalls |
| TheStars | Later stable full-commit pin | Catalog/render/generator code | Medium: active upstream changes |
| DMUI API | `acabd633c9d3b9c774247c635b6fe2a22f9807ea`, ABI 2.2 | Optional UI | Medium: ABI/readiness/file-picker limits |
| D3D11 | Engine immediate context | Rendering | High: shared state/lifetime |
| CMake | 4.3+ | Build configuration | Low |
| fmt/spdlog | Pinned baseline | AV logging | Low |
| nlohmann/json | 3.12.0 | JSON persistence | Low |
| MSVC or clang-cl | VS18 2026 or compatible | C++23 compilation | Low |
| Community Shaders | Recorded during compatibility tests | Optional interaction | Medium: binding-stage changes |
| FSR/DLSS | Recorded during compatibility tests | Optional upscaling | Medium: subpixel/motion sensitivity |

### Error Handling Strategy

| Failure Scenario | Detection | Response | User Notification |
|---|---|---|---|
| Unsupported runtime | Runtime version check | No hooks; enter `UnsupportedRuntime` | Log and DMUI diagnostic if available |
| Missing/invalid RealSky | Repository decode/validation failure | Enter vanilla fallback | `error.realSkyMissing` and log |
| Renderer/device failure | HRESULT/device state | Destroy failed renderer and enter vanilla fallback | `error.deviceRemoved` and log |
| Invalid settings | Schema/range/cross-field validation | Preserve last-valid state | Field-specific error |
| Unknown future schema | Version check | Preserve file without overwrite | Warning diagnostic |
| Known schema migration | Version check | Create `.bak`, then migrate | Migration diagnostic |
| Invalid recipe | Schema/algorithm/cross-field validation | Keep current recipe/catalog | Field-specific error |
| Save failure | Atomic write/flush/replace failure | Preserve active data and report failure | Path-specific save error |
| Generation supersession | New job ID | Cancel older job and suppress late publication | Current job state only |
| Protected deletion/overwrite | Protection/path check | Refuse operation | Confirmation/error message |
| DMUI missing/ABI mismatch | Discovery/negotiation | Disable custom UI only | File-based configuration notice |
| CS/upscaler interaction | Capture/runtime observation | Preserve baseline and document status | Compatibility matrix |

### Logging
- Target: plain-text log under the confirmed Starry Skies Documents directory and DMUI diagnostics when available.
- Level: error, warning, info; debug only for developer builds or opt-in diagnostics.
- Format: timestamp, severity, component, event, and structured path/field/platform code when applicable.
- Hot path: bounded snapshots only; no formatting, file flushing, JSON work, or unbounded messages in the hook.

---

## 9. Milestones (Step 8 Output)

| # | Milestone | Components Implemented | Verification Method | Success Criteria | PlanImplementation Chunk Group |
|---|---|---|---|---|---|
| 1 | Skeleton and loader metadata | Entry point, composition, plugin metadata, layered empty interfaces, build config | Configure, compile, link, inspect COFF/VersionData | Build/export/metadata checks pass; runtime version-log inspection remains a separate in-game criterion | G1 |
| 2 | Core state and validation | Catalog/settings/recipe models, validators, rotation/projection/state rules | Core unit tests | Valid, invalid, cross-field, and deterministic cases pass | G2 |
| 3 | Persistence round-trips | STRC/JSON repositories, atomic writer, filesystem abstractions | Repository and fault-injection tests | RealSky loads; settings/recipes/catalogs round-trip; failed writes preserve data | G3 |
| 4 | OG vanilla pass-through hook | Runtime support, star hook, frame reader, state scope | OG loader/runtime and matched capture | Only type-5 passes are identified; vanilla output and state remain unchanged | G4 |
| 5 | OG basic catalog renderer | Render session, D3D renderer, linear splats, depth, motion vectors | OG in-game and matched captures | RealSky renders once with correct orientation/color/depth/motion and no double-draw | G5 |
| 6 | MVP fallback and diagnostics | Fallback states, diagnostics sink, Game bloom, packaging | Failure tests, captures, artistic review, archive audit | `0.1.0` MVP gates pass; failures use vanilla and metrics/docs are present | G6 |
| 7 | Settings and bloom modes | Settings service/UI, second injection, Custom/Off bloom | UI/persistence and matched bloom captures | Settings persist; Game/Custom/Off do not double-bloom | G7 |
| 8 | Generator and catalog workflows | Job queue, presenters/views, recipes, preview/revert | Deterministic parity, worker, UI, filesystem tests | All 21 fields work; newest wins; catalogs/recipes save safely | G8 |
| 9 | AE and compatibility verification | AE mapping, runtime matrix, CS/upscaler documentation | AE in-game/captures and compatibility matrix | OG/AE functionality is verified and compatibility status is documented for `1.0.0` | G9 |

Dependencies are acyclic: each milestone depends only on earlier milestones. The approved MVP is complete through G6; G7–G9 are deferred.

---

## 10. Open Questions / Assumptions

- TheStars' exact source pin will be selected after its active optimization work and then frozen and regression-tested.
- Expanded catalog packaging versus download links is deferred until just before Nexus release.
- The Custom/Off second injection site requires capture/native verification before G7.
- DMUI minimum host-version guidance will be based on tested ABI compatibility.
- Intermediate HDR readback may require a different replay setup or an engine-side diagnostic fallback.
- Numeric performance budgets will be selected only after representative in-game measurements.
- The user will perform artistic evaluation. OG is researched before AE, and every Ghidra tab switch requires explicit approval and identity verification.

---

## Plan Checklist (Agent Self-Verification)

- [x] Every entity in Section 2 has a clear identity and lifetime classification.
- [x] Every component in Section 3 has one single-responsibility description.
- [x] Every cross-boundary dependency in Section 5 has an interface in Application.
- [x] Dependency direction (Core ← Application ← Infrastructure) is never violated in Section 7.
- [x] Every pattern in Section 6 has a stated justification matching its "Use When" condition.
- [x] Every milestone in Section 9 has an observable, testable success criterion.
- [x] No God classes, mutable domain globals, or deep inheritance trees are planned.
- [x] The MVP in Section 1.5 is achievable with Milestones 1 through 6 only.
- [x] No implementation code or pseudocode is included.
