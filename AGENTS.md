# Agent Instructions — <PROJECT_NAME> (Fallout 4 mod)

> **TEMPLATE — fill in on first session.** Replace every `<PLACEHOLDER>` token, delete
> sections that don't apply (e.g. HUD widgets if the mod has no SWFs), and add the
> project-specific rows to §1 and §5. The companion docs under `docs/guides/` are
> general FO4 modding knowledge and apply as-is.
>
> First-session checklist:
> 1. Fill in the project layout table (§1) with the real mod folder / plugin / namespace.
> 2. Serialize the plugin with `ESP2YAML.ps1 <plugin> spriggit/<PLUGIN_NAME>/`.
> 3. If the mod ships compiled-only, decompile all `.pex` with Champollion to
>    `references/decompiled/` and note it in §1.
> 4. Create `docs/HANDOFF.md` and `docs/PROGRESS_LOG.md` from the skeletons in
>    `docs/` and record the bootstrap.
> 5. If the mod includes a native F4SE C++ plugin, record the CommonLibF4 fork and
>    full commit, target runtime/test matrix, and project/third-party license files.

## 1. Project Layout

Fallout 4 mod project. Project root = the folder containing this `AGENTS.md`.

| What | Where |
|------|-------|
| Original mod tree (mirrors `Data/`) — **read-only** | `<MOD_FOLDER> - Main File/` |
| Patched mod output (deployment target) | `<MOD_FOLDER> - PATCHED/` |
| Canonical Papyrus source | `<MOD_FOLDER> - PATCHED/Scripts/Source/User/` |
| Canonical plugin source (Spriggit YAML trees) | `spriggit/<PLUGIN_NAME>/` |
| Compiled scripts extracted from the original ba2 — **read-only ground truth** | `references/pex-original/` (create at bootstrap if the mod ships compiled-only) |
| Champollion decompiles (read-only reference) | `references/decompiled/` |
| MCM config (patched, if any) | `<MOD_FOLDER> - PATCHED/MCM/Config/<PLUGIN_NAME>/config.json` |
| HUD widget SWFs (deployed, if any) | `<MOD_FOLDER> - PATCHED/Interface/<WIDGET_DIR>/` (sources: `build/hudwidgets/`) |
| Build artifacts / compile staging (never deployed as-is) | `build/` |
| Version history (user-managed snapshots) | `VersionBackup/v<N>` |

> Convention note: the mod folder name, the Papyrus script namespace, and the plugin
> name are frequently **not** the same string — record all three explicitly here.

If the mod ships compiled-only (no `.psc` sources), the original `.pex` files are
ground truth and Champollion decompilation is the read path — see §2 and §4.

## 2. Hard Constraints

- **Spriggit is the plugin toolchain, end to end.** The canonical plugin source is the
  Spriggit YAML tree (`spriggit/`); the binary `.esp` is a build artifact. Use
  `ESP2YAML.ps1 <plugin> <tree>` to serialize and `YAML2ESP.ps1 <tree> <plugin>` to
  rebuild. Edit YAML, rebuild, verify by round-trip. No manual CK/xEdit steps.
- **Decompiled `.psc` is never canonical source**, with one exception: when a mod ships
  without sources, decompiled `.psc` files are the *working* source for patches — edit
  copies in the PATCHED source tree, treat the original `.pex` as ground truth, and
  verify via bytecode diff after recompiling.
- **Never modify the originals** in `<MOD_FOLDER> - Main File/` or `references/pex-original/`;
  all patched artifacts go under `<MOD_FOLDER> - PATCHED/` (or `build/` for intermediates).
- **No `git commit` / `push` / `reset` / `rebase`** without explicit user approval.
- **Version backups:** the user snapshots the deployable build to `VersionBackup/v<N>` at
  each in-game-test milestone. When delivering a deployable change, remind the user to
  snapshot (note the next version number). Treat `VersionBackup/` as read-only.
- Windows + Git Bash environment; quote all paths containing spaces.
- Preserve public script interfaces when refactoring; make the smallest change that
  achieves the task.
- **Native F4SE C++ plugins:** prefer
  [LucaDotGit/CommonLibF4](https://github.com/LucaDotGit/CommonLibF4) (the All
  Versions/AV fork) when one DLL must support OG/NG/AE. Pin a full commit and enable
  only intentionally supported runtimes. Ship Query + Load + Version for the standard
  AV setup; add Preload only for preload-safe initialization. Verify exports and
  VersionData before runtime testing, and test every advertised runtime/feature.
- **Native plugin licensing:** LucaDotGit/AV is MIT. Include its copyright and
  permission notice with copied source or statically linked binary distributions;
  AV alone does not require GPLv3. State the project's license, inventory other
  dependencies, and ship `LICENSE` + `THIRD_PARTY_NOTICES.md`. Do not copy the current
  northaxosky template or substitute Dear-Modding-FO4 without an explicit GPL and
  runtime-metadata review. Full rules:
  `02-F4SE-Plugin-Development/F4SE-Plugin-Source-Of-Truth.md` in the KB located in §6.

## 3. Toolchain — Must Know

