# HANDOFF — Starry Skies

## Current state (2026-12-27)

- G1–G6 are complete. RealSky renders 109,400 catalog stars in OG with skyline depth, motion vectors, no vanilla double-draw, and confirmed silent vanilla fallback when the catalog is renamed.
- G7 is simplified per runtime review: Rendering exposes only exposure, size mode, Angular/Legacy PSF sigma, and Reset. Custom bloom and its second hook are removed; legacy Custom/Off settings migrate to Game. UI scale, extinction, dimming, and detailed GPU controls are removed.
- G8 is implemented and staged for OG runtime verification. The pinned TheStars generator runs deterministically on one cooperative worker with newest-request-wins completion. Catalog disk work uses a separate serialized worker.
- DMUI pages are uncategorized directly under Starry Skies, eliminating duplicate nesting. Rendering, Catalogs, Generator, and a focused Generator preview overlay are registered with `app.open` and `app.togglePreview`.
- Generator exposes all 21 fields, rotation, recipe load/save, New, Generate/Cancel, automatic preview, Revert, and read-only unlock. New starts an empty unprotected Procedural Sky and preserves the previous catalog for Revert. Catalog Save/Save As exists only in Catalogs.
- Generator dialog polling now uses a fixed writable buffer and treats `BUFFER_TOO_SMALL` as pending, fixing the unlock callback failure. Catalogs owns all catalog file operations. Save As opens a filename dialog, validates it, then shows overwrite confirmation. User/Game selection affects browsing only; Save As always targets `Documents/My Games/Fallout4/F4SE/StarrySkies/Catalogs` and writes `.bin` plus `<stem>.recipe.json`. Saved status reports the actual path once.
- Full standard suite: **30/30 CTest targets PASS in 7.83 s**. Generator view: 22 cases/577 checks; Catalogs view: 15 cases/218 checks; steady-state settings/overlay/dialog draw allocations are zero. Integration evidence: `INTEGRATION_REPORT_C25_C29.md`, `BUGFIX_GENERATOR_UX.md`, and `BUGFIX_SAVE_UX.md`.
- MO2 deployment is refreshed at `dist/StarrySkies-DEV/` with no Data wrapper. Built/deployed DLL SHA-256: `bb1e3d8b166a69341781732cfc8ac1e8400b19815967dd2ee6c6f96bf5918d12`; deployed exports/version metadata pass.
- C25/C26/C27/C28 are integrated. G8 remains open only for the user's OG runtime checkpoint and any resulting fixes.

## OG runtime checklist

1. Use OG 1.10.163 with Community Shaders off. Confirm RealSky still renders and Rendering EV/PSF edits apply and persist.
2. Open Catalogs: verify game/user roots, Refresh, selection, and Open Folder. Load RealSky and check that the shared preview updates.
3. In Generator, select **New**, set Count to 1,000, and generate. Confirm the empty new catalog becomes a generated sky, then Revert to the previous catalog. Verify the unlock dialog remains usable.
4. In Catalogs, select Save As, edit the filename in the text dialog, and confirm overwrite. Verify the status shows the actual path once, `.bin` and `.recipe.json` exist in the Documents user catalog directory, and the saved catalog reloads after restart.
5. Exercise overwrite, delete, unlock, and revert confirmations. Built-in/protected files must remain unchanged.
6. Open/close the focused preview and verify focus release, resizing, and settings persistence. Inspect F4SE logs for generator initialization, preview publication, worker/thread, or fallback errors.

## Standing constraints

- OG 1.10.163 is the only feature-verified runtime. AE 1.11.240 remains metadata-only; NG unsupported. Community Shaders stays off during baseline testing.
- Strict Core ← Application ← Infrastructure; `src/Composition.cpp` is the only production concrete-infrastructure construction site. Preview publication runs on the engine render thread; workers never touch RenderSession, DMUI, or SettingsService.
- TheStars `1993eafb5f930ba3b36c513d7a7cae8932992e40`; CommonLibF4 AV `e337150ac993daaa9d089fcddf7a6ce9a6bad42f`; DMUI API `acabd633c9d3b9c774247c635b6fe2a22f9807ea`, ABI 2.2.
- Commit and push every verified chunk to private `DGerry83/StarrySkies`. Snapshot this deployable milestone as `VersionBackup/v1` when convenient.
