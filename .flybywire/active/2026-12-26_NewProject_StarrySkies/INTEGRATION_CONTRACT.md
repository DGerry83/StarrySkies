# Integration Contract: Starry Skies
## Date: 2026-12-26
## Chunk Map Reference: `CHUNK_MAP.md`

### Execution Order

| Order | Chunk ID | Name | Why This Position | Parallel Group |
|-------|----------|------|-------------------|----------------|
| 1 | C01 | Native skeleton and metadata | Verifies build/loader foundation; already built | - |
| 2 | C02–C07 | Core models, validation, projection, recipes, states | Independent Core units after G1 | A |
| 3 | C08 | Filesystem, atomic writer, clock | Persistence primitives required by repositories | - |
| 4 | C09–C11 | STRC/settings/recipe repositories | Independent formats after Core and C08 | A |
| 5 | C12 | Catalog load/save workflows | Consumes validated repositories and last-valid state | - |
| 6 | C13 | Runtime support gate | G4 starts only after G3 | - |
| 7 | C14 | OG type-5 hook and frame reader | High-risk native candidate needs isolated proof | - |
| 8 | C15 | D3D state scope and pass-through proof | Confirms C14 has no rendering/state side effects | - |
| 9 | C16 | Basic D3D catalog renderer | Uses verified frame/state contract and Core math | - |
| 10 | C17 | Render session and thread contract | Connects backend to eligible engine passes | - |
| 11 | C18 | RealSky rendering integration | End-to-end catalog publication and capture proof | - |
| 12 | C19 | Fallback and diagnostics | Publishes verified renderer state and metrics | - |
| 13 | C20 | MVP verification and packaging | G6 completes the `0.1.0` baseline | - |
| 14 | C21–C23 | Settings service and DMUI bridge | Independent after MVP | A |
| 15 | C24/C24A | Rendering presenter/view and Game-only simplification | Consumes settings and DMUI; custom bloom removed after runtime review | - |
| 16 | C25 | Generation queue and executor | Background generation starts after settings proof | - |
| 17 | C26–C27 | Generator preview and catalog browser | Independent presenters/views after C25 and C23 | A |
| 18 | C28 | Full generator view and workflows | Connects all generator components | - |
| 19 | C29 | Generator parity and persistence verification | G8 acceptance gate | - |
| 20 | C30 | AE mapping and runtime verification | Separate AE tab/evidence after G8 | - |
| 21 | C31 | Compatibility and final release audit | Final coverage, compatibility, package/source audit | - |

Parallel groups contain no hard intra-group dependencies and own disjoint files. A group completes only after every member passes its contract verification. High-risk chunks always receive an individual checkpoint, even when grouped.

### Stub / Scaffolding List

| Stub | Location | Replaced By | Remove In |
|---|---|---|---|
| C14 vanilla-pass-through star hook | `src/Infrastructure/F4SE/StarRenderHook.*` | Real type-5 catalog rendering in C16 while preserving identification/state scope | C16 |
| Metadata-only empty Application interfaces | `src/Application/**/I*.h` created with their milestones | Concrete Infrastructure implementations in the same milestone | Not scaffolding; retained as production interfaces |
| Vanilla fallback state | `src/Core/State/RendererState.h` | No replacement; required production fallback on every failure | Never remove |
| Default RealSky/catalog data | `assets/catalogs/RealSky.bin` | No placeholder; final HYG-attributed asset | Never remove |

No fake catalog, mock renderer, runtime download, temporary hook, or placeholder asset is allowed. Test doubles are permitted only inside test projects and never deploy to `dist/` or the game.

### Inter-Chunk Contracts (Locked)

