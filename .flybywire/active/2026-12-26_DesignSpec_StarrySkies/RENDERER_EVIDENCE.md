# Starry Skies — Clear-Capture and OG Renderer Evidence

Date: 2026-12-26  
Status: Static/capture evidence complete for the initial architecture recommendation. Hook bytes, runtime behavior, AE mapping, and post-implementation visual validation remain future gates.

## 1. OG executable identity

Ghidra `get_program_info` was called before every other Ghidra operation and confirmed:

- Program: `Fallout4.exe.unpacked.exe`
- Path: `C:/Users/Matt/source/repos/FO4_NEC_PortInvestigation/build/og-unpacked/Fallout4.exe.unpacked.exe`
- Architecture: x86-64 little-endian, PE, image base `0x140000000`
- SHA-256: `9a147a35686691ac6c52c2b3bc24027fc26119c2eb77716e10900af29a61609e`
- Target: OG 1.10.163 analysis context

Several relevant functions are undefined or represented as one-byte bodies in this Ghidra program. Read-only Ghidra memory was used to verify bytes, then LLVM `llvm-objdump` disassembled the same unpacked file over exact ranges. No Ghidra project metadata was changed and no AE addresses were used.

## 2. Clear RenderDoc capture — vanilla star pass

Capture: `D:/FalloutRenderDocDumps/StarsVisible.rdc`  
API: D3D11  
Resolution: 2560×1440  
Actions: 1,819 total; 1,788 draws; 728 textures; 889 buffers  
Star event: **15746**, the only 2,304-index `DrawIndexed` action and the only draw using `ResourceId::16343`.

### Draw inputs and outputs

| Item | Evidence |
|---|---|
| Geometry | 2,304 indices / 768 triangles, matching `Stars.nif`; triangle-strip topology at runtime |
| Vertex layout | 24-byte stride; half-float position and UV plus RGBA8 color |
| Star texture | `ResourceId::16343`, 2048×2048, 12 mips, `BC3_SRGB` |
| Scene color | `ResourceId::35597`, 2560×1440 `R11G11B10_FLOAT` |
| Motion vectors | `ResourceId::35698`, 2560×1440 `R16G16_FLOAT` |
| Depth | `ResourceId::35608`, `D24S8_TYPELESS` |
| Blend | Enabled; color and alpha equations are `SRC_ALPHA + ONE`, operation Add; write mask `7` |
| Depth state | Depth test enabled, `LESS_EQUAL`, depth writes disabled |
| Rasterizer | Solid fill, back-face culling, `frontCCW = true` |

The scene target has no alpha channel; the source-alpha blend still controls each star contribution to RGB. The matching integration choices are either this equation with an appropriate source alpha, or `ONE + ONE` with visibility already multiplied into RGB.

### Shader math

Vertex shader `ResourceId::2576` and pixel shader `ResourceId::2585` show:

- Position, UV, constant vertex color, current and previous view/projection data.
- Pixel color = sampled texture × vertex color.
- `cb2[0].y = 3.0`; the shader conditionally multiplies RGB by this value and then always multiplies by `1.5`, for a combined `4.5` scale in this capture.
- Output alpha = texture alpha × interpolated `v1.z`.
- Motion-vector output = current-minus-previous projected XY scaled by `(-0.5, +0.5)`; output ZW = `(0,1)`.

Consequences for Starry Skies:

1. Render into the same HDR scene target before bloom extraction and tonemapping.
2. Preserve depth testing against skyline geometry and keep depth writes off.
3. Produce current/previous clip positions for each splat and write the second motion-vector target. Omitting this is a TAA/upscaling smear/ghosting risk, not merely an optional polish item.
4. Preserve destination state and use the engine's current render-target bindings rather than assuming a device-created standalone target.

### GPU cost

Direct `CounterUnit.Seconds` evidence was obtained with `inspect_clear_capture.py`, bypassing the MCP wrapper's incorrect hardcoded `ms` label and four-decimal rounding.

