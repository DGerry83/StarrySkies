# Starry Skies — Configuration and Distribution Decisions

## 1. Settings inventory

| Setting | Default | Range/options | Persistence |
|---|---:|---|---|
| Exposure | `5.0 EV` | `-2.0` to `8.0 EV` | `settings.json` |
| Star Size Mode | `Legacy (pixels)` | Angular or Legacy | `settings.json` |
| Angular Sigma | `1.0 arcmin` | `1.0` to `2.0 arcmin` | `settings.json` |
| Legacy Pixel Sigma | `0.5 px` | `0.5` to `4.0 px` | `settings.json` |
| Bloom Mode | `Game` | Game, Custom, Off | `settings.json` |
| Custom Bloom Pipeline | `Soft HDR` | Classic or Soft HDR | `settings.json` |
| Bloom Quality | `SmoothQuarter` | Original or SmoothQuarter | `settings.json` |
| Custom Bloom Threshold | `0.08` linear (`8.0` UI) | `0.0` to `0.1` linear (`0–10` UI) | `settings.json` |
| Custom Bloom Intensity | `0.5` linear (`1.0` UI) | `0.0` to `2.0` linear (`0–2` UI) | `settings.json` |
| Atmospheric Extinction | `0.0` | `0.0` to `2.0`; flat attenuation only | `settings.json` |
| Glare / Planetary Dimming | `0.0` | `0.0` to `2.0`; flat attenuation only | `settings.json` |
| Rotation X/Y/Z | Catalog metadata | `0.0` to `360.0°` each | STRC metadata |
| UI Scale | `100%` | `100/125/150/200%` | `settings.json` |
| Detailed GPU Diagnostics | `false` | Boolean | `settings.json` |
| Active Catalog Path | Built-in expanded 250k | Valid catalog path or empty for default | `settings.json` |
| Preview/UI State | DMUI defaults | Valid workspace state | `settings.json` |
| Generator Recipe | TheStars default | Full schema/algorithm v1 recipe | `settings.json` |

Tonemapping is fixed to Off and output to Linear. Depth testing and motion vectors are mandatory, not settings. Custom bloom controls have no effect in Game or Off mode.

## 2. Persistence and migration

- Main file: `Documents/My Games/Fallout4/F4SE/StarrySkies/settings.json`, schema v1.
- User catalogs: `Documents/My Games/Fallout4/F4SE/StarrySkies/Catalogs/`.
- User-facing recipe sidecars are not read or written; existing sidecar files are preserved.
- Setting changes use a 500 ms debounce and clean-shutdown flush; writes occur away from the render hot path.
- Catalog/settings/recipe writes are atomic.
- Unknown future schema versions are preserved and not overwritten. Known migrations create a `.bak` backup first.
- Invalid input retains the last valid in-memory configuration; startup falls back to defaults and the built-in expanded 250k catalog without rewriting the invalid source immediately.
- No save-game records or state are modified.

## 3. Distribution and versions

Package: `StarrySkies-<version>-win-x64.zip`, with exactly one top-level `StarrySkies/` folder for MO2/manual installation.

Include `README.md`, `LICENSE`, `DATA_LICENSE.txt`, `THIRD_PARTY_NOTICES.md`, `CHANGELOG.md`, all three built-in catalogs, dependency license notices, upstream data notices, and corresponding-source location. Exclude PDBs, logs, captures, test output, and diagnostic DLLs.

Version milestones:

- `0.1.0`: basic catalog rendering
- `0.2.0`: rendering settings UI
- `0.3.0`: full generator UI
- `1.0.0`: OG and AE functionality and compatibility verification complete

Schema changes require documented migration/preservation behavior and changelog entries.

## 4. Compatibility and documentation

- Runtime matrix: OG 1.10.163 and AE 1.11.240 only; NG is unsupported.
- CS is optional. Establish CS-off correctness first, then record CS-on behavior. No interop patch is planned without direct evidence.
- Record FSR/DLSS behavior and limitations; they do not block release.
- DMUI 0.2.5 or newer is required for the optional UI; basic rendering does not require DMUI.
- Document installation, requirements, defaults, compatibility status, settings, generator usage, data licenses, troubleshooting/fallback, source/build instructions, and changelog.
- Keep operational help in tooltips and the Diagnostics page.
