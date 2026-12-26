# Starry Skies — Content, Asset, and String Inventory

Status: Phase 5 candidate for user confirmation. Paths use Windows installation layout. The final catalog packaging decision is intentionally deferred until just before Nexus release.

## 1. Asset inventory and sources

| Asset | Destination | Source / policy |
|---|---|---|
| Native plugin | `Data/F4SE/Plugins/StarrySkies.dll` | New Starry Skies C++ code plus pinned TheStars/AV code and required notices |
| Default real catalog | `Data/StarrySkies/Catalogs/RealSky.bin` | TheStars pinned asset; HYG CC BY-SA 4.0 attribution |
| Default generation recipe | `Data/StarrySkies/Config/default.recipe.json` | TheStars pinned recipe, schema v1 / algorithm v1 |
| Recipe schema | `Data/StarrySkies/Config/recipe.schema.json` | TheStars pinned schema |
| Settings schema | `Data/StarrySkies/Config/settings.schema.json` | New Starry Skies schema v1 |
| English translations | `Data/Interface/Translations/StarrySkies_en.txt` | New DMUI-compatible keys from this inventory |
| Project license | `LICENSE` | GPL-3.0, user-confirmed |
| Dependency/data notices | `THIRD_PARTY_NOTICES.md`, `DATA_LICENSE.txt` | TheStars, AV, DMUI API, fmt/spdlog/nlohmann-json as applicable, HYG and any selected catalog data |
| Documentation | `README.md`, `CHANGELOG.md` | Install/build/compatibility/configuration and release notes |
| Shaders | Embedded in DLL | Adapted TheStars HLSL for engine projection, depth and motion vectors plus linear custom bloom; compiled at build time, no loose shader pack required |
| Optional expanded catalogs | Undecided | Choose bundled Tycho-2 packages versus TheStars download links just before Nexus release |
| User catalogs/recipes | Documents catalog directory only | Created by players, never shipped as default content |

No new NIF, texture, icon, font, sound, music, cursor, SWF, MCM config, Papyrus script, or ESP is required for the baseline. Vanilla `Stars.nif` remains a game asset and is not redistributed. DMUI supplies host theme, navigation, and icons. No placeholder art is shipped; development can use the deterministic default procedural recipe and the vanilla fallback without adding temporary assets.

## 2. Navigation and common strings

| Key | English text |
|---|---|
| `app.name` | Starry Skies |
| `app.open` | Open Starry Skies |
| `app.togglePreview` | Toggle Preview |
| `app.version` | Version {version} |
| `app.repository` | Project repository |
| `app.licenses` | View licenses and attribution |
| `page.rendering` | Rendering |
| `page.catalogs` | Catalogs |
| `page.generator` | Generator |
| `page.diagnostics` | Diagnostics |
| `common.close` | Close |
| `common.cancel` | Cancel |
| `common.open` | Open |
| `common.overwrite` | Overwrite |
| `common.revert` | Revert |
| `common.resetDefaults` | Reset to Defaults |
| `common.resetStats` | Reset Statistics |
| `common.openLogFolder` | Open Log Folder |
| `common.fileName` | File name |
| `common.directory` | Directory |
| `common.userCatalogs` | User Catalogs |
| `common.gameCatalogs` | Game Catalogs |
| `common.notApplicable` | Not applicable |

## 3. Rendering strings

| Key | English text |
|---|---|
| `render.starSizeMode` | Star Size Mode |
| `render.sizeAngular` | Angular (arcminutes) |
| `render.sizeLegacy` | Legacy (pixels) |
| `render.starSoftness` | Star Softness |
| `render.starSoftnessTip` | Gaussian PSF kernel width in arcminutes or pixels; this is not a physical stellar disk size. |
| `render.exposure` | Exposure |
| `render.exposureTip` | Exposure in EV stops. |
| `render.bloomMode` | Bloom Mode |
| `render.bloomGame` | Game |
| `render.bloomCustom` | Custom |
| `render.bloomOff` | Off |
| `render.bloomModeTip` | Game uses the existing game bloom chain. Custom uses star-only linear bloom after game bloom extraction. Off prevents bloom on stars. |
| `render.customBloomPipeline` | Custom Bloom Pipeline |
| `render.bloomClassic` | Classic (Spiky) |
| `render.bloomSoft` | Soft HDR |
| `render.bloomThreshold` | Bloom Threshold |
| `render.bloomThresholdTip` | Custom-mode HDR values above this threshold contribute to bloom. Game mode uses the game's threshold. |
| `render.bloomIntensity` | Bloom Intensity |
| `render.bloomIntensityTip` | Custom-mode bloom contribution strength. Game mode uses the game's intensity. |
| `render.extinction` | Atmospheric Extinction |
| `render.extinctionTip` | Flat manual attenuation; no physical atmosphere is simulated. Off disables the effect. |
| `render.dimming` | Glare / Planetary Dimming |
| `render.dimmingTip` | Flat manual attenuation; no sun or planet is simulated. Off disables the effect. |
| `render.rotationX` | Rotation X (Tilt) |
| `render.rotationY` | Rotation Y (Yaw) |
| `render.rotationZ` | Rotation Z (Roll) |
| `render.rotationTip` | Align catalog directions before applying the game's sky rotation. |
| `render.rotationSection` | CATALOG ROTATION |
| `render.section` | RENDERING |

