# Starry Skies — Architecture Justification

## 1. Patterns and why each applies

- **Plugin architecture:** Starry Skies is an F4SE-hosted plugin with explicit load, initialization, active, fallback, and unsupported-runtime behavior. This does not add a public third-party extension API.
- **State machines:** Renderer, catalog, generator, and DMUI have distinct user-visible modes and transitions confirmed in Phase 3.
- **Repository:** STRC catalogs, JSON settings, and JSON recipes have real load/save/query/delete and test-substitution requirements.
- **Pipeline:** Catalog decoding → validation → publication → GPU upload and star rendering → optional custom bloom → composite are ordered processes with well-defined stages.
- **MVP:** Settings and generator UIs have enough state and input mediation to require testable presenters and passive DMUI views.

No ECS is needed because catalogs are homogeneous records rather than mixed-component entities. No internal event bus is needed because control flow is direct except for external F4SE/DMUI callbacks. No command history, singleton service container, or generic factory framework is justified.

## 2. Layer ownership

### Core

Catalog/star records, catalog metadata, rendering and generation settings, validation, procedural algorithms, rotation/PSF/projection/motion-vector math, and state-transition rules. TheStars Core already supplies several of these with no third-party dependency. Core contains no F4SE, D3D, DMUI, Windows file, or Address Library types.

### Application

Catalog/settings use cases, render-session orchestration, generation job control, diagnostics, MVP presenters, and narrow service interfaces for rendering, persistence, threading, clocks, and diagnostics. Application depends only on Core and its own abstractions.

### Infrastructure

F4SE entry/metadata/hooks, D3D11 renderer and state scopes, DMUI views, STRC/JSON repositories, Windows filesystem/atomic persistence, Address Library resolution, logging, and the composition root. Infrastructure depends on Core + Application and implements Application interfaces.

## 3. Dependency rules

- Core imports no Application or Infrastructure code.
- Application imports Core only; external capabilities enter through its own interfaces.
- Infrastructure imports Core and Application and supplies concrete implementations.
- DMUI/D3D/F4SE types do not cross into Application or Core.
- `Composition.cpp` is the only concrete-infrastructure construction site. F4SE callbacks delegate to the entry-point-owned composition root rather than a service locator.

## 4. Anti-pattern controls

- Split engine hook adapter, frame/current-previous transform translation, splat renderer, custom bloom, and D3D state restoration to avoid a renderer god class.
- Keep catalog validation and rotation rules with domain models instead of anemic records plus scattered procedural logic.
- Use direct calls for sequential work; use job queues only for real background generation.
- Keep settings declarative with descriptors and validation instead of magic numbers or duplicated UI ranges.
- Measure before optimizing and keep the initial integration as simple as the evidence permits.
- Keep TheStars, DMUI, F4SE, D3D, and filesystem types behind narrow adapters to avoid leaky abstractions and feature envy.
- Document entry-point ownership explicitly and avoid mutable domain globals, process-global DLL/path changes, and unscoped native state changes.

## 5. Next workflow

This is a greenfield project. After `DESIGN_SPEC.md` is synthesized and approved, return to `ProjectBootstrap.md` for the implementation plan and buildable skeleton.
