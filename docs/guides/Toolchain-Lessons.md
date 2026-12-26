# Toolchain Lessons — Papyrus, Spriggit, RobCo

Hard-won FO4 modding toolchain lessons. Read when compiling scripts, editing the plugin
tree, or writing RobCo patcher inis. (HUD widget / SWF tooling lives in
`HUDFramework-Integration.md`.)

## Papyrus compilation

- Env setup script `C:\Users\Matt\source\repos\TOOLS\prepare_caprica_build_environment.ps1`
  builds `FO4BaseScripts_F4SE_Merged`, patched-mod script stubs, and Caprica stubs —
  run once, and again after F4SE/base-script updates.
- **Caprica 0.3.0 cannot write `.pex` for two-level namespaces** (`Fragments/Quests`,
  `Fragments/Terminals`, etc.) — compile succeeds, then `ios_base::failbit set: iostream
  stream error` and no output. Reproduced with vanilla fragments. **Use the CK
  `PapyrusCompiler.exe`** (`C:\Program Files (x86)\Steam\steamapps\common\Fallout 4
  1946160\Papyrus Compiler\`) for all `Fragments/*` scripts:
  `PapyrusCompiler.exe <file.psc> -i=".;<imports>" -o="<out>" -f="<flags>"`.
  CK-built output is also preferable for verification fidelity generally (the originals
  are CK-built; Champollion mangles some Caprica codegen, e.g. if/else chains).
- **Caprica `-o` paths must not contain spaces** (same failbit). Stage compiles to a
  no-spaces dir under `build/` and copy into the deploy tree.
- Don't pass `-i "."` alongside the automatic cwd import — compile from
  `Scripts/Source/User/` and let Caprica add cwd itself.
- Standard CK compile line (run from the deploy tree's `Scripts/Source/User`):
  `PapyrusCompiler.exe "<Namespace>\<script>.psc" -i="C:\Users\Matt\source\repos\TOOLS\FO4BaseScripts_F4SE_Merged;.;<extra stubs>" -o="<build out dir>" -f="C:\Users\Matt\source\repos\TOOLS\FO4BaseScripts_F4SE_Merged\Institute_Papyrus_Flags.flg"`

## Champollion (decompile + verify)

- CLI: `Champollion.exe <file.pex> -p <outdir> --no-debug-line` — `-p` is the **psc
  output dir**; the pex is a positional arg. `-d` is `--debug-funcs`, not output.
- Champollion decompiles CK-compiled output cleanly; diff with `#DEBUG_LINE_NO`
  comments stripped (`sed 's/ ; #DEBUG_LINE_NO:[0-9]*//'`) or pass `--no-debug-line`.
- For Champollion sources that send/register custom events, CK/Caprica may need the
  omitted `CustomEvent <Name>` declarations restored and Champollion's stored names
  rewritten to source names (Champollion emits them qualified lowercase, e.g.
  `"somescript_MyEvent"` → `"MyEvent"`). Also drop bogus `as ScriptObject` casts on
  typed event senders; CK re-emits equivalent bytecode, so old/new Champollion diffs
  remain clean.

## Spriggit 0.40.1

- **Use the wrappers, not the raw CLI:** `ESP2YAML.ps1 <plugin> <tree>` serializes and
  `YAML2ESP.ps1 <tree> <plugin>` rebuilds. Both live in
  `C:\Users\Matt\source\repos\TOOLS\Spriggit`. Serialization defaults to Fallout 4,
  `Spriggit.Yaml.Fallout4`, and package version `0.40.1`; deserialization auto-detects
  package/version from the tree's `spriggit-meta.json`.
- Keep the original plugin filename when rebuilding: Spriggit derives the mod key from
  the output filename, so renaming it rewrites self-references and record filenames.
- Round-trip verification: re-serialize the built esp with `ESP2YAML.ps1` to a temp dir
  and `diff -r --strip-trailing-cr` against the tree. Benign diffs: a `-0`→`0` float
  formatting diff in unrelated worldspace records, and a few empty dirs. On large DLC
  esms spriggit's post-serialize sanity-check throws "unsupported compression method" —
  the trees are complete; treat the check as advisory there.
- Authoring an `.esl`: the light-plugin flag is `ModHeader: Flags: - Small` in
  `RecordData.yaml` (verify the built binary header bytes 8–11 read `0x200` — guessed
  keys like `ModHeaderFlags` are silently ignored).
- A true `.esl` is engine-sorted ahead of ALL `.esp` files regardless of MO2 position —
  if another mod must not win, ship an ESL-flagged `.esp` instead (Small flag on a
  `.esp` extension keeps it freely sortable).
- Quest `ScriptObjectProperty` entries serialize **sorted alphabetically by Name** —
  insert new bindings in sorted position to keep round-trip diffs clean.
- **New YAML files must be CRLF** to match the tree (else round-trips show EOL-only
  diffs; some older tree files are LF-only from python edits — check with `tr -d '\r'`
  before assuming a real diff).
- **Vanilla/DLC override YAMLs must be normalized to the serializer's English-only
  form.** Records copied from the `FO4-Extracted_Vanilla_Items` trees carry
  multi-language `Values:` name blocks, but a deserialized esp stores English-only —
  after building, re-serialize the esp and copy the round-trip files back over the
  tree's overrides, else every future round-trip diff shows 100+ spurious localization
  diffs.

## RobCo Patcher

- Layout: `Data/F4SE/Plugins/RobCo_Patcher/<category>/<mod folder>/<file>.ini`; an ini
  named after a plugin (`Fallout4.esm.ini`) loads only when that plugin is active; nest
  in your own subfolder to avoid MO2 filename collisions. Full per-category syntax lives
  in the KB mirror `FO4ModdingDocs&Resources/RobCoPatcher_REF/`.
- RobCo has **no projectile Type/model operations** and cannot repoint OMOD
  `OverrideProjectile` form properties — record-carrying changes (Beam→Missile
  conversion, tracer NIFs) must ship in a plugin, not a RobCo ini.
- The Ingestible Patcher (`RobCo_Patcher/ingestible/`, `keywordsToAdd` +
  `filterByAlchs/Keywords*/Mgefs*`) can keyword-tag mod-added foods at load via
  plugin-gated inis — the standard path for making third-party ingestibles visible to
  keyword-driven need/survival systems.

## Editing pitfalls

- **Edit-tool pitfall in mixed-EOL files:** in regions where Read shows `\r` suffixes,
  putting `\r` escapes in `new_string` writes *literal* backslash-r text (compile error:
  `mismatched character 'r' expecting '\n'`). Anchor single lines without `\r` in
  `old_string` and keep `new_string` LF-only; clean up stray bytes with python if
  needed.
- Git Bash mangles backslashes in `sed` replacement strings — for YAML edits involving
  Windows paths (`effects\...nif`), use python heredocs instead.

## MCM plumbing

- A script can `RegisterForExternalEvent("OnMCMSettingChange|<ModName>",
  "OnMCMSettingChange")` itself (no need to extend the mod's MCM script); the `id`
  field on a config.json control is what arrives as the event's `id` arg.
