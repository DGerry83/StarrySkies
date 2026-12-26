# Chunk Contract: Runtime Support Gate
## Plan: Starry Skies
## Date: 2026-12-26
## Chunk ID: C13
## Advances Milestone: G4

### Scope
- Add a deterministic runtime compatibility policy for the exact OG/AE release matrix.
- Distinguish recognized runtimes from permission to install the OG-only G4 hook.
- Add tests proving supported/unsupported classification and no-hook decisions before any native address resolution.

### Inputs (must exist before starting)
- C01 loader metadata and `tools/verify_plugin.py`; C07 `RendererState`; G1–G3 verified.
- AV pin `e337150ac993daaa9d089fcddf7a6ce9a6bad42f` and its `REX::Version`/`F4SE::Versions.hpp` API.

### Outputs (must be created/changed)
- `src/Infrastructure/F4SE/RuntimeSupport.h` and `RuntimeSupport.cpp`.
- `tests/Infrastructure.Tests/RuntimeSupportTests.cpp`.
- Expose `RuntimeFamily { OG, AE, Unsupported }`, a value-type support result containing family and `RendererState`, and `RuntimeSupport::Evaluate(REX::Version) noexcept`.
- Recognized OG/AE results remain `Initializing`; unsupported results become `UnsupportedRuntime`. A `CanInstallOgType5Hook()` query returns true only for OG 1.10.163.

### Constraints
- Only OG 1.10.163 and AE 1.11.240 are recognized. NG, VR, older/newer patch versions, and default/invalid versions are unsupported.
- AE recognition does not authorize the unmapped OG hook or any AE address lookup. C30 must map and verify AE separately.
- No process-global mutable state, hook writes, Address Library/`REL::Id` resolution, F4SE initialization, logging, allocation, or OS/D3D calls in this policy chunk.
- Keep the policy independent of Infrastructure collaborators so it can be tested without a running game. Infrastructure may depend on Core `RendererState`.
- `reference/08-native-interop.md` applies: record verdicts for process-global state, hot-path allocation, and resource-acquisition symmetry.
- Do not edit `main.cpp`, `Composition.cpp`, CMake, frozen gates, shared logs, or later-chunk files; the parent integrates and commits.

### Verification
- Test exact OG, exact AE, NG 1.10.984, other NG/AE/OG versions, VR, and invalid/default versions.
- Verify only OG permits the G4 type-5 hook; all other families reject it before any native operation.
- Verify state/family results are deterministic and support result equality/copy behavior.
- Compile with MSVC C++23 `/W4 /WX /permissive- /EHsc`; run tests with zero failures.
- Run `tools/verify_plugin.py` against the current DLL and confirm packed compatible versions remain exactly 1.10.163 and 1.11.240 with Query + Load + Version exports.
- Existing OG initialization log remains the runtime evidence for recognized OG loading; no new runtime claim is made by C13.

### Rollback
- Revert only `RuntimeSupport.h/.cpp` and `RuntimeSupportTests.cpp`; do not alter other chunks.
