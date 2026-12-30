# OG Post-Upscale Native Evidence

## Date and verdict

- **Date:** 2026-12-30
- **Roadmap phase:** Phase 0 — OG Native Evidence
- **Runtime:** OG 1.10.163 only
- **Verdict:** **PASS**. The CS lead resolves to an exact five-byte rel32 call, its original target and five-argument Microsoft x64 signature are confirmed, and the updated CS source preserves the required foreign-hook chain. Phase 1 may design and implement the OG pass-through hook after approval.
- **Scope:** Read-only native/source analysis. No production code, game executable, CS checkout, runtime setting, catalog, or schema was modified. AE remains unmapped.

## Program and source identity

`get_program_info` was the first Ghidra operation in this session, before searches, reads, decompilation, or disassembly.

| Evidence | Value |
|---|---|
| Ghidra program | `Fallout4.exe.unpacked.exe` |
| Ghidra project path | `/Fallout4-OG.exe` |
| Executable path | `C:/Users/Matt/source/repos/FO4_NEC_PortInvestigation/build/og-unpacked/Fallout4.exe.unpacked.exe` |
| Format / architecture | PE, x86-64 little-endian, Windows compiler spec |
| Image base | `0x140000000` |
| SHA-256 | `9a147a35686691ac6c52c2b3bc24027fc26119c2eb77716e10900af29a61609e` |
| MD5 | `fa847db9d7a48343f7ded45088be1897` |
| F4 decompilation revision | `3a69ff05057d20471ef0bd81cc7dba98ae47e6a1` |
| Updated CS main revision | `4868b3d932fd77df94de10aef9d3072b7045e491` |
| Examined CS CommonLibF4 revision | `9c3e9bf7ae99394a9c41b087f66afa0356b9a09c` |
| Examined CS shared revision | `c5e641f81ef327183f716ec86ef960115e9115a7` |

The CS main worktree reports its three submodule pointers as modified relative to the superproject; the actual checked-out revisions above identify the source inspected. No submodule or CS file was changed during this analysis.

The decompilation is machine-matched OG source, but its names are not authoritative semantic names. It labels the caller `DrawWorld::Imagespace`; CS's Address Library anchor labels the same native site `DrawWorld::Render_UI`. The exact address, offset, bytes, call arguments, and target establish identity independently of either name.

Ghidra's function metadata still has one-byte bodies for these functions, so exact instruction bytes were cross-checked with LLVM `llvm-objdump` against the same executable path. Ghidra memory reads and decompilation agree with that disassembly and the decompilation build recipes.

## Resolved functions and call site

CS `features/Upscaling/src/UpscalingAnchors.h:35-40` supplies:

- function: `RE::ID::DrawWorld::Render_UI`, OG Address Library ID `587723`;
- call offset: `0x9F`;
- target: `RE::ID::ImageSpaceManager::RenderEffectRange`, OG Address Library ID `459505`.

The native resolution is:

| Item | VA | OG RVA | Evidence |
|---|---:|---:|---|
| Containing function | `0x142857110` | `0x2857110` | F4 decomp build recipe: 464 bytes; `f4blk_142850000_7_f4.cpp:112-145` |
| Selected call site | `0x1428571AF` | `0x28571AF` | Exactly containing function + `0x9F` |
| Call continuation | `0x1428571B4` | `0x28571B4` | Selected call site + 5 |
| Original target | `0x1427D9E70` | `0x27D9E70` | F4 decomp build recipe: 548 bytes; `f4blk_1427d0000_9_f4.cpp:156-209` |
| Later, separate call | `0x1428571E3` | `0x28571E3` | Calls the same target for effects `15–21`; outside this hook |

Exact selected-call bytes from Ghidra:

```text
E8 BC 2C F8 FF
```

Decoding the little-endian signed displacement gives `rel32 = 0xFFF82CBC = -512836`:

```text
0x1428571AF + 5 + (-512836) = 0x1427D9E70
```

The call is a complete five-byte instruction. Replacing it does not split an instruction or require a stolen-instruction trampoline for the caller. The saved original/foreign **target** remains directly callable with the same Microsoft x64 ABI.

## Surrounding instructions and first-call arguments

Bytes at `0x142857196` through the call continuation:

