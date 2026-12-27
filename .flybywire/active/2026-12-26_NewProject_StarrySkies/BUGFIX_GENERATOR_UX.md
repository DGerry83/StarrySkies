# Bugfix Contract: Generator UX and Dialog Failure
## Date: 2026-12-27

### Runtime evidence
- DMUI shows duplicate Starry Skies nesting because the client and category share a name. `DMUI_PageDescriptor.categoryId` explicitly permits null/empty for uncategorized pages.
- Generator unlock opens a Working dialog then disables the page. `DmuiGeneratorView::PollActiveDialog` passes `nullptr, 0` to `pollDialogEvent`; DMUI's Client wrapper always supplies a writable buffer. CatalogView already uses a fixed writable buffer.
- No New action exists. Catalog Save and Save As are duplicated between Catalogs and Generator.

### Required changes
- Bridge registers pages with `categoryId=nullptr` and does not register a category. Update affected tests to uncategorized client→pages→actions order.
- Generator polls dialogs with a fixed writable event-text buffer and positive capacity. Add a test that rejects the old null/zero call and verifies pending dialogs do not disable the page.
- Add `GeneratorPresenter::NewCatalog()` and a Generator New button. New creates an empty unprotected Procedural Sky with empty SourcePath, preserves the previous catalog for Revert, marks unsaved/draft dirty, and previews the empty catalog. Reject while generation/catalog work is busy without changing active state.
- Remove catalog Save and Save As buttons/actions from Generator. Catalog file saving belongs only to Catalogs. Generator retains New, Generate/Cancel, Revert, recipe Load/Save, and settings.
- Keep all 21 fields and existing rendering behavior.

### Verification
- Full CTest passes; focused tests cover uncategorized registration, pending dialog buffer, New initial/revert/busy behavior, and absence of Generator catalog save buttons.
- Deploy a fresh OG runtime build and stop for user validation.