Tonemapping and output transform are intentionally fixed to Off and Linear inside Starry Skies; ACES and sRGB controls are not exposed because the game owns those downstream operations. Depth testing and motion vectors are mandatory renderer behavior, not optional settings.

## 4. Catalog strings

| Key | English text |
|---|---|
| `catalog.section` | Star Catalog |
| `catalog.active` | Active Catalog |
| `catalog.none` | (None) |
| `catalog.displayName` | Display Name |
| `catalog.fileName` | Filename |
| `catalog.defaultFileName` | MyStarfield |
| `catalog.defaultDisplayName` | Procedural Sky |
| `catalog.readOnly` | Read-Only Protection |
| `catalog.readOnlyPrefix` | [RO]  |
| `catalog.save` | Save |
| `catalog.saveAs` | Save As... |
| `catalog.saveAsTitle` | Save Catalog As |
| `catalog.new` | New |
| `catalog.load` | Load |
| `catalog.loadTitle` | Open Catalog |
| `catalog.openFolder` | Open Folder |
| `catalog.delete` | Delete Catalog |
| `catalog.unlock` | Unlock for Editing |
| `catalog.loadRecipe` | Load Generation Recipe... |
| `catalog.saveRecipe` | Save Generation Recipe |
| `catalog.recipeSaveTitle` | Save Generation Recipe |
| `catalog.revertPreview` | Revert to Previous Catalog |
| `catalog.unsaved` | Unsaved |
| `catalog.readOnlyTip` | Protected catalogs require explicit unlock before editing or overwriting. |

## 5. Generation strings

The canonical TheStars source has **20 editable generation fields plus `generation.algorithmVersion`**. Earlier research text saying 22 was incorrect. Full parity means every field below, with the pinned source's ranges/defaults and cross-field validation.

| Key | English text |
|---|---|
| `section.mainGeneration` | MAIN GENERATION |
| `section.advancedGeneration` | ADVANCED GENERATION |
| `section.galacticStructure` | GALACTIC STRUCTURE |
| `generation.seed` | Catalog Seed |
| `generation.seedTip` | Random seed for deterministic star placement. |
| `generation.randomizeSeed` | Randomize Seed |
| `generation.size` | Catalog Size |
| `generation.sizeTip` | Number of stars to generate. |
| `generation.minMagnitude` | Min Magnitude |
| `generation.maxMagnitude` | Max Magnitude |
| `generation.magnitudeTip` | Apparent visual magnitude; lower values are brighter. |
| `generation.heroCount` | Hero Star Count |
| `generation.heroCountTip` | Number of prominent bright stars. |
| `generation.mainSequence` | Main Sequence Strength |
| `generation.mainSequenceTip` | 0.0=Unconstrained, 1.0=Strict magnitude/temperature correlation. |
| `generation.redGiant` | Red Giant Frequency |
| `generation.redGiantTip` | Frequency of red-giant stars from 0 (none) to 1 (maximum). |
| `generation.colorSaturation` | Color Saturation |
| `generation.colorSaturationTip` | 0.5=Realistic, 1.0=Natural, 2.0=Vivid, 4.0=Hyper-saturated. |
| `generation.magnitudeBias` | Brightness Distribution |
| `generation.magnitudeBiasTip` | Controls the distribution of apparent visual magnitudes. |
| `generation.populationBias` | Stellar Population |
| `generation.populationBiasTip` | Shift toward older/red or younger/blue stars. |
| `generation.clustering` | Star Clustering |
| `generation.clusteringTip` | Strength of hierarchical spatial clustering. |
| `generation.discFlatness` | Disc Flatness |
| `generation.discFalloff` | Disc Falloff |
| `generation.bandBoost` | Band Boost |
| `generation.bandSharpness` | Band Sharpness |
| `generation.bulgeIntensity` | Bulge Intensity |
| `generation.bulgeWidth` | Bulge Width |
| `generation.bulgeHeight` | Bulge Height |
| `generation.bulgeSoftness` | Bulge Softness |
| `generation.bulgeNoiseScale` | Bulge Noise Scale |
| `generation.bulgeNoiseStrength` | Bulge Noise Strength |
| `generation.galacticTip` | Controls deterministic galactic distribution and shape. |
| `generation.generate` | Generate Catalog |
| `generation.generating` | Generating... |
| `generation.cancel` | Cancel |