| Contract Element | Definition | Owner | Consumers |
|---|---|---|---|
| `Catalog` aggregate | Runtime `CatalogId`, metadata, ordered `StarRecord` entries, optional canonical source path | C02 | C09, C12, C16–C18, C26–C28 |
| `CatalogMetadata` | Display name, origin, protection/procedural flags, Euler rotation, creation timestamp, generation metadata | C02 | All catalog consumers |
| `StarRecord` | Origin-qualified ID, unit direction, magnitude, linear RGB, optional distance/temperature/spectral/hero data | C02 | C09, C12, C16 |
| `CatalogRotation` | X then Y then Z active right-handed Euler rotation, followed by the FO4 sky transform | C03 | C05, C16 |
| `RenderSettings` | EV, size mode, angular/legacy sigma; legacy bloom/extinction fields persist for compatibility while runtime remains Game-only | C04/C24A | C10, C16, C21–C24 |
| `GenerationRecipe` | Schema v1, algorithm v1, seed, all 21 editable generation fields | C06 | C11, C25, C26, C28 |
| Renderer states | `Initializing`, `Active`, `VanillaFallback`, `UnsupportedRuntime` | C07 | C13–C20, C30 |
| Catalog states | `Loading`, `Ready`, `Failed`, with previous ready catalog retained | C07/C12 | C12, C16–C18, C26–C28 |
| Generation states | `Idle`, `Generating`, `Cancelling`, `Saving`, `Error`, with newest-request-wins publication | C07/C25 | C25–C29 |
| `Result<T>` | Value or structured error with code, message, optional path/field/platform code/source line | C08 | All repositories and application services |
| `ICatalogRepository` | `Load`, `Save`, `Enumerate`, `Delete` returning `Result` types | C09 | C12, C16–C18, C27 |
| `ISettingsRepository` | `Load`, `Save`, `Backup` for versioned settings | C10 | C21 |
| `IRecipeRepository` | `Load`, `Save` for TheStars-compatible recipes | C11 | C26, C28 |
| `IFileSystem` | Existence, directory classification/creation, canonical paths, eligible deletion | C08 | Repositories and browser |
| `IAtomicFileWriter` | `WriteAtomic` with flush/close before replacement | C08 | C09–C12 |
| `IClock` | Monotonic milliseconds | C08 | Settings debounce, jobs, diagnostics |
| `StarRenderPassContext` | Engine shader/property/geometry/technique/sky object type plus frame sequence | C14 | C15, C17 |
| `EngineFrame` | Current/previous sky transforms, projection, viewport, non-owning target snapshot | C14 | C16, C17 |
| `RenderTargetSnapshot` | Non-owning scene/motion/depth view pointers and dimensions, valid only for one hook call | C14 | C15–C17, C22 |
| `D3D11StateScope` | Captures/restores every modified context state on every exit | C15 | C16–C18, C22 |
| `IRenderBackend` | `UploadCatalog`, `Resize`, `Render`, `ReadStatistics`, `Shutdown` returning `Result` or snapshots | C16 | C17, C18, C22, C28 |
| `IRenderThread` | `IsRenderThread`, bounded `Invoke`, `Reject` | C17 | Catalog and generation publication |
| `IGenerationExecutor` | `Start(jobId, recipe, callback)`, `Cancel`, `Shutdown`; queue `Pump()` delivers newest successful catalog | C25 | C26–C29 |
| `IDiagnosticsSink` | `Publish` accepts bounded, validity-tagged snapshots | C19 | C20, C23, C30–C31 |
| `IUiPreview` | `ShowPreview`, `RevertPreview`, `ShowProgress` without DMUI types | C26 | C28 |
| `IErrorPresenter` | `Notify` reports structured error without throwing across host callbacks | C23 | Application workflows |
| OG candidate hook | `0x14287ede0`, only after exact bytes/calling shape/thread/no-op verification | C14 | C15; may be rejected before C16 |
| Preview handoff | Mutex-protected latest Show/Revert request consumed once on the engine render thread | C26/C28 | C28–C29 |
| Loader metadata | Query + Load + Version, explicit OG 1.10.163 and AE 1.11.240, no Preload, NG disabled | C01 | C13, C30 |
| Settings schema | Version 1 JSON with rendering/UI/diagnostics/active path/current recipe | C10 | C21 |
| Recipe schema | TheStars schema v1 / algorithm v1 | C11 | C25–C29 |
| Motion-vector convention | Current-minus-previous projected XY scaled by `(-0.5,+0.5)` in `R16G16_FLOAT` | C05/C16 | C18, C22, C30 |
| Bloom ownership | Game bloom only before extraction; Custom/Off pipeline and second injection removed by C24A | C16/C24A | C18, C24 |
| File roots | Built-in assets read-only; writes only under confirmed Starry Skies Documents settings/catalog/log paths | C08–C12 | All persistence/UI |

### Native Interop and Hot-Path Requirements