```text
48 8B 0D 4B AF EC 03    mov rcx, [rip+0x03ECAF4B]  ; [0x1467220E8]
33 D2                   xor edx, edx
C7 44 24 20 01 00 00 00 mov dword ptr [rsp+0x20], 1
44 8D 4A 01             lea r9d, [rdx+1]
44 8D 42 0D             lea r8d, [rdx+0x0D]
E8 BC 2C F8 FF          call 0x1427D9E70
FF 15 EE C0 EC 03       call qword ptr [rip+0x03ECC0EE]
```

For this first invocation, the arguments are therefore:

| Parameter | Microsoft x64 location | Value at this call |
|---|---|---:|
| `this` / imagespace manager | `RCX` | pointer loaded from global `0x1467220E8` |
| `first` | `EDX` | `0` |
| `last` | `R8D` | `13` |
| `sourceTarget` | `R9D` | `1` |
| `destinationTarget` | caller `[rsp+0x20]`; callee-entry `[rsp+0x28]` | `1` |

The decompilation independently shows `RenderEffectRange(0, 13, 1, 1)` at `f4blk_142850000_7_f4.cpp:122`. Its following call at line 125 passes `15, 21, 1, dynamicDestination`; that later call is not the CS lead and must remain unmodified by this hook.

## Callee identity, full signature, and return behavior

The machine-matched source declares:

```cpp
void ImageSpaceManager::RenderEffectRange(
    int first,
    int last,
    int sourceTarget,
    int destinationTarget);
```

The native thunk must preserve one pointer plus four 32-bit integer arguments and return `void`. An opaque manager pointer is sufficient at the Infrastructure boundary; CS uses `std::uint32_t` for the four integers, which forwards the same bit patterns as the native signed `int` parameters.

The target prolog confirms every argument location:

| Address | Instruction | Signature consequence |
|---:|---|---|
| `0x1427D9E7D` | `mov r12d, r9d` | saves `sourceTarget` |
| `0x1427D9E83` | `mov ebx, r8d` | saves `last` |
| `0x1427D9E86` | `mov r13, rcx` | saves `this` |
| `0x1427D9E89` | `mov ebp, edx` | saves `first` |
| `0x1427D9EB5` | `mov r15d, [rsp+0x80]` | loads the fifth argument after five pushes and `sub rsp,0x30`; current `rsp+0x80` equals entry `rsp+0x28` |

Return paths:

- Normal return restores the stack/registers and executes `ret` at `0x1427DA059`.
- The alternate path restores the same stack/registers and tail-jumps at `0x1427DA08F` to `0x142801CD0`, which returns to the original caller.
- No native result is produced; the correct thunk return type is `void`. A pass-through forwards all five arguments and ignores any leftover register bits.

### CS first-parameter type-name discrepancy

Current CS `TemporalRenderHooks.cpp:212-222` names the first parameter `RE::BSGraphics::RenderTargetManager*`. The call instruction, global usage, machine-matched source, and callee field accesses identify it as `ImageSpaceManager*`. This is a semantic type-name mismatch, not an ABI mismatch: both are one pointer in `RCX`, and CS only forwards it. Starry Skies should use an opaque `void*` or a local `ImageSpaceManager` declaration rather than copying CS's incorrect manager type.

## Thread hypothesis and required runtime checks

Existing OG type-5 evidence establishes successful engine-context rendering on the eligible star-pass thread:

- C15: first dispatch and first eligible pass both reported thread `26076`; frame/target validity passed (`C15_RUNTIME_EVIDENCE.md`).
- C18: first eligible pass reported thread `32280`, followed by successful 109,400-instance D3D11 MRT rendering (`C18_RUNTIME_EVIDENCE.md`).
- `HookRenderThread::RecordEligibleDispatchThread` records the actual eligible thread, and `RenderSession` rejects wrong-thread rendering.

**Hypothesis:** the selected imagespace call runs on that same engine render thread during an ordinary world frame. Static disassembly does not prove thread identity, and thread IDs vary between launches.

Phase 1 must log bounded first-invocation/thread transition evidence without changing render behavior. Phase 3 must compare `GetCurrentThreadId()` at the deferred callback with the recorded eligible star-pass thread and reject rendering on mismatch. CS-off, CS-on/unscaled, FSR, and DLSS chain order remain runtime checks, not conclusions from this ledger.

## Five-byte patch and CS chain proof

### Installation timing

