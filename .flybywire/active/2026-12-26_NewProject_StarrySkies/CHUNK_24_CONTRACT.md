# Chunk Contract: Rendering Presenter and View
## Plan: Starry Skies
## Date: 2026-12-26
## Chunk ID: C24
## Advances Milestone: G7

### Scope
- Implement the DMUI rendering-options page and validated immediate settings updates.
- Cover exposure, PSF sizing, bloom ownership/custom controls, extinction/dimming, UI scale, diagnostics, and reset.

### Inputs (must exist before starting)
- C21 settings service, C22 custom/off bloom, C23 DMUI bridge/strings, and the approved rendering content inventory.

### Outputs (must be created/changed)
- `src/Application/Presentation/RenderingPresenter.h/.cpp`.
- `src/Infrastructure/UI/DmuiRenderingView.h/.cpp`.
- `tests/Application.Tests/RenderingPresenterTests.cpp` and `tests/Infrastructure.Tests/DmuiRenderingViewTests.cpp`.

### Constraints
- Presenter holds non-owning `SettingsService&` and exposes snapshot/getters plus validated setters. Application contains no DMUI/D3D/F4SE/Windows types.
- Exposure uses EV [-2,8]. Size mode Angular/Legacy; angular sigma [1,2] arcmin; legacy sigma [0.5,4] px. Bloom Game/Custom/Off; pipeline Classic/SoftHdr; threshold UI [0,10] via `BloomThresholdFromUi`; intensity UI [0,2] via `BloomIntensityFromUi`; extinction/dimming [0,2]. UI scale 100/125/150/200 and detailed GPU diagnostics boolean.
- Every valid edit updates SettingsService immediately and publishes the new RenderSettings to RenderSession through the render-thread callback. Invalid edits preserve the last-valid snapshot and return false.
- ResetDefaults resets RenderSettings while preserving UI/catalog state. No save-game records change.
- View uses raw DMUI ABI controls: exposure/size/sigmas, bloom mode/pipeline/threshold/intensity, extinction/dimming, detailed diagnostics, UI scale, and Reset to Defaults. Custom controls are enabled only for Custom mode. Angular sigma is enabled only for Angular mode and legacy sigma only for Legacy mode.
- View draws current values and enabled state, reports validation errors without throwing across callbacks, and uses the approved strings/translations. Host absence disables only the page.
- `Flush(false)` is invoked periodically outside the render hot path and `Flush(true)` on shutdown. No per-frame allocation in the DMUI draw callback; no callback can bypass settings validation.
- Native-interop checks: no process-global UI state, zero steady-state draw allocation, and clear registration/callback symmetry.

### Verification
- Presenter tests every setter/range/conversion, invalid preservation, reset scope, immediate session publication, and optional warning details.
- View tests control inventory, values, enabled/disabled states, edit dispatch, reset, missing host, and callback containment.
- Standard CTest and plugin build pass. Stop for OG runtime verification of the actual DMUI page and Game/Custom/Off bloom behavior.

### Rollback
- Revert only presenter/view/test changes. Preserve C22 rendering and C21 settings persistence.
