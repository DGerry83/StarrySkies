# Bugfix Contract: Catalog Save UX and Path Status
## Date: 2026-12-27

### Evidence
- `MyStarfield.bin` and `.recipe.json` exist in the expected Documents user catalog directory; settings activePath confirms the save.
- CatalogView resolves `$status.catalogSaved` as `Catalog saved to {path}.` and also prints StatusMessage, producing duplicate text. StatusMessage now contains the actual path supplied by the presenter.
- Save As currently opens only an overwrite confirmation and relies on a separate filename field/root controls, which is unclear.

### Required changes
- Status rendering prefers concrete StatusMessage over translation templates and prints it once. Parent supplies the actual saved path in StatusMessage.
- Save As opens a DMUI `TEXT_ENTRY` dialog with the current filename, allowing the user to edit it. On submit, validate through the presenter. Then use the existing overwrite confirmation before `SaveAs(true)`.
- Remove the standalone filename input from Catalogs. Save As always writes to the Documents user catalog root regardless of which root is being browsed. Keep Save in place and its overwrite confirmation.
- Use fixed buffers and raw dialog lifecycle only. Invalid filename produces field/status feedback without saving. Cancel at either stage does nothing.
- Keep user/game browsing, loading, deletion, protection, and zero-allocation behavior.

### Verification
- Focused tests cover text-entry edit/submit/cancel, overwrite second stage, invalid name, actual path shown once, browsing-root independence, and no steady-state allocations.
- Full CTest and deployed OG runtime build.