## 6. Status and confirmation strings

| Key | English text |
|---|---|
| `status.ready` | Ready |
| `status.noCatalog` | No catalog loaded |
| `status.emptyCatalog` | Empty catalog |
| `status.loadingCatalog` | Loading catalog... |
| `status.savingCatalog` | Saving catalog... |
| `status.generationPending` | Generation settings changed. Generate to apply them. |
| `status.catalogLoaded` | Loaded {name} ({count} stars). |
| `status.catalogSaved` | Catalog saved to {path}. |
| `status.recipeSaved` | Generation recipe saved to {path}. |
| `status.generationComplete` | Generated {count} stars in {milliseconds} ms. |
| `status.generationCancelled` | Generation cancelled. |
| `status.reverted` | Reverted to the previous catalog. |
| `status.defaultsReset` | Rendering settings reset to defaults. |
| `status.dmuiUnavailable` | Dear Modding UI is unavailable. Using file-based configuration. |
| `status.vanillaFallback` | Starry Skies is disabled; using vanilla stars. |
| `confirm.unlock` | Unlock {name} for editing? Changes affect the saved catalog only when you save. |
| `confirm.delete` | Delete {name}? This permanently deletes the catalog file. |
| `confirm.overwrite` | Overwrite existing files? |
| `confirm.resetDefaults` | Reset all rendering settings to their defaults? |
| `confirm.revert` | Discard this preview and restore the previous catalog? |

## 7. Error strings

| Key | English text |
|---|---|
| `error.invalidSettings` | Invalid settings: {details} |
| `error.catalogLoad` | Failed to load catalog {path}: {error} |
| `error.catalogSave` | Failed to save catalog {path}: {error} |
| `error.recipeLoad` | Failed to load generation recipe {path}: {error} |
| `error.recipeSave` | Failed to save generation recipe {path}: {error} |
| `error.settings` | Settings could not be read or saved: {error} |
| `error.realSkyMissing` | The default RealSky catalog is missing. Restore Data/StarrySkies/Catalogs/RealSky.bin or select another catalog. |
| `error.deviceRemoved` | The graphics device was lost. Starry Skies has switched to vanilla stars. |
| `error.unsupportedRuntime` | Starry Skies supports Fallout 4 1.10.163 and 1.11.240. This runtime is unsupported; no hooks were installed. |
| `error.readOnly` | Catalog is read-only; unlock before editing generation settings. |
| `error.saveLocation` | Catalogs must be saved under the Starry Skies user catalog directory. |
| `error.fileNameRequired` | Enter a file name. |
| `error.fileExtension` | Choose a {extension} file. |
| `error.directoryMissing` | The selected directory does not exist. |
| `error.generation` | Generation failed: {error} |

Underlying TheStars validation errors retain their specific field/path messages and may be substituted for `{error}` or `{details}` without discarding diagnostic context.

## 8. Diagnostics strings

| Key | English text |
|---|---|
| `diagnostics.gpuTimings` | GPU Timings |
| `diagnostics.catalogStars` | Catalog Stars |
| `diagnostics.visibleStars` | Visible Stars |
| `diagnostics.frameTime` | Frame Time |
| `diagnostics.starSplat` | Star Splat |
| `diagnostics.bloomPrefilter` | Bloom Prefilter |
| `diagnostics.horizontalBlur` | Horizontal Blur |
| `diagnostics.verticalBlur` | Vertical Blur |
| `diagnostics.composite` | Composite |
| `diagnostics.resolution` | Resolution |
| `diagnostics.communityShaders` | Community Shaders |
| `diagnostics.upscaler` | Upscaler |
| `diagnostics.runtime` | Runtime |
| `diagnostics.rendererState` | Renderer State |
| `diagnostics.catalogState` | Catalog State |
| `diagnostics.enabled` | Enabled |
| `diagnostics.disabled` | Disabled |
| `diagnostics.notMeasured` | Not measured |
| `diagnostics.stale` | Stale |

## 9. Voice and tone

Use concise, technical, player-facing language. Keep TheStars terminology for catalog fields, use `Game`, `Custom`, and `Off` for bloom ownership, and explain physical/nonphysical behavior in tooltips. Avoid lore roleplay, jokes, alarmist wording, and claiming that flat attenuation simulates an atmosphere. Errors state the failed operation, path/field where available, and fallback/result. No additional words or phrases are prohibited.