Repeated independent replay reads for event 15746 were:

- 12.72 μs
- 9.84 μs
- 15.92 μs
- 11.04 μs

Observed range: **9.84–15.92 μs** (approximately **0.010–0.016 ms**). The vanilla star draw is effectively free relative to the frame. Catalog rendering becomes new GPU cost almost immediately; optimization must be justified by its own measurements.

Bloom, tonemapping, and other shared full-screen passes also serve the rest of the scene, so their entire cost must not be assigned to vanilla stars or claimed as reclaimed budget.

### Downstream passes affecting the star contribution

| Event(s) | Confirmed operation |
|---|---|
| 17297–17354 | Scene reduction from full resolution to 640×360, 160×90, 40×23, 10×6, 3×2, and 1×1 `R11G11B10_FLOAT` resources |
| 17370 | Quarter-resolution threshold extraction from `ResourceId::35865` with 1×1 luminance `ResourceId::35885`; raw constants are threshold `0.2`, scale `0.3` in this capture |
| 17384 | Fifteen-tap blur into `ResourceId::35653`, 640×360 `R11G11B10_FLOAT` |
| 17405 | Scene `35597` + blurred bloom `35653` + 1×1 luminance + `ResourceId::35681`; adds scene and bloom and applies the same rational tonemapping/color shader seen in the cloudy capture |
| 17426 | Additional full-screen post pass into `ResourceId::35593` |
| 17459–17484 | Additional reduced-resolution post operations |
| 17501 | Depth-dependent full/reduced-resolution interpolation |
| 17527 | Gamma conversion and 3D color LUT blending |
| 17548 | Full-resolution `R8G8B8A8_UNORM` output stage |

The star therefore reaches the shared bloom and tonemapping chain if it is written into `ResourceId::35597` before these events. The first integration baseline should use linear HDR with TheStars' internal bloom, ACES, and sRGB output disabled.

### Replay limitation

On this host/capture, intermediate float targets such as `35597` and `35593` read back black through `GetMinMax`, texture saves, pixel reads, and pixel history. GPU coverage counters report zero rasterized/pixel invocations for the star draw, while its GPU duration and final captured image are valid. Shader debugging returned no trace. These coverage and intermediate-pixel results are inconsistent with the visible final stars and are classified as replay/readback failures.

The capture still verifies draw identity, inputs, shader math, render state, resource flow, and timing. Exact numerical HDR survival through each downstream stage must be verified on the first Starry Skies implementation capture, with working replay/readback or an engine-side diagnostic readback fallback.

## 3. OG native property and scheduling evidence

| Address | Symbol lead / verified role |
|---|---|
| `0x14287c120` | `BSSkyShaderProperty::CreateObject`: allocates `0xB0` bytes and calls constructor |
| `0x14287c260` | Constructor: installs vtable `0x1430991e8`, initializes three texture pointers, `fadeValue`, `starsIndex`, `skyObjectType` |
| `0x14287bfe0` | `LoadBinary`: deserializes data and assigns cloud `starsIndex` only when object type is `3` |
| `0x14287c1b0` | `PostLinkObject`: resolves textures except object type `3` |
| `0x140646db0` | `SetTexture`: indexed texture assignment at `this + 0x80 + index*8`, with reference-count handling |
| `0x14287c400` | `GetRenderPasses`: routes by `skyObjectType`; type `5` selects pass/technique `3` |
| `0x14287add0` | `BSSkyShader::SetupTechnique` |
| `0x14287b130` | `BSSkyShader::SetupGeometry`: prepares transforms/colors/textures; technique `3` binds texture zero |
| `0x140398c40` | Climate initialization region loading sun/glare strings and `Sky/Stars.nif` |
| `0x14287fc70` | Render-pass execution: calls shader setup, geometry dispatch, then shader cleanup |
| `0x14287ede0` | Geometry dispatch candidate between shader setup and cleanup; pass has shader/property/geometry/technique available |

