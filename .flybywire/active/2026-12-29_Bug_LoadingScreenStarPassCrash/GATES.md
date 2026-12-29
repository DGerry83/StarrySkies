# Frozen Acceptance Gates: OG Loading-Screen First-Star-Pass Crash
## Frozen At: 2026-12-29T06:33:36-05:00
## Source: [ARCHITECTURE_CONTRACT.md](ARCHITECTURE_CONTRACT.md)

| Gate ID | Criterion | Owner | Verdict | Evidence |
|---------|-----------|-------|---------|----------|
| G1 | The release first-eligible path no longer constructs/captures D3D11 state snapshots: `ReadFrameWithStateCheck`, `ReaderStateChecked`, `ReaderStateEqual`, and the obsolete log field are removed; `SetCallbacks` receives a null frame-reader override so `StarRenderHook::ProcessPass` calls `EngineFrameReader::Read` directly; `ReportFrame` retains sequence/thread/validity/target-match diagnostics | Parent implementation | PENDING | Source diff, search results, and build evidence to be attached |
| G2 | Each successful `D3D11StateSnapshot::Capture` performs exactly one `VSGetShader` and one `PSGetShader`, passing the shader output, non-null fixed class-instance array, and in/out count initialized to 256; returned over-capacity counts fail through existing cleanup; valid VS/PS dynamic class instances and shader/class-instance references are captured, restored, compared, and released exactly once | Parent implementation | PENDING | Focused fake-context counters/input checks plus real-WARP `Infrastructure.D3D11StateScope` results; new one-query test must fail against the pre-fix two-query implementation |
| G3 | All supported non-shader snapshot coverage and failure semantics remain intact, including viewport/scissor `IncompleteCapture`, forbidden Get exclusion, no partial Restore, star renderer state restoration, and Smooth bloom state restoration | Parent implementation | PENDING | `Infrastructure.D3D11StateScope`, `Infrastructure.D3D11StarRenderer`, and `Infrastructure.D3D11SmoothBloomPipeline` focused CTest results |
| G4 | The standard Visual Studio RelWithDebInfo build and post-build verifier pass, all 34 existing CTest targets pass, public interfaces/settings/catalog schemas remain unchanged, and Query + Load + Version plus OG 1.10.163/AE 1.11.240 metadata remain valid | Parent integration | PENDING | Build/verifier output, full CTest summary, and scoped diff |
| G5 | On OG 1.10.163 with Faster Shadows enabled, the fixed deployed DLL completes at least five loading-screen transitions that reach eligible star rendering without CTD; clear-night catalog rendering succeeds, the first-frame log contains validity/target-match data and no `readerStateEqual`, Original and Smooth render correctly, and no new persistent fallback/error appears | User OG runtime + parent analysis | PENDING | OG runtime steps, `StarrySkies.log`, visual review, and matching built/deployed DLL SHA-256 |
| G6 | On AE 1.11.240, the shared-code change preserves first catalog rendering, Original/Smooth bloom, and a loading/save-reload transition without CTD or new persistent fallback/error; remote deployed DLL matches the verified build | User AE runtime + parent analysis | PENDING | AE runtime steps/log, visual review, and local/remote DLL SHA-256 |
| G7 | Phase 3 audit confirms only scoped production/test/documentation changes, no interface/schema/hot-path allocation regressions, PS mirrors VS, every state-scope consumer was checked, and the investigation/progress/handoff record the verified result and any unreproduced original-trigger limitation | Parent auditor | PENDING | `AUDIT_REPORT.md`, similar-bugs sweep, diff, and documentation updates |

## Session Verdict

- **Verdict**: PENDING — implementation has not started.
- **Reason**: Gates are frozen for Phase 2 implementation and subsequent integration/runtime verification.

GATES.md is frozen as of the timestamp above. Any post-freeze criterion or timestamp modification invalidates the affected gate and fails the audit.