| Tool | Path | Purpose |
|------|------|---------|
| Caprica 0.3.0 | `C:\Users\Matt\source\repos\TOOLS\Caprica\Caprica.exe` | Papyrus compiler (see Toolchain-Lessons doc before use) |
| CK `PapyrusCompiler.exe` | `C:\Program Files (x86)\Steam\steamapps\common\Fallout 4 1946160\Papyrus Compiler\` | Preferred compiler for verification fidelity; **required** for `Fragments/*` |
| Champollion 1.3.2 | `C:\Users\Matt\source\repos\TOOLS\Champollion V1.3.2\Champollion.exe` | PEX decompiler; old-vs-new bytecode diffs |
| Spriggit wrappers 0.40.1 | `C:\Users\Matt\source\repos\TOOLS\Spriggit\ESP2YAML.ps1` and `YAML2ESP.ps1` | Plugin ↔ YAML |
| Flex SDK 4.6 + JPEXS FFDec | `TOOLS\FlexSDK46`, `TOOLS\JPEXS` | HUD widget SWF compile/verify (details in HUD docs) |
| Ghidra 12.1.4 + matching GhidraMCP extension/backend | Installed locally; MCP sees the active Ghidra tab | Native reverse engineering; call `get_program_info` before every new program/tab and default to read-only analysis |

Key references, pre-built for search:

- **Vanilla `Fallout4.esm` + all 6 DLC esms, Spriggit-serialized**:
  `C:\Users\Matt\source\repos\FO4-Extracted_Vanilla_Items\` — grep/read for FormIDs,
  EditorIDs, record defaults, quest stages/aliases, script property bindings.
- **Vanilla + F4SE Papyrus sources**:
  `C:\Users\Matt\source\repos\TOOLS\FO4BaseScripts_F4SE_Merged`.

## 4. Build & Verify Loop

1. Decompile the target `.pex` with Champollion; edit the `.psc` copy in the PATCHED
   source tree, never the raw decompile.
2. Compile from `Scripts/Source/User/` with `FO4BaseScripts_F4SE_Merged` as the first
   import; `-o` to a no-spaces dir under `build/`; don't bulk-compile trees containing
   `TIF/` or `Fragments/`. **Consult `docs/guides/Toolchain-Lessons.md` before
   compiling — Caprica has fatal namespace/path pitfalls.**
3. Copy the resulting `.pex` into the deployment tree (`<MOD_FOLDER> - PATCHED/Scripts/...`).
4. Verify every patched `.psc` has a matching deployed `.pex`, and the patched tree
   overlays the original mod cleanly.
5. Champollion-decompile old and new `.pex` and diff — only the intended change may appear.
6. Plugin changes: edit the YAML tree, run `YAML2ESP.ps1 <tree> <PATCHED/plugin.esp>`,
   re-serialize with `ESP2YAML.ps1` to a temp dir, and diff against `spriggit/` for a
   clean round-trip. Keep the original plugin filename.
7. Native F4SE DLLs: use the project's pinned AV/CMake configuration, run its automated
   tests, inspect COFF exports and VersionData, and compare built/staged DLLs by SHA-256.
   Exercise the real scenario on each claimed runtime and record unperformed checks.

## 5. Companion Documents — Read Per Task

| Doc | Read when |
|-----|-----------|
| `docs/guides/Toolchain-Lessons.md` | Compiling Papyrus, Spriggit round-trips, RobCo inis, MCM plumbing, EOL/edit pitfalls |
| `docs/guides/HUDFramework-Integration.md` | Touching HUD widget SWFs or HUDFramework messaging |
| `docs/guides/HUD-Widget-Tinting.md` | Widget colors/tint, crosshair-tint inheritance, widget positioning internals |
| `docs/HANDOFF.md` | Every session start — current state |
| `docs/PROGRESS_LOG.md` | Chronological history of all changes and investigations |
| KB `02-F4SE-Plugin-Development/F4SE-Plugin-Source-Of-Truth.md` | Any native F4SE C++ work — AV fork/pin, exports, runtime metadata, Address Library, licensing and release checks |

Add project-specific docs (system architecture, record-ID allocation maps, etc.) to
this table as the project grows.

## 6. Knowledge Base — Search Before Asking

Local FO4 modding KB: `C:/Users/Matt/source/repos/FO4ModdingDocs&Resources`

- Start: `index.md` (topic → file map) and `DOC-AGENTS.md` (navigation).
- Full-text search: run `.venv\Scripts\python.exe scripts\search_library.py` in that
  repo (see `meta/Hybrid-Search-Pipeline-README.md`).
- Native reverse engineering / GhidraMCP: read
  `02-F4SE-Plugin-Development/05-Key-References/FO4-Reverse-Engineering-Workflow.md`
  before analyzing native code. Follow its program-identity and tab-handoff protocol.
- AE-to-OG native plugin porting: also read
  `02-F4SE-Plugin-Development/05-Key-References/FO4-OG-Porting-Playbook.md`
  before mapping addresses, hooks, vtables, or compatibility shims.
- Covers: Papyrus language, Caprica, F4SE/C++ plugins, native reverse engineering
  and porting, MCM, xEdit/records, Spriggit, Champollion, PrismaUI F4, AAF and
  framework integrations, vanilla script catalog.

## 7. Workflow Entry Point

1. Read `docs/HANDOFF.md` for current state.
2. Classify the request and follow the matching template in
   `C:/Users/Matt/source/repos/META-PROMPTS/TEMPLATES/` (`Router.md` →
   design/bugfix/bootstrap/plan-implementation/exploration).
3. Make plugin changes directly in the Spriggit YAML tree (`spriggit/`) and rebuild the
   binary plugin with `YAML2ESP.ps1` — the tree itself is the record of plugin state.
4. Session artifacts go in `docs/notes/active/YYYY-MM-DD_[Type]_[Description]/`.
5. On completion, update `docs/PROGRESS_LOG.md` and `docs/HANDOFF.md`, and keep the
   relevant companion doc (§5) in sync.

> **Living document:** keep `AGENTS.md` lean — every-session essentials only. Lessons
> and technique detail go into the companion docs under `docs/guides/`; generic FO4
> knowledge goes in the KB, not here.
