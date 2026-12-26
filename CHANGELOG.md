# Changelog

## 0.1.0 — 2026-12-26

### Added

- RealSky rendering with 109,400 catalog stars through one instanced Gaussian MRT draw, linear HDR scene color, and alpha-weighted motion vectors.
- OG 1.10.163 type-5 render-pass replacement with exact runtime/byte/vtable checks, no vanilla double-draw, and original-dispatch fallback on failure.
- Engine sky rotation/fade, camera current/previous transforms, asymmetric FOV support, skyline depth testing with writes disabled, and existing game bloom/post-processing.
- STRC v4–v6 catalog loading, atomic catalog/settings/recipe persistence, and last-valid catalog retention.
- Application/backend/thread orchestration with bounded synchronous publication and valid-empty catalog behavior.
- Bounded structured diagnostics with renderer/catalog states and `StarrySkiesDiagnostics.log`.
- D3D state capture/restoration, device-loss fallback, real-WARP renderer/state tests, and zero steady-state render allocations.
- Query + Load + Version exports and packed OG/AE metadata. AE 1.11.240 renderer mapping and runtime verification remain pending.
- MO2 development deployment and the `StarrySkies-0.1.0-win-x64.zip` package with schemas, 169 English translation IDs, licenses, and data notices.

### Verification

- Standard CTest: 18/18 targets pass.
- RealSky OG runtime: 109,400 instances with valid frame, state, and target diagnostics.
- RenderDoc capture event 12966 confirms the instanced catalog draw with no vanilla textured star sphere double-draw.
- User visual review confirms RealSky output and skyline occlusion.

### Deferred

- DMUI settings, Custom/Off bloom, full generator UI, AE renderer verification, and Community Shaders/upscaler compatibility testing.
- Expanded Tycho-2 catalog packaging decision.
