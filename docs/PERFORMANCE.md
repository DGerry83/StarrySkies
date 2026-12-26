# Starry Skies 0.1.0 Performance Notes

Early measurements are informational. No numeric performance target is set for this release.

| Evidence | Result |
|---|---|
| Vanilla star dome | Approximately 10–16 μs from repeated direct RenderDoc counter inspection. Shared post-processing is not reclaimed as a star-specific budget. |
| Catalog submission | One `DrawInstanced(6, 109400)` call per eligible star pass: 656,400 submitted vertices. |
| Catalog upload | 109,400 records × 48 bytes = 5,251,200 bytes of structured star data, uploaded only on catalog change. |
| CPU behavior | Zero `operator new` calls over 100 varied unchanged-catalog renders and 200 steady-state session operations. Catalog upload and failure strings are outside the steady-state path. |
| State handling | Full C15 scope capture/restoration on each render; non-null GS/HS/DS falls back to vanilla instead of leaving unrestored stages. |
| Diagnostics | At most one structured record per second, fixed 1024-byte line buffer, zero steady-state allocation. |

`StarrySkies_03.rdc` event 12966 verifies the catalog draw with R11G11B10 scene, R16G16 motion, and D24S8 depth targets, followed by the existing bloom and post-processing chain. Capture event 12817 in the earlier failed initialization build confirms the vanilla fallback sphere.

Intermediate HDR and some constant-buffer readbacks are unreliable on this host. Timing/readback values that conflict with valid runtime metrics are not used for GPU-cost or HDR-survival claims. Detailed GPU timing and visible counts are marked `not measured` until a valid measurement path is available.