- Starry Skies calls `Composition::Initialize()` directly from `F4SEPlugin_Load` (`src/main.cpp:69-78`), and the current type-5 hook is installed there (`src/Composition.cpp:804-849`).
- Updated CS handles `kPostPostLoad` by calling `TemporalPipeline::FreezeRequest()` (`src/XSEPlugin.cpp:57-64`). When temporal rendering is eligible, that calls `InstallTemporalHooks()` (`src/Render/TemporalPipeline.cpp:526-529`).

This preserves the intended early-Starry-Skies, later-CS installation window.

### CS accepts and saves a foreign target

Updated CS `src/Render/EngineCallSite.cpp:31-45` decodes the rel32 target. At lines 151-178 it accepts a wrong/foreign target only when that target lies outside the engine `.text` and its foreign-hook warning policy permits it. A non-`E8` site or an unexpected target inside engine `.text` is rejected.

Current CS `src/PCH.h:77-82` assigns:

```cpp
T::func = trampoline.write_call<5>(a_src, T::thunk);
```

The examined CommonLibF4 implementation at `REL/Trampoline.cpp:159-165`:

1. reads `ASM::CALL5::TARGET(a_src)` before patching;
2. writes a new five-byte call through an allocated branch island;
3. returns the prior target directly as `original`.

Therefore, after an early Starry Skies patch, CS's saved `func` is the Starry Skies detour address when a direct rel32 patch is used, or the Starry Skies branch-island address when an island is needed. Both enter the same Starry Skies thunk. The resulting logical chain is:

```text
DrawWorld imagespace call
  -> CS branch island / CS thunk
       -> ResolveSceneBeforeImagespace()
       -> CS saved func = Starry Skies detour or branch island
            -> Starry Skies pass-through, later the deferred catalog draw
            -> saved original/foreign RenderEffectRange target
```

CS `TemporalRenderHooks.cpp:212-224` still calls `ResolveSceneBeforeImagespace()` before its saved `func`, so the required post-resolve/pre-original-imagespace order remains present in the updated source.

### Phase 1 branch-range and lifetime requirements

An `E8 rel32` reaches only signed 32-bit displacement from the continuation. Phase 1 must not assume the Starry Skies DLL is within ±2 GB of the game call site.

- Use a checked direct rel32 encoding only when the displacement fits.
- Otherwise use an in-range executable branch island containing an absolute jump to the Starry Skies detour, with explicit allocation/write/flush failure handling.
- Save the pre-install call target before the first write. Accept the exact engine target `0x1427D9E70` or a validated executable foreign hook; reject malformed opcodes and unexpected in-engine targets fail-closed.
- On owned-outer shutdown, restore the exact original five bytes only if the live site still targets the Starry Skies detour/island.
- If CS or another wrapper is outermost at shutdown, leave its patch untouched and retain the Starry Skies detour and any branch island for the process session as a disabled-callback pass-through. CS may still hold that address as its saved `func`.
- Never free a retained island/trampoline or invoke a stale rendering callback after shutdown.

## Explicit unknowns / later gates

- Actual installed CS runtime build and its equivalence to examined revision `4868b3d9`: runtime verification required.
- Live call-site target before Starry Skies installation and the final CS/Starry Skies chain: runtime verification required.
- Same-thread execution at the imagespace seam: runtime verification required.
- Output-size scene/motion/depth views, formats, viewport, and exactly-once pending-frame behavior: Phases 2–4.
- FSR/DLSS visual quality, Original/Smooth bloom, occlusion, fallback, and stability with FG off: Phase 4.
- FG shared-input coherence: Phase 6.
- AE addresses, bytes, signature, chain, and runtime behavior: independent Phase 5 analysis only; nothing is inferred from OG here.

## Phase 0 gate result

| Required evidence | Result |
|---|---|
| Correct OG context and `get_program_info` first | PASS |
| Exact function, offset, call bytes, rel32 decoding, target, continuation | PASS |
| Full five-argument signature, registers/stack, `void` return behavior | PASS |
| Thread hypothesis plus explicit runtime checks | PASS |
| Early patch / later CS saved-target chain and branch-range constraints | PASS |
| Production implementation deferred until proof and approval | PASS |

**Phase 0 complete. Waiting for approval to proceed to Phase 1 — OG pass-through `PostUpscaleRenderHook` with chain-safe lifecycle and focused tests.**
