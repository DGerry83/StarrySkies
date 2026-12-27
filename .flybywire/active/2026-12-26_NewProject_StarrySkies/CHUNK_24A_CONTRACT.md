# Chunk Contract: Simplify Rendering to Game Bloom
## Date: 2026-12-26
## Chunk ID: C24A
## Advances Milestone: G7 runtime revision

### Scope
- Remove Custom/Off bloom rendering, the second bloom injection hook, custom bloom shaders/pipeline/tests, and their UI controls.
- Remove UI scale, extinction, dimming, and detailed GPU diagnostics controls from the rendering page.
- Retain exposure, Angular/Legacy PSF sizing, Game bloom, and Reset to Defaults.

### Outputs
- Update CMake, Composition, render hook/frame context, star renderer, RenderingPresenter, DmuiRenderingView, and focused tests.
- Delete only C22-owned custom bloom implementation/shader/test files.
- Keep settings JSON backward compatible by retaining legacy fields in the persistence model, but normalize any loaded legacy Custom/Off mode to Game so users are never stranded on an unsupported path.

### Constraints
- Preserve the verified pre-extraction Game renderer, catalog loading, vanilla fallback, motion/depth behavior, DMUI registration, immediate exposure/PSF publication, settings debounce worker, and 169-string asset.
- Do not modify generator/G8 files, external dependencies, or translation assets.
- No new UI controls. No Custom/Off pipeline remnants in production render paths.
- No commits/pushes by the child.

### Verification
- Standard MSVC build and complete CTest pass.
- Rendering tests confirm removed controls cannot be drawn or dispatched, exposure/PSF/reset still work, and legacy saved Custom/Off loads as Game.
- Deployed runtime remains for parent to stage after G8 or an intermediate verified checkpoint.
