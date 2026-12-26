# HANDOFF — Starry Skies

## Current state (2026-12-26)

- New greenfield Fallout 4 mod repository initialized with Git on `master`.
- Routed through FlyByWire V3: `NewProject` → `ProjectBootstrap.md` → required `DesignSpecRefinement.md` redirect. Design Phases 0–7 are complete; `DESIGN_SPEC.md` is approved. ProjectBootstrap, G1, and G2 are complete, including OG runtime initialization and all Core tests. G3, G4, and G5 are complete. RealSky renders 109,400 instances in OG with valid frame/state/target diagnostics and no vanilla double-draw (`C18_RUNTIME_EVIDENCE.md`).
- Vanilla `Stars.nif`, `BSSkyShaderProperty`, climate references, TheStars source snapshot, native/UI prerequisites, and the supplied cloudy RenderDoc capture have been inventoried.
- Research artifacts: `.flybywire/active/2026-12-26_DesignSpec_StarrySkies/`.
- Native skeleton builds with Visual Studio 18 2026 MSVC. Verified DLL: `build/windows-msvc-release/bin/RelWithDebInfo/StarrySkies.dll`, SHA-256 `e9b56b410999e839f4ccd97d3e40ef57035c0e0ecd0decdd75bf70d10269db31`.
- Query + Load + Version exports and packed OG/AE PluginVersionData pass `tools/verify_plugin.py`; OG runtime initialization is confirmed by the F4SE log. The OG pass-through hook is staged for runtime verification. No catalog renderer or DMUI page exists yet.
- MO2 development deployment is staged at `dist/StarrySkies-DEV/F4SE/Plugins/StarrySkies.dll` and hash-matches the build. The parent folder can be symlinked into the MO2 mods directory.
- TheStars integration is pinned to commit `1993eafb5f930ba3b36c513d7a7cae8932992e40`; its moving optimization branch is not tracked.

## Next steps (if user proceeds)

1. Run the `0.1.0` candidate on OG with CS off. Confirm normal RealSky and `StarrySkiesDiagnostics.log`, then temporarily rename `StarrySkies/Catalogs/RealSky.bin` to verify vanilla fallback and restore it. Review `dist/StarrySkies-0.1.0-win-x64.zip` as the package candidate.
2. Before implementation, verify the candidate OG hook's exact bytes, address identity, render-thread assumptions, current D3D state, and state-restoration contract.
3. Implement the first catalog render with skyline depth occlusion and motion vectors, then capture vanilla/Starry Skies comparisons and obtain human artistic review.
4. Continue committing and pushing each completed chunk to the private `DGerry83/StarrySkies` GitHub repository.

## Notes

- The clear capture identifies event 15746 as the vanilla star draw; repeated direct GPU counters place it at approximately 10–16 μs. Intermediate pixel readback is invalid on this host and must be rechecked on implementation captures.
- Leading architecture: retain the vanilla NIF as scheduler and replace only the type-5 geometry dispatch with catalog splats. OG candidate `0x14287ede0` requires runtime/hook verification.
- Baseline output is linear HDR with TheStars' own bloom, ACES, and sRGB disabled. Preserve `LESS_EQUAL` depth testing without writes and generate motion vectors.
- `BSStarrySkiesProperty` is not recommended for the baseline; it cannot remove the generic sphere draw without another hook.
- Community Shaders is off for initial hardening; CS and upscaler compatibility are later documented test regimes.
- Release matrix is OG 1.10.163 and AE 1.11.240 only. Project license is GPL-3.0. Settings/catalogs live under `Documents/My Games/Fallout4/F4SE/StarrySkies/` and do not affect save data.
- Vanilla fallback is required on renderer/catalog initialization failure; missing DMUI disables only custom UI. Generator scope is full current TheStars parity. Early performance measurements are informational.
- Final catalog/Tycho-2 packaging is deferred until just before Nexus release.
- HYG and Tycho-2 catalog data have separate attribution/share-alike/noncommercial constraints requiring a release data decision.
- `CONTENT_INVENTORY.md` contains the confirmed assets and all user-facing strings. Canonical TheStars has 22 total generation keys: 21 editable generation fields plus `generation.algorithmVersion`.
- `AGENTS.md` still contains generic template sections; specialize it during project bootstrap once the design/layout is approved.
