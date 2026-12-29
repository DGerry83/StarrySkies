# Planning Worksheet: OG Loading-Screen First-Star-Pass Crash
## Date: 2026-12-29
## Type: Bugfix
## Related Investigation: [INVESTIGATION_LOG.md](INVESTIGATION_LOG.md)

### Step 1 — Core Entities and State

| Entity | Identity | Attributes | Relationships | Lifetime |
|---|---|---|---|---|
| `StarRenderHook` hook state | One process-global type-5 hook | Original dispatch, installed state, `DiagnosticSink`, `FrameSink`, `FrameReaderOverride`, `DispatchSink`, render-thread pointer | Calls either `FrameReaderOverride` or `EngineFrameReader::Read`; then invokes frame/dispatch sinks | Transient, plugin session |
| `PassThroughDiagnostics` | One Composition diagnostics record | Currently `ReaderStateChecked`, `ReaderStateEqual`, `FrameReported`; fix retains only `FrameReported` | Written during first eligible pass; consumed by `ReportFrame` | Transient, plugin session |
| `StarRenderPassContext` | One intercepted pass/sequence | Pass/shader/property/geometry pointers, technique, sky type, vtables, sequence | Input to frame reader; remains unchanged | Transient, call scope |
| `EngineFrame` | One frame value | Transforms, unjittered matrices, viewport, borrowed target views, fade, validity | Produced by `EngineFrameReader`; consumed by report/dispatch callbacks | Transient, frame/call scope |
| `D3D11StateSnapshot` | One captured pipeline-state value | Owned COM references plus POD state for IA, VS/PS, CB/SRV/samplers, blend/depth/rasterizer, viewport/scissor, RTV/DSV; capture status/counts | `D3D11StateScope` owns one; one-time Composition diagnostic currently owns two and will no longer do so | Transient, capture/scope lifetime |
| VS/PS shader capture | One shader and zero or more class instances per stage | Shader COM pointer, fixed 256-entry class-instance array, returned count | Captured once per stage; restored together; released once | Transient, snapshot lifetime |
| `D3D11StateScope` | One RAII scope per renderer call | Context pointer and one snapshot | Captures on construction; restores/releases on destruction | Transient, render call |
| `D3D11StateStatus` | Value enum | `Success`, `NullContext`, `CapacityExceeded`, `IncompleteCapture` | `IncompleteCapture` remains for viewport/scissor query mismatches; VS/PS pre/fill mismatch cases disappear | Stable public Infrastructure value |

No persistent settings, catalog, UI, or save-game state is involved.

### Step 2 — Behaviors and Responsibilities

| Component | Single-Sentence Responsibility | Command / Query / Both |
|---|---|---|
| `StarRenderHook::ProcessPass` | Routes an eligible engine pass through frame reading and dispatch callbacks. | Command |
| `EngineFrameReader::Read` | Produces an engine-frame value from an eligible pass without mutating D3D state. | Query |
| `ReportFrame` | Emits the one-time frame-validity/target diagnostic. | Query |
| `D3D11StateSnapshot::Capture` | Acquires one restorable snapshot of the supported D3D state subset. | Command |
| `D3D11StateSnapshot::Restore` | Reapplies a captured snapshot to the supplied context. | Command |
| `D3D11StateSnapshot::Release` | Releases every acquired COM reference exactly once and resets snapshot values. | Command |
| `D3D11StateSnapshot::Compare` | Determines whether two successful snapshots contain equal supported state. | Query |
| `D3D11StateScope` | Restores the prior D3D state when a renderer scope exits. | Command |
| `D3D11StarRenderer` / `D3D11SmoothBloomPipeline` | Preserve their existing rendering behavior through the shared state scope. | Command |

### Step 3 — Data Flow

Current crashing path:

```text
OG type-5 dispatch
  --StarRenderPassContext--> StarRenderHook::ProcessPass
  --FirstEligible--> ReportDiagnostic / StarrySkies.log
  --context--> ReadFrameWithStateCheck
  --ID3D11DeviceContext*--> before.Capture + EngineFrameReader::Read + after.Capture
  --COM refs--> before/after destructors
  --invalid VS class-instance vtable--> ACCESS_VIOLATION at RVA 0x18401
```

Fixed frame-read path:

```text
OG/AE type-5 dispatch
  --StarRenderPassContext--> StarRenderHook::ProcessPass
  --null FrameReaderOverride--> EngineFrameReader::Read
  --EngineFrame--> ReportFrame + RenderCatalog
  --RenderMetrics / fallback--> StarRenderHook::ProcessPass
```

Fixed production state-scope path:

```text
ID3D11DeviceContext
  --one VSGetShader(shader, fixed class array, in/out count)--> VsShader_ + VsClassInstances_
  --one PSGetShader(shader, fixed class array, in/out count)--> PsShader_ + PsClassInstances_
  --other supported Get calls--> D3D11StateSnapshot
  --renderer work--> engine render targets
  --scope exit--> Restore(snapshot) -> Release(all acquired refs exactly once)
```

Failure path:

```text
Any Capture failure
  -> Release(all partially acquired COM refs)
  -> Captured_=false + failure status
  -> D3D11StateScope destructor performs no partial Restore
  -> caller preserves existing fallback behavior
```

No event bus, persistence, or asynchronous handoff is needed.

### Step 4 — Boundaries and Interfaces

| Interface | Defined In | Implemented By | Consumed By | Purpose |
|---|---|---|---|---|
| `FrameReaderFunction` / `StarRenderHook::SetCallbacks` | `src/Infrastructure/F4SE/StarRenderHook.h` | `EngineFrameReader::Read` when override is null | `StarRenderHook::ProcessPass` | Selects the default engine-frame query without a Composition D3D diagnostic wrapper. |
| `EngineFrameReader::Read` | `src/Infrastructure/F4SE/EngineFrameReader.{h,cpp}` | Concrete Infrastructure reader | StarRenderHook / Composition tests | Reads camera, sky, and logical targets while preserving D3D state. |
| `D3D11StateSnapshot` | `src/Infrastructure/Rendering/D3D11StateScope.{h,cpp}` | Concrete Infrastructure value | `D3D11StateScope`, focused tests | Owns captured state and acquired COM references. |
| `D3D11StateScope` | `src/Infrastructure/Rendering/D3D11StateScope.{h,cpp}` | Concrete Infrastructure RAII scope | Star renderer and Smooth bloom | Restores state on renderer exit. |
| `IRenderBackend` | `src/Application/Rendering/IRenderBackend.h` | `D3D11StarRenderer` | `RenderSession` | Unchanged application rendering boundary. |

### Layering Check

- [x] Core imports nothing from Application or Infrastructure; no Core file changes.
- [x] Application imports from Core only; no Application file changes.
- [x] Infrastructure contains all D3D/F4SE/Windows changes.
- [x] No public interface, callback signature, snapshot field layout, schema, or persistent-data change.
- [x] `src/Composition.cpp` remains the concrete construction/registration site.