`GetRenderPasses` type mapping confirmed in disassembly:

- Type `3` (clouds) uses `fadeValue` and branches `5/6/7`.
- Type `5` (stars) goes directly to branch `3` without the cloud `fadeValue` branch.
- Star color/fade is instead available through `kBlendColor`; `SetupGeometry` handles type `5` using that property color.

This supports preserving the vanilla NIF/climate path as the visibility and lifecycle scheduler. The cloudy capture lacks the star draw while the clear capture contains it, consistent with engine-side scheduling.

## 4. Replace/reuse verdict

### Existing `Stars.nif`

- **Reuse as scheduler/lifecycle anchor: recommended.**
- **Reuse its sphere for catalog rendering: rejected.** It is only a 410-vertex textured shell and cannot represent independent Gaussian splats.
- **Replace the NIF solely to escape `BSSkyShaderProperty`: unnecessary for the leading integration.** A replacement draw can identify the type-5 pass and skip the sphere while preserving climate/weather behavior.

### `BSStarrySkiesProperty`

A runtime subclass is technically plausible because `BSSkyShaderProperty` is virtual and the renderer consumes its interface. It is not the recommended baseline:

- It does not replace the generic sphere draw by itself.
- A separate geometry/render-dispatch hook would still be required.
- Serialized use would additionally require NiRTTI/object-creation/stream compatibility evidence.
- Runtime attachment would require correct property ownership, reference counting, cloning, destruction, and lifetime behavior.
- It increases compatibility surface without providing a demonstrated advantage over identifying type `5` at render dispatch.

### Leading hook candidate

`0x14287ede0` is the smallest evidenced engine-level candidate:

1. Called after shader setup and before shader cleanup.
2. Receives the complete `BSRenderPass`.
3. Can check the property's `skyObjectType == 5` and technique `3`.
4. Can invoke catalog rendering with current engine state and skip only the original sphere dispatch.
5. Leaves other sky types and unrelated render passes untouched.

This is a candidate for design approval, not an implemented or runtime-verified hook. Before coding, verify exact entry bytes/calling shape, Address Library identity, render-thread assumptions, current D3D11 device/context/RT bindings, and the state-restoration contract. If that site proves unsuitable, a narrowly filtered D3D11 `DrawIndexed` replacement is the fallback, with greater global-hook overhead and identification risk.

## 5. Native/hot-path requirements for the implementation contract

- No unbounded logging, allocation, catalog I/O, JSON work, or lock-prone UI calls in the render hook.
- Load/upload catalogs and compile/create persistent GPU resources outside the hot path.
- Preserve all D3D11 state changed by catalog rendering, including shaders, input layout, buffers, blend/depth/rasterizer state, SRVs, samplers, RTVs, DSV, viewports, and constant buffers.
- Name release/cleanup behavior for success, partial initialization failure, normal shutdown, device loss, and AE/runtime rejection.
- Use current engine render targets and the linear HDR path; do not create a second device or present a second swap chain.
- Generate motion vectors and honor depth occlusion from the first renderable milestone.
- Benchmark catalog count, PSF size, overdraw, and bloom separately against the approximately 10–16 μs vanilla-star baseline and the whole-frame GPU budget.
- Validate with CS off first; later compare CS on and upscaler regimes without making them release blockers.

## 6. Remaining verification gates

1. Design approval for the scheduler-preserving render-dispatch approach.
2. Exact hook-site/address and thread verification on OG; AE must be researched separately after explicit tab handoff.
3. First in-game render with no vanilla double-draw, correct skyline occlusion, motion vectors, and full D3D state restoration.
4. Matched vanilla/Starry Skies captures verifying HDR values after splat, bloom, tonemap, and final LUT stages.
5. Human artistic review of EV, bloom, daytime/weather visibility, horizon extinction, and upscaler behavior.
6. Numeric catalog/PSF/overdraw performance budgets established from the new renderer's own timings.
