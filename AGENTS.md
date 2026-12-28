# Agent Instructions — Starry Skies (Fallout 4 mod)

## Project Overview

- **Purpose:** Replace the vanilla star dome with real-time catalog-driven Gaussian splats, then add DMUI rendering controls and procedural catalog authoring.
- **Technology:** C++23, F4SE, D3D11 immediate context, HLSL, STRC/JSON, DMUI raw C ABI.
- **Project root:** `C:/Users/Matt/source/repos/Starry Skies`
- **Design authority:** `.flybywire/active/2026-12-26_DesignSpec_StarrySkies/DESIGN_SPEC.md` (approved).
- **Implementation plan:** `.flybywire/active/2026-12-26_NewProject_StarrySkies/IMPLEMENTATION_PLAN.md`.
- **License:** GPL-3.0; see `LICENSE`, `THIRD_PARTY_NOTICES.md`, and `DATA_LICENSE.txt`.

## Repository Layout

- `src/Core/` — domain logic; no Application or Infrastructure dependencies.
- `src/Application/` — use cases, presenters, service interfaces; depends on Core only.
- `src/Infrastructure/` — F4SE, D3D11, DMUI, persistence, logging; depends on Core + Application.
- `src/main.cpp` — F4SE exports and entry points.
- `src/Composition.cpp` — only concrete-infrastructure construction site.
- `tests/` — mirrors source layers.
- `assets/` — default catalogs, config schemas, translations, static data/templates.
- `shaders/` — HLSL sources compiled at build time.
- `references/` — documentation for read-only external evidence.
- `build/` — generated build trees; never deploy directly.
- `dist/StarrySkies-DEV/` — MO2-symlinkable development deployment; contains `F4SE/Plugins/StarrySkies.dll` directly and receives rebuilt DLLs.
- `.flybywire/` — active/finished sessions, knowledge, indices.
- `docs/plans/` — project plans and research.

## Runtime and Dependency Matrix

| Item | Value |
|---|---|
| Supported runtimes | OG 1.10.163 and AE 1.11.240 only; NG unsupported |
| MVP runtime | OG 1.10.163 only |
| CommonLibF4 | LucaDotGit/CommonLibF4 AV, commit `e337150ac993daaa9d089fcddf7a6ce9a6bad42f` |
| AV runtime switches | OG=ON, AE=ON, NG=OFF, VR=OFF |
| Loader exports | Query + Load + Version; no Preload |
| TheStars | `1993eafb5f930ba3b36c513d7a7cae8932992e40`; source-tree integration, generator excluded from default build |
| DMUI API | `acabd633c9d3b9c774247c635b6fe2a22f9807ea`, ABI 2.2, optional at runtime |
| Community Shaders | Not a dependency; develop with CS off, test CS on later |
| Upscaling | Record FSR/DLSS status; not a release blocker |

## Build & Verify Commands

CMake 4.3+, Visual Studio 18 2026 MSVC, Python 3.11+, and `C:/vcpkg` are required. The preset uses the Visual Studio generator:

```bash
cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release
```

If CMake is not on PATH, use:

```text
C:/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe
```

The post-build verifier checks COFF exports and packed OG/AE `PluginVersionData`:

```bash
python tools/verify_plugin.py --dll build/windows-msvc-release/bin/RelWithDebInfo/StarrySkies.dll --readobj "C:/Program Files/LLVM/bin/llvm-readobj.exe"
```

Test command: `ctest --test-dir build/windows-msvc-release -C RelWithDebInfo --output-on-failure`. Runtime plugin-load and in-game tests are not performed by the skeleton build.

## Hard Constraints

- Preserve strict Core ← Application ← Infrastructure dependency direction.
- Keep D3D/F4SE/DMUI/Windows types out of Core and Application interfaces.
- No second device, deferred context, Papyrus frame loop, NG support, custom baseline NIF/property/ESP, or runtime downloads.
- OG native work comes before AE. Stop and request the correct Ghidra tab for every OG/AE context or switch, then call `get_program_info` before any other Ghidra operation. Default to read-only analysis.
- Candidate OG hook `0x14287ede0` is unverified until exact bytes, thread, state, and runtime behavior pass G4. Do not implement hooks based only on the research note.
- Keep render-hot-path allocation/I/O bounded; restore all modified D3D state on every exit path. Depth and motion vectors are mandatory.
- Preserve original game archives, executables, captures, and external checkouts. Use `build/` for intermediates and `dist/` for deployment staging.
- Use TheStars only at the recorded full commit; never track its moving branch. Verify changes after every pin bump.
- Community Shaders remains off until the baseline is hardened. Avoid interop patches unless direct evidence requires a small change.
- Commit and push after each completed chunk, as authorized by the user. Never reset/rebase without separate approval. Remote git history is the deployment history; local `VersionBackup/` snapshots are not required.
- Include all required license and data notices with source and binary distributions.

## Companion Documents

| Document | Read when |
|---|---|
| `docs/HANDOFF.md` | Every session start |
| `docs/PROGRESS_LOG.md` | Chronological change/evidence history |
| Approved `DESIGN_SPEC.md` | Scope, behavior, UI, assets, settings, dependencies, acceptance gates |
| `IMPLEMENTATION_PLAN.md` | Components, interfaces, file layout, milestone dependencies |
| `docs/guides/Toolchain-Lessons.md` | Papyrus/Spriggit tasks or general toolchain pitfalls |
| KB `02-F4SE-Plugin-Development/F4SE-Plugin-Source-Of-Truth.md` | Native F4SE work, AV metadata, Address Library, exports, licensing |
| KB `02-F4SE-Plugin-Development/05-Key-References/FO4-Reverse-Engineering-Workflow.md` | Any native RE/Ghidra work |
| KB `02-F4SE-Plugin-Development/05-Key-References/FO4-OG-Porting-Playbook.md` | AE-to-OG address/hook/vtable mapping |

Local KB root: `C:/Users/Matt/source/repos/FO4ModdingDocs&Resources`. Start at `index.md` and `DOC-AGENTS.md`.

## Workflow Entry Point

1. Read `docs/HANDOFF.md`.
2. Route tasks through `C:/Users/Matt/source/repos/FlyByWire/versions/v3/Router.md` and its shared protocols.
3. Execute the approved plan through `PlanImplementation.md` after bootstrap approval. Each milestone maps to G1–G9; do not start a group until its prerequisite is verified.
4. Session artifacts belong in `.flybywire/active/YYYY-MM-DD_[Type]_[Description]/`.
5. Commit and push each completed chunk. Update `docs/HANDOFF.md`, `docs/PROGRESS_LOG.md`, and relevant companion documents.
