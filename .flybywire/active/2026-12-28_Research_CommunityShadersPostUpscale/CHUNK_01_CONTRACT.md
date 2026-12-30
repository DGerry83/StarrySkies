# Chunk Contract: OG Post-Upscale Pass-Through Hook
## Plan: Community Shaders Post-Upscale Star Rendering — Phase 1
## Date: 2026-12-30
## Chunk ID: C01
## Advances Milestone: Phase 1 — Pass-Through Hook and Chain-Safe Lifecycle

### Scope
- Add `src/Infrastructure/F4SE/PostUpscaleRenderHook.{h,cpp}` for the verified OG rel32 call site.
- Validate the exact original engine call and conservatively admit executable foreign hooks outside engine `.text`.
- Save the pre-patch target and forward the full five-argument `void` Microsoft x64 call exactly once.
- Use checked direct rel32 encoding or an allocated in-range 14-byte absolute-jump island.
- Add protected writes, instruction-cache flushes, rollback, bounded state/diagnostics, registration-only callbacks, and ownership-aware terminal shutdown.
- Install from `Composition::Initialize` before CS `PostPostLoad`; pass-through only, with no deferred star scheduling or rendering.
- Shut down before the existing type-5 hook/backend teardown, retaining a chained inner pass-through when a later wrapper owns the live call site.
- Add OG-only post-upscale admission to `RuntimeSupport` and focused tests.

### Inputs (must exist before starting)
- `OG_POST_UPSCALE_NATIVE_EVIDENCE.md` Phase 0 PASS.
- User approval to proceed to Phase 1 received 2026-12-30.
- Exact OG call RVA `0x28571AF`, original target RVA `0x27D9E70`, original bytes `E8 BC 2C F8 FF`.
- Existing `StarRenderHook` memory-operation/test conventions and standard CMake/CTest toolchain.

### Outputs (must be created/changed)
- New `PostUpscaleRenderHook.{h,cpp}` and `PostUpscaleRenderHookTests.cpp`.
- Modified `RuntimeSupport.{h,cpp}`, `RuntimeSupportTests.cpp`, `Composition.cpp`, and `CMakeLists.txt`.
- Standard build/verifier/CTest evidence, staged OG development DLL, and bounded OG runtime logs.
- No public settings, catalog, schema, translation, shader, or deferred-rendering changes.

### Constraints
- OG 1.10.163 only. AE/NG/unsupported versions perform no post-upscale native operation.
- Strict Core ← Application ← Infrastructure; all native hook types remain in Infrastructure.
- CS remains optional and unmodified. Type-5 immediate rendering and fallback remain intact.
- The callback performs diagnostics only in Phase 1. No catalog draw, pending frame, D3D target access, or vanilla sphere consumption is added.
- `reference/08-native-interop.md` applies:
  - **Process-global state:** the five game call-site bytes are intentionally modified for the session. Exact original bytes/protection are restored only when Starry Skies still owns the outer patch. A later CS/foreign wrapper is never overwritten; retained detour/island memory is permanent-for-session because the wrapper may still call it.
  - **Hot-path allocation:** zero steady-state allocation. The detour performs fixed counter updates, at most four diagnostics, an optional function-pointer callback, and one original-target call. No strings, containers, I/O, module queries, or memory allocation occur after the bounded diagnostic transitions.
  - **Resource-acquisition symmetry:** an island is freed on every failed install where the live site cannot reference it and after owned-outer restoration. Failed rollback, uncertain shutdown, or positively chained shutdown retains it. Free failures retain the pointer for shutdown retry. Direct patches own no island.
- Callback/diagnostic registration is rejected after installation begins and after terminal shutdown. Shutdown disables callbacks before any site inspection.
- No per-frame formatted logging; at most first/caller-change diagnostics, capped at four.

### Verification
- Focused test executable covers exact constants/builders, direct and island installation, expected/foreign targets, malformed/wrong/nonexecutable targets, allocation/write/protect/flush failures, rollback and free retry.
- Actual detour tests verify all five argument values, callback-before-original ordering, original-once behavior, and zero steady-state allocation.
- Owned shutdown restores exact bytes/protection and frees only an owned island.
- Simulated later-CS-wrapper shutdown preserves its bytes, retains a functional original-forwarding detour/island, suppresses stale callbacks, rejects registration, and makes repeated shutdown idempotent.
- Standard commands:
  - `cmake --build --preset windows-msvc-release`
  - `python tools/verify_plugin.py --dll build/windows-msvc-release/bin/RelWithDebInfo/StarrySkies.dll --readobj "C:/Program Files/LLVM/bin/llvm-readobj.exe"`
  - `ctest --test-dir build/windows-msvc-release -C RelWithDebInfo --output-on-failure`
- Stage the verified DLL in `dist/StarrySkies-DEV/F4SE/Plugins/` and confirm matching hashes/exports/metadata.
- OG runtime: CS off, CS on/upscaling off, and CS FSR/DLSS pass-through; inspect bounded caller/thread/chain logs and unchanged output.

### Rollback
- Revert the scoped source/test/CMake files if native proof, automated verification, or runtime pass-through fails.
- At runtime, an install mismatch performs no patch; partial-install rollback restores the original call. Owned shutdown restores the original five bytes. Chained shutdown disables callbacks and leaves a permanent-for-session pass-through without touching CS.
