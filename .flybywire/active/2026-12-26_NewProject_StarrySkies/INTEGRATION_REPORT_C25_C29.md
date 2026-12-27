# Integration Report: Starry Skies G8 Generator
## Date: 2026-12-26

### Cross-Chunk Wiring Verified
| Connection | Evidence | Result |
|------------|----------|--------|
| GeneratorPresenter → newest-wins queue → TheStars generator | Default 50,000-star and representative deterministic parity; 25/25 integrated tests at C25 | Pass |
| Generator/Catalog views → shared presenter → background catalog worker | 27/27 integrated tests at C26; no second loader or active state | Pass |
| Generated/load/revert → CatalogPreviewHandoff → RenderSession | Handoff latest-wins/single-consume tests and Composition render-thread consumer | Pass |
| PostPostLoad → Rendering + Catalogs + Generator + focused overlay + 2 actions | 4 page registrations and 2 action registrations in one bridge call | Pass |
| Save As → user STRC + recipe sidecar → reload | Presenter/root/protection/persistence suites | Pass |
| Preview visibility → cached presenter boolean → SettingsService | 200 settings + 200 overlay draws, zero allocations | Pass |

### Full Build Result
- [x] Complete MSVC plugin and all test targets build with zero errors
- [x] Deployed Query + Load + Version exports and OG/AE PluginVersionData verify
- [x] All C25–C28 production sources are integrated without standalone TheStars UI
- [x] Custom bloom pipeline and second injection remain removed
- [ ] OG generator runtime behavior verified by user

### Automated Verification
| Test | Result |
|------|--------|
| Standard CTest | **30/30 PASS in 7.83 s** |
| C27 Catalogs view + Save UX | 15/15 cases, 218/218 checks; zero allocations across 1,100 measured draws |
| C28 Generator view + UX bugfix | 22/22 cases, 577/577 checks; zero allocations across 200 settings + 200 overlay draws |
| Generation parity | Default and representative recipes deterministic; all 22 GenerationSettings members converted |
| Translation asset | 169 strings PASS |
| Deployed DLL | Export/version verifier PASS |
| Built/deployed SHA-256 | `bb1e3d8b166a69341781732cfc8ac1e8400b19815967dd2ee6c6f96bf5918d12`; match |

### Issues Resolved During Integration
- Added `CatalogConverter.cpp` and recipe validation to all affected target link lists.
- Corrected preview-visibility reads to a cached boolean after allocation tracing found one full settings copy per overlay frame.
- Corrected Generator view registration/test expectations, dialog/revert/save flows, and overlay failure test setup; final Generator suite passes all 501 checks.
- Confirmed user catalog root is a distinct longest-match `UserCatalog` approved root beneath Settings, with BuiltIn game files read-only.

### OG UX Bugfix (2026-12-27)
- Removed the redundant same-name category. DMUI pages now register with `categoryId=nullptr` directly under the client.
- Added **New** to create an empty unprotected Procedural Sky with previous-catalog Revert and busy-state preservation.
- Removed catalog Save/Save As from Generator; Catalogs exclusively owns catalog file operations.
- Replaced Generator `pollDialogEvent(nullptr, 0)` with a fixed writable buffer and nonfatal `BUFFER_TOO_SMALL` handling, resolving the unlock-dialog page disable.
- Final regression evidence: 22/22 Generator cases, 577/577 checks; negative control with the old null/zero poll fails 55 checks; 30/30 full CTests in 7.58 s.

### Save UX Bugfix (2026-12-27)
- Verified the user's saved STRC is valid: 100,000 stars, 447 heroes, correct v6 size, plus recipe sidecar and activePath.
- Save As now opens a filename TEXT_ENTRY dialog, rejects invalid names without saving, drains completion, then requests overwrite confirmation. Browsing root no longer affects the save destination.
- Concrete StatusMessage with the actual path is preferred and drawn once; `{path}` is not displayed.
- Catalogs passes 15/15 cases and 218/218 checks, with zero allocations across 1,100 idle/pending-dialog draws. Full CTest passes 30/30 in 7.83 s.

### Ready for OG Runtime Checkpoint
Test on OG 1.10.163 with Community Shaders off:
1. Rendering EV/PSF still work and persist.
2. Catalogs page lists game/user catalogs; refresh, selection, Open Folder, load/save/delete/protection confirmations work.
3. Generator shows all 21 fields; select **New**, generate a 1,000-star catalog, confirm background completion and automatic preview, then revert.
4. Save As writes `.bin` plus `.recipe.json` under `Documents/My Games/Fallout4/F4SE/StarrySkies/Catalogs`; reload it and restart to verify draft/active-path persistence.
5. Focused preview opens/closes and releases focus correctly; overwrite/delete/unlock confirmations do not bypass protected files.
6. Inspect F4SE logs for generator initialization, preview publication, worker/thread, or fallback errors. AE remains metadata-only.
