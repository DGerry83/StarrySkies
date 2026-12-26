# Chunk Contract: Basic D3D Catalog Renderer
## Plan: Starry Skies
## Date: 2026-12-26
## Chunk ID: C16
## Advances Milestone: G5

### Scope
- Add a project-owned, instanced Gaussian-splat renderer on the engine's existing D3D11 immediate context.
- Render linear HDR scene color and alpha-weighted motion in one MRT draw with skyline depth testing and engine color/fade.
- Define the final Application `IRenderBackend` boundary and opaque Application frame types; D3D casts remain Infrastructure-only.
- Compile embedded project shaders at build time and verify them on real WARP.

### Inputs (must exist before starting)
- G4 verified hook, C15 state scope, C03 rotation, C04 settings, C05 projection/motion, and pinned TheStars `1993eafb5f930ba3b36c513d7a7cae8932992e40` shader/layout evidence.
- `C15_RUNTIME_EVIDENCE.md`: `SRC_ALPHA + ONE`, `LESS_EQUAL` with writes off, `R11G11B10_FLOAT` scene and `R16G16_FLOAT` motion.
- Parent-added `Application/Rendering/RenderFrame.h` and current/previous unjittered view-projection/color-fade reads in `EngineFrameReader`.

### Outputs (must be created/changed)
- `src/Application/Rendering/IRenderBackend.h` with `RenderMetrics`, `DiagnosticsSnapshot`, and the plan's Upload/Resize/Render/ReadStatistics/Shutdown methods.
- `src/Infrastructure/Rendering/D3D11StarRenderer.h/.cpp`.
- `shaders/ShaderLayout.hlsli`, `StarSplat.vert.hlsl`, `StarSplat.pixel.hlsl`, and `StarMotion.pixel.hlsl` (motion helper included by the single MRT pixel shader, not a second draw).
- `tests/Infrastructure.Tests/D3D11StarRendererTests.cpp`.
- Parent-owned CMake shader generation, `RenderFrame.h`, and EngineFrameReader changes are excluded from the implementation agent's edit scope.

### Constraints
- No TheStars `D3D11Renderer`, second device/swapchain, private HDR/bloom target, runtime shader compilation, TheStars composite/ACES/sRGB, CPU visible-star loop, or per-frame catalog upload. Only Game bloom in C16.
- Create persistent VS/PS, one dynamic constant buffer, additive blend (`SRC_ALPHA`, `ONE`), depth (`LESS_EQUAL`, write zero), and rasterizer (`CULL_NONE`, depth clip on) resources at initialization. Bind shaders with null class instances and restore all context state through C15's `D3D11StateScope`.
- Before drawing, reject non-null GS/HS/DS with immediate Get/Release and return vanilla; C15 intentionally does not capture those stages. Do not touch CS/UAV/SO/predication.
- GPU `StarData` is exactly 48 bytes with the pinned field offsets. Map Starry Skies `StarRecord` fields correctly (`DistancePc` float, `Spectral` int, `Hero` bool bit 0). Apply catalog rotation once during upload using Core `CatalogRotation`; do not normalize or allocate per frame.
- Upload creates a candidate structured buffer/SRV and replaces the last good catalog only on success. Empty valid catalogs release the buffer and succeed with zero draw, intentionally suppressing vanilla. Failed uploads preserve the previous good GPU catalog.
- Use current `viewProjUnjittered` and `previousViewProjUnjittered` as raw FO4 row-vector matrices. Compute clip components with explicit strided weights; do not use Core `TransformPoint` on these raw matrices. Ignore sky translation/scale and every rotation row's `.w` padding. Apply current/previous sky 3x3 rotations separately.
- Precompute asymmetric-safe inverse tangent of half vertical FOV from the current view-projection. Project direction with `w=0`; cull only current invisibility/nonpositive W/offscreen. Previous nonpositive W or nonfinite motion yields finite zero motion; previous offscreen does not cull.
- Quad output NDC depth is `1.0`, never TheStars standalone `0.0`. Depth writes remain off so cleared sky passes and skyline geometry with lower depth occludes. Use six vertices per instance and sigma clamp `[0.5,100]`, half extent `3.5σ`.
- Pixel shader computes `ColorPeak = linearColor * fadeRGB * 10^(-0.4*mag) * 2^Exposure / (2πσ²)`. Scene output is `(ColorPeak, saturate(falloff*fadeAlpha), 0)` so `SRC_ALPHA + ONE` yields the exact Gaussian HDR contribution. Motion output is `(motionRG, sameAlpha, 0)`, with current-minus-previous NDC scaled `(-0.5,+0.5)`. Nonfinite outputs add zero. No second motion draw.
- Do not clear borrowed scene/motion/depth. Bind scene RTV0, motion RTV1, and existing DSV with the frame viewport, then `DrawInstanced(6, count, 0, 0)`. Restore state on every success/failure/Map-failure path and latch device removal for vanilla fallback.
- Hot-path allocation is zero after initialization/upload. Error strings are permitted only on cold/failure paths. Borrowed target pointers are used only during the hook call and never retained. Shutdown releases owned resources after the hook is uninstalled; it never releases the engine device/context.
- `IRenderBackend` and `RenderFrame.h` contain no D3D/F4SE/Windows types. `RenderTargetSnapshot` view fields are opaque handles converted only in Infrastructure.
- Record `reference/08-native-interop.md` verdicts: renderer instance owns resources, hook state remains session-scoped, zero steady-state allocation, and all partial-init/upload/render/shutdown paths clean.

### Verification
- Static size/offset checks for 48-byte StarData and the 16-byte-aligned 272-byte splat constant buffer.
- Real WARP tests: centered PSF centroid/integrated flux, exposure/magnitude/sigma behavior, additive background preservation, no target clears, and valid empty catalog.
- MRT motion: identity, camera yaw/pitch, sky-only rotation, previous behind-camera, previous offscreen, and translation invariance. Compare CPU `ComputeMotionVector` with alpha weighting.
- Depth: cleared 1.0 renders; 0.999 and 0.5 occlude; depth bytes remain unchanged. Include D24S8 compatibility and D32_FLOAT readback.
- Matrix/rotation: nonidentity packing, asymmetric FOV, row `.w` poison and huge sky translation ignored, nonfinite matrices rejected.
- Full state restoration with non-empty class instances and RTV/DSV refcount neutrality; non-null GS/HS/DS falls back unchanged. Zero steady-state allocations over 100 varied render calls.
- Invalid frame/target/settings/upload preserves previous good resources and returns fallback. All partial initialization paths release resources.
- Standard CMake/CTest and plugin verifier must pass before C17. C16 alone does not install the render callback or claim in-game rendering.

### Rollback
- Revert only the renderer, shaders, backend interface, tests, and parent frame-reader/build changes. Preserve the verified C14 pass-through so it can be restored if C16 fails.