- **Process-global state:** No DLL search path, environment variable, current-directory, registry, or global OS-hook changes. Engine code hooks are intentional permanent-for-session changes only after verification; record every site and consider CS coexistence.
- **Hot-path allocation:** Zero by default. Any unavoidable allocation must be justified in the chunk contract and measured. Catalog/JSON/UI/logging work stays outside the render hook.
- **Resource symmetry:** Every D3D object, COM pointer, native handle, subscription, worker, and temporary file names success and every partial-failure release path before implementation is accepted.
- **Threading:** All GPU/render-resource calls use the engine immediate-context owner thread. Background work never touches that context.
- **State:** Depth and motion vectors are mandatory. Every modified D3D state is restored on every exit path.
- **Fallback:** Unsupported runtime, missing/invalid required catalog, and device/renderer failure use vanilla stars. No second device is created.

### Build/Test Sequence

| After Chunk | Verification |
|---|---|
| C01 | Build and `tools/verify_plugin.py` pass; Query + Load + Version and OG/AE metadata verified |
| C02–C07 | Core unit tests cover valid/invalid/cross-field/projection/rotation/state cases |
| C08 | Atomic-write, canonical-path, failure-preservation, and monotonic-clock tests pass |
| C09–C11 | STRC/settings/recipe round-trips, schema rejection, and last-valid tests pass |
| C12 | Catalog publication/save preserves previous ready data and metadata |
| C13 | Unsupported versions reject without hooks; supported OG initialization passes |
| C14 | Candidate identity/calling shape/thread and type-5 eligibility are verified |
| C15 | Vanilla capture and D3D state are unchanged after pass-through |
| C16 | Linear splat shader, depth, and motion-vector tests pass |
| C17 | Render-thread and backend contracts reject invalid execution/state |
| C18 | RealSky renders once with correct orientation/color/depth/motion and no double-draw |
| C19 | Fallback and bounded diagnostic publication tests pass |
| C20 | MVP captures, failure matrix, artistic review, performance log, and package audit pass |
| C21 | Settings apply/debounce/migrate/preserve correctly |
| C24A | Game-only rendering UI and legacy Custom/Off→Game migration pass; custom pipeline/hook absent |
| C23 | DMUI discovery/ABI/readiness/missing-host behavior and string inventory pass |
| C24 | Rendering UI edits and persistence work with/without DMUI |
| C25 | Newest generation wins and late/cancelled results never publish |
| C26 | Preview/revert and recipe persistence preserve previous catalog |
| C27 | Browser roots, protection, overwrite/delete, and save-location rules pass |
| C28 | Full generator UI produces valid catalogs and reports progress/errors |
| C29 | All 21 fields plus algorithm metadata pass deterministic parity and filesystem/worker tests |
| C30 | AE in-game/capture verification matches the OG feature contract |
| C31 | Final build, plan coverage, CS/upscaler matrix, notices, source, and clean-install audits pass |

### Rollback Plan

- Keep a Git checkpoint before every chunk; do not use reset/rebase.
- If a chunk fails verification, revert only that chunk's uncommitted files with normal file edits and preserve completed chunks.
- If C14 identity or no-op verification fails, remove only the candidate hook and return to native evidence collection. Do not start C16 until the candidate is re-verified or the documented D3D fallback is separately approved.
- If C22's second injection cannot be verified, stop that chunk and retain Game-only behavior. Do not ship double bloom or an unverified hook.
- If C30 cannot verify AE, keep AE unsupported in metadata/documentation and do not claim `1.0.0` compatibility.
- If a downstream chunk exposes an upstream defect, stop the sequence, document the impediment, patch only the implicated upstream files, and re-run all dependent gates.
- Restore temporary test doubles/scaffolding to the last verified state before retrying. No completed user work is deleted.

### Implementation Gate to Freeze Before Phase 3

- G1: `PLAN_DIGEST.md` and `CHUNK_MAP.md` match the actual plan and this contract.
- G2: Every `CHUNK_*_CONTRACT.md` defines inputs, outputs, owned files, verification, and rollback.
- G3: Every implemented chunk builds with zero errors and has its required focused checks.
- G4: Full integration build passes after C14 pass-through behavior is replaced by C16 and no test scaffolding remains.
- G5: Final audit confirms every plan section is implemented or explicitly deferred with evidence.
