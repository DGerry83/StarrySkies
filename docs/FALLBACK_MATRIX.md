# Starry Skies 0.1.0 Fallback Matrix

| Scenario | Expected behavior | Verification |
|---|---|---|
| Valid RealSky | Load 109,400 stars and replace the vanilla sphere once | OG runtime log and `StarrySkies_03.rdc` event 12966 |
| Valid empty catalog | Successful zero draw; vanilla remains suppressed | C16 WARP and C17 session tests |
| Missing required catalog | Return original vanilla draw with bounded failure log | C09/C12 repository/workflow tests; OG user runtime check pending |
| Invalid required catalog | Reject decode/validation and return vanilla | C09/C12 malformed-input tests; no separate in-game claim |
| Device removal / D3D failure | Latch device loss and return vanilla; no second device | C16 fault-injection/WARP tests |
| Invalid frame or target | Return vanilla without partial rendering | C16 WARP and C17 precheck tests |
| Wrong thread | Reject work without executing backend calls | C17 thread tests and C18 hook adapter tests |
| Unsupported runtime / NG / other patch | No hook or address-resolution writes | C13 exact-version tests |
| AE 1.11.240 | Recognized by loader metadata, but OG hook is not installed | C13 policy; AE feature mapping/runtime not verified |
| Missing DMUI | Basic renderer and file/log diagnostics continue | Baseline uses no DMUI registration |
| Community Shaders enabled | Deferred compatibility check | Not evaluated; baseline uses CS off |
| FSR or DLSS enabled | Deferred compatibility check and user advisory | Not evaluated; no release-blocking fix is claimed |

Runtime-only missing-catalog check: temporarily rename `StarrySkies/Catalogs/RealSky.bin`, load the same save, and verify vanilla stars plus one bounded catalog-render failure. Restore the file afterward and verify RealSky returns. No original game asset is renamed by the mod.
