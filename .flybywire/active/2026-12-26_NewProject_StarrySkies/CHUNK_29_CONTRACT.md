# Chunk Contract: Generator Parity and Runtime Verification
## Date: 2026-12-26
## Chunk ID: C29
## Advances Milestone: G8

### Scope
- Verify complete generator integration, deterministic output, persistence safety, worker supersession, and OG user workflows.

### Automated gates
- Full standard MSVC plugin build and complete CTest pass.
- Same recipe through StarrySkies and pinned TheStars produces identical star fields and generator metadata; repeated generation is deterministic. Cover all 21 fields through focused conversion/generation tests.
- Save→reload preserves all STRC-persisted fields and supported origin/identity rules. Recipe sidecars match the existing JSON schema and round-trip all 22 generation keys including fixed algorithmVersion.
- Newest-wins stress covers running/pending supersession, cancellation, late completion, shutdown, and no post-destroy callbacks.
- Root escape, unsafe filename, read-only/built-in overwrite/delete, failed write, and existing-file preservation tests pass.
- Rendering page contains only exposure, size mode, Angular/Legacy sigma, and Reset. Legacy Custom/Off settings migrate to Game. No custom bloom pipeline remains.
- Deployed DLL exports/version data verify; build/deployed hashes match; translations and RealSky remain staged.

### OG runtime gates
- Rendering EV and PSF controls still apply immediately and persist.
- Catalogs page browses user/game roots; generated output can be saved, reloaded, and selected without manual file copying.
- Generator exposes all 21 fields; a small catalog generates in the background, auto-previews, and can be reverted.
- Save As writes `.bin` plus recipe sidecar under Documents user catalogs; restart restores draft/active path and generated catalog loads.
- Overwrite/delete/revert/unlock confirmations behave correctly; protected game assets remain unchanged.
- Focused preview opens/closes and generator remains usable while generation runs. Logs show no worker/thread/fallback errors.
- Community Shaders remains off. No AE claim is made.

### Deliverables
- Integration/parity report, updated handoff/progress docs, committed/pushed verified chunks, and a fresh MO2 development deployment.
- Stop for user OG runtime inspection; record artistic/performance observations as informational.
