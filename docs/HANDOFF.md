# HANDOFF — Starry Skies

## Current state (2026-12-26)

- New greenfield Fallout 4 mod repository initialized with Git on `master`.
- Routed through FlyByWire V3: `NewProject` → `ProjectBootstrap.md` → required `DesignSpecRefinement.md` redirect. Currently completing design Phase 0 research/checkpoint.
- Vanilla `Stars.nif`, `BSSkyShaderProperty`, climate references, TheStars source snapshot, native/UI prerequisites, and the supplied cloudy RenderDoc capture have been inventoried.
- Research artifacts: `.flybywire/active/2026-12-26_DesignSpec_StarrySkies/`.
- No renderer code, hooks, plugin records, or deployable mod files have been created.
- TheStars inspection is pinned to commit `1993eafb5f930ba3b36c513d7a7cae8932992e40`; do not treat its active optimization work as stable integration source yet.

## Next steps (if user proceeds)

1. Obtain and analyze a clear-night outdoor capture with visible stars, skyline objects, horizon, and recorded CS/upscaler/post-mod state; use CS off for the primary baseline.
2. Request OG `Fallout4.exe` 1.10.163 in Ghidra, verify identity, then investigate star lifecycle/draw/property replacement read-only.
3. Continue DesignSpec phases after Phase 0 approval, then return to `ProjectBootstrap.md` with an approved `DESIGN_SPEC.md`.
4. Continue committing and pushing each completed chunk to the private `DGerry83/StarrySkies` GitHub repository.

## Notes

- The cloudy capture has no 2,304-index vanilla star draw. It establishes HDR/bloom/tonemap infrastructure but not star cost or star-pixel history.
- Baseline integration direction is linear HDR into the game pipeline with TheStars' own bloom, ACES, and sRGB disabled for matched comparison.
- `BSStarrySkiesProperty` remains a research question. No native replacement approach is selected before OG evidence.
- Community Shaders is off for initial hardening; CS and upscaler compatibility are later documented test regimes.
- HYG and Tycho-2 catalog data have separate attribution/share-alike/noncommercial constraints requiring a release data decision.
- `AGENTS.md` still contains generic template sections; specialize it during project bootstrap once the design/layout is approved.
