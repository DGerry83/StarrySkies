# C14 OG Native Evidence — 2026-12-26

## Program identity

- Ghidra active program: `Fallout4.exe.unpacked.exe`, project `/Fallout4-OG.exe`.
- Executable: `C:/Users/Matt/source/repos/FO4_NEC_PortInvestigation/build/og-unpacked/Fallout4.exe.unpacked.exe`.
- Architecture: x86-64 Windows PE; image base `0x140000000`.
- SHA-256: `9a147a35686691ac6c52c2b3bc24027fc26119c2eb77716e10900af29a61609e`.
- Ghidra's candidate function body remains a stale one-byte definition. Raw memory and LLVM `llvm-objdump` are used for instruction evidence; Ghidra was not modified.

## Geometry dispatch identity and calling shape

- Candidate function entry VA: `0x14287ede0`; RVA `0x287ede0`.
- Caller `0x14287fc70` invokes shader virtual `+0x38`, then `call 0x14287ede0` at `0x14287fce5`, then shader virtual `+0x40`. This is the established SetupGeometry/dispatch/RestoreGeometry sequence.
- Additional calls to the same entry exist at `0x14287fd86` and `0x14287fdf7`; entry interception covers all callers rather than patching one call site.
- `RCX` is the `BSRenderPass*`. The function returns to its caller without a used return value; the detour signature is `void __fastcall(BSRenderPass*)`.
- No return-object or additional integer argument setup appears at the evidenced call sites.

## Exact patch boundary

Entry bytes (`15` bytes, all complete instructions):

```text
40 53                   push rbx
41 56                   push r14
48 83 EC 58             sub rsp, 0x58
48 8B 59 18             mov rbx, [rcx+0x18]
4C 8B F1                mov r14, rcx
```

- Continuation VA: `0x14287edef`, starting `mov rcx, [rcx+0x28]`.
- A 5/6-byte patch would split `sub rsp, 0x58` and is forbidden.
- C14 uses a 14-byte `FF 25 00 00 00 00 <absolute-address>` jump plus one NOP over all 15 bytes.
- The original trampoline contains the exact 15 original bytes followed by a 14-byte absolute jump to `0x14287edef` relocated by the module base.
- Expected bytes must match immediately before patching. The original pointer and trampoline are initialized before the entry patch is enabled. Patch writes restore protection and flush the instruction cache.

## Render-pass and property layouts

Source cross-check: `fallout4-community-shaders/extern/CommonLibF4/include/RE/B/BSRenderPass.h` and `BSSkyShaderProperty.h`, corroborated by OG accesses.

| Field | Offset | Evidence |
|---|---:|---|
| `BSRenderPass::shader` | `0x08` | Caller loads it before Setup/Restore virtual calls |
| `BSRenderPass::shaderProperty` | `0x10` | Locked BSRenderPass layout |
| `BSRenderPass::geometry` | `0x18` | Candidate reads this into RBX and uses geometry fields |
| `BSRenderPass::passEnum` / technique | `0x48` | Locked BSRenderPass layout; type-5 `GetRenderPasses` writes `3` as the stack technique argument |
| `BSSkyShaderProperty` vtable | RVA `0x30991e8` | Constructor `0x14287c260` installs VA `0x1430991e8`; required before reading derived fields |
| `BSSkyShaderProperty::kBlendColor` | `0x70` | Locked property layout |
| `BSSkyShaderProperty::skyObjectType` | `0xA8` | `GetRenderPasses` reads this DWORD for dispatch selection |

`GetRenderPasses` at `0x14287c400` reads property `+0xA8`; sky object type `5` reaches the branch that supplies technique `3` at `0x14287c4d7`. Eligibility therefore requires non-null pass/property/geometry/shader, property type `5`, and technique `3`.

## Runtime-only checks still pending

- Render-thread identity and immediate-context/target snapshot validity.
- First eligible and non-eligible invocation evidence without unbounded logging.
- Vanilla output and complete D3D state equality after pass-through.
- Shutdown/restoration behavior and stability across save/load and interior/exterior transitions.

C14 is statically verified for a pass-through implementation. It is not runtime-verified and does not authorize catalog drawing or AE mapping.

## First OG runtime failure and correction

- `crash-2026-12-26-14-18-44.log`: `EXCEPTION_ACCESS_VIOLATION` in `EngineFrameReader::Read`, instruction `movups xmm0, [rcx+0x760]`, with `RCX=0x1B70` and faulting read `0x22D0`. The log confirms hook installation and the first eligible type-5 pass before the fault; the hook detour itself executed successfully.
- Root cause: the reader incorrectly treated `RendererData +0x00` as the active camera `RendererShadowState*`. The correct OG camera owner is `BSGraphics::Context`, whose embedded `RendererShadowState` is at `+0x1B70`; its projection is therefore at `+0x1B70 +0x6D0 +0x90 = +0x22D0`.
- OG Address Library ID `33539` maps to global-context RVA `0x61DDC68` (NG/AE ID `2704428` is recorded for later work only). This is the same global fallback visible in `BSSkyShader::SetupGeometry` at `0x14287b31b`.
- Correction: production resolves that context only on the eligible OG path and passes its embedded shadow state explicitly to the testable reader. `RendererData` remains limited to device/context and render-target arrays. Tests poison the old field with `0x1B70` and prove valid explicit shadow-state reads instead.
