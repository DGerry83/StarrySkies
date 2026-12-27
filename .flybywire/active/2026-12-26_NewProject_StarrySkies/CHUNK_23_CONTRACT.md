# Chunk Contract: DMUI Bridge and Strings
## Plan: Starry Skies
## Date: 2026-12-26
## Chunk ID: C23
## Advances Milestone: G7

### Scope
- Add optional Dear Modding UI discovery and raw C ABI lifecycle.
- Supply the approved English string source and host-independent UI readiness behavior.

### Inputs (must exist before starting)
- C19 diagnostics, C20 MVP and 169-string translation asset, C21 settings, DMUI API pin `acabd633c9d3b9c774247c635b6fe2a22f9807ea` ABI 2.2.

### Outputs (must be created/changed)
- `src/Infrastructure/UI/DmuiHostBridge.h/.cpp`.
- `src/Infrastructure/UI/DmuiStrings.h/.cpp`.
- `tests/Infrastructure.Tests/DmuiHostBridgeTests.cpp` with API test doubles and lifecycle cases.

### Constraints
- Resolve only `DearModdingUI.dll` with `GetModuleHandleW` and `DMUI_GetAPI` with `GetProcAddress`. No host-DLL import library, Dear ImGui compilation, or external project edits.
- Registration occurs at F4SE `PostPostLoad`; category/pages are registered before host registration closes. `onHostReady` reflects actual backend readiness.
- Missing host, ABI mismatch, missing exports, null API, registration failure, and partial initialization disable only custom UI and never alter renderer/catalog behavior or hook installation.
- Host callbacks never throw across the C ABI. All concrete API handles are owned by Composition and released/cleared on shutdown. No global host singleton outside Composition's session owner.
- `DmuiStrings` supplies the approved English values for application/rendering/diagnostic controls and matches the generated translation file. Runtime translation loading belongs to DMUI, not a custom filesystem path.
- No CS dependency or custom UI fallback requirement. Settings/catalog work continues with DMUI absent.
- Native-interop checks: no process-global host mutation, no per-frame allocation in draw callbacks, and clear subscription/registration symmetry.

### Verification
- Test host absent/present, null API/exports, supported ABI negotiation, category/page registration before close, onHostReady, callback exception containment, and shutdown cleanup.
- Standard CTest and plugin build pass. C24 supplies the actual rendering page.

### Rollback
- Revert only DMUI bridge/string/test changes. Preserve the verified renderer and fallback path.
