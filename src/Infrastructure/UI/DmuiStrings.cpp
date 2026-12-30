#include "DmuiStrings.h"

#include <array>

namespace
{
    using StarrySkies::DmuiStrings::Entry;

    constexpr std::array<StarrySkies::DmuiStrings::Entry, 171> kEntries{{
        Entry{"app.name", "$app.name", "Starry Skies"},
        Entry{"app.open", "$app.open", "Open Starry Skies"},
        Entry{"app.togglePreview", "$app.togglePreview", "Toggle Preview"},
        Entry{"app.version", "$app.version", "Version {version}"},
        Entry{"app.repository", "$app.repository", "Project repository"},
        Entry{"app.licenses", "$app.licenses", "View licenses and attribution"},
        Entry{"page.rendering", "$page.rendering", "Rendering"},
        Entry{"page.catalogs", "$page.catalogs", "Catalogs"},
        Entry{"page.generator", "$page.generator", "Generator"},
        Entry{"page.diagnostics", "$page.diagnostics", "Diagnostics"},
        Entry{"common.close", "$common.close", "Close"},
        Entry{"common.cancel", "$common.cancel", "Cancel"},
        Entry{"common.open", "$common.open", "Open"},
        Entry{"common.overwrite", "$common.overwrite", "Overwrite"},
        Entry{"common.revert", "$common.revert", "Revert"},
        Entry{"common.resetDefaults", "$common.resetDefaults", "Reset to Defaults"},
        Entry{"common.resetStats", "$common.resetStats", "Reset Statistics"},
        Entry{"common.openLogFolder", "$common.openLogFolder", "Open Log Folder"},
        Entry{"common.fileName", "$common.fileName", "File name"},
        Entry{"common.directory", "$common.directory", "Directory"},
        Entry{"common.userCatalogs", "$common.userCatalogs", "User Catalogs"},
        Entry{"common.gameCatalogs", "$common.gameCatalogs", "Game Catalogs"},
        Entry{"common.notApplicable", "$common.notApplicable", "Not applicable"},
        Entry{"render.section", "$render.section", "RENDERING"},
        Entry{"render.starSizeMode", "$render.starSizeMode", "Star Size Mode"},
        Entry{"render.sizeAngular", "$render.sizeAngular", "Angular (arcminutes)"},
        Entry{"render.sizeLegacy", "$render.sizeLegacy", "Legacy (pixels)"},
        Entry{"render.starSoftness", "$render.starSoftness", "Star Softness"},
        Entry{"render.starSoftnessTip", "$render.starSoftnessTip", "Gaussian PSF kernel width in arcminutes or pixels; this is not a physical stellar disk size."},
        Entry{"render.exposure", "$render.exposure", "Exposure"},
        Entry{"render.exposureTip", "$render.exposureTip", "Exposure in EV stops."},
        Entry{"render.bloomMode", "$render.bloomMode", "Bloom Mode"},
        Entry{"render.bloomGame", "$render.bloomGame", "Game"},
        Entry{"render.bloomCustom", "$render.bloomCustom", "Custom"},
        Entry{"render.bloomOff", "$render.bloomOff", "Off"},
        Entry{"render.bloomModeTip", "$render.bloomModeTip", "Game uses the existing game bloom chain. Custom uses star-only linear bloom after game bloom extraction. Off prevents bloom on stars."},
        Entry{"render.customBloomPipeline", "$render.customBloomPipeline", "Custom Bloom Pipeline"},
        Entry{"render.bloomClassic", "$render.bloomClassic", "Classic (Spiky)"},
        Entry{"render.bloomSoft", "$render.bloomSoft", "Soft HDR"},
        Entry{"render.bloomThreshold", "$render.bloomThreshold", "Bloom Threshold"},
        Entry{"render.bloomThresholdTip", "$render.bloomThresholdTip", "Custom-mode HDR values above this threshold contribute to bloom. Game mode uses the game's threshold."},
        Entry{"render.bloomIntensity", "$render.bloomIntensity", "Bloom Intensity"},
        Entry{"render.bloomIntensityTip", "$render.bloomIntensityTip", "Custom-mode bloom contribution strength. Game mode uses the game's intensity."},
        Entry{"render.extinction", "$render.extinction", "Atmospheric Extinction"},
        Entry{"render.extinctionTip", "$render.extinctionTip", "Flat manual attenuation; no physical atmosphere is simulated. Off disables the effect."},
        Entry{"render.dimming", "$render.dimming", "Glare / Planetary Dimming"},
        Entry{"render.dimmingTip", "$render.dimmingTip", "Flat manual attenuation; no sun or planet is simulated. Off disables the effect."},
        Entry{"render.rotationSection", "$render.rotationSection", "CATALOG ROTATION"},
        Entry{"render.rotationX", "$render.rotationX", "Rotation X (Tilt)"},
        Entry{"render.rotationY", "$render.rotationY", "Rotation Y (Yaw)"},
        Entry{"render.rotationZ", "$render.rotationZ", "Rotation Z (Roll)"},
        Entry{"render.rotationTip", "$render.rotationTip", "Align catalog directions before applying the game's sky rotation."},
        Entry{"catalog.section", "$catalog.section", "Star Catalog"},
        Entry{"catalog.active", "$catalog.active", "Active Catalog"},
        Entry{"catalog.none", "$catalog.none", "(None)"},
        Entry{"catalog.displayName", "$catalog.displayName", "Display Name"},
        Entry{"catalog.fileName", "$catalog.fileName", "Filename"},
        Entry{"catalog.defaultFileName", "$catalog.defaultFileName", "MyStarfield"},
        Entry{"catalog.defaultDisplayName", "$catalog.defaultDisplayName", "Procedural Sky"},
        Entry{"catalog.readOnly", "$catalog.readOnly", "Read-Only Protection"},
        Entry{"catalog.readOnlyPrefix", "$catalog.readOnlyPrefix", "[RO]"},
        Entry{"catalog.save", "$catalog.save", "Save"},
        Entry{"catalog.saveAs", "$catalog.saveAs", "Save As..."},
        Entry{"catalog.saveAsTitle", "$catalog.saveAsTitle", "Save Catalog As"},
        Entry{"catalog.new", "$catalog.new", "New"},
        Entry{"catalog.load", "$catalog.load", "Load"},
        Entry{"catalog.loadTitle", "$catalog.loadTitle", "Open Catalog"},
        Entry{"catalog.openFolder", "$catalog.openFolder", "Open Folder"},
        Entry{"catalog.delete", "$catalog.delete", "Delete Catalog"},
        Entry{"catalog.unlock", "$catalog.unlock", "Unlock for Editing"},
        Entry{"catalog.loadRecipe", "$catalog.loadRecipe", "Load Generation Recipe..."},
        Entry{"catalog.saveRecipe", "$catalog.saveRecipe", "Save Generation Recipe"},
        Entry{"catalog.recipeSaveTitle", "$catalog.recipeSaveTitle", "Save Generation Recipe"},
        Entry{"catalog.revertPreview", "$catalog.revertPreview", "Revert to Previous Catalog"},
        Entry{"catalog.unsaved", "$catalog.unsaved", "Unsaved"},
        Entry{"catalog.readOnlyTip", "$catalog.readOnlyTip", "Protected catalogs require explicit unlock before editing or overwriting."},
        Entry{"section.mainGeneration", "$section.mainGeneration", "MAIN GENERATION"},
        Entry{"section.advancedGeneration", "$section.advancedGeneration", "ADVANCED GENERATION"},
        Entry{"section.galacticStructure", "$section.galacticStructure", "GALACTIC STRUCTURE"},
        Entry{"generation.seed", "$generation.seed", "Catalog Seed"},
        Entry{"generation.seedTip", "$generation.seedTip", "Random seed for deterministic star placement."},
        Entry{"generation.randomizeSeed", "$generation.randomizeSeed", "Randomize Seed"},
        Entry{"generation.size", "$generation.size", "Catalog Size"},
        Entry{"generation.sizeTip", "$generation.sizeTip", "Number of stars to generate."},
        Entry{"generation.minMagnitude", "$generation.minMagnitude", "Min Magnitude"},
        Entry{"generation.maxMagnitude", "$generation.maxMagnitude", "Max Magnitude"},
        Entry{"generation.magnitudeTip", "$generation.magnitudeTip", "Apparent visual magnitude; lower values are brighter."},
        Entry{"generation.heroCount", "$generation.heroCount", "Hero Star Count"},
        Entry{"generation.heroCountTip", "$generation.heroCountTip", "Number of prominent bright stars."},
        Entry{"generation.mainSequence", "$generation.mainSequence", "Main Sequence Strength"},
        Entry{"generation.mainSequenceTip", "$generation.mainSequenceTip", "0.0=Unconstrained, 1.0=Strict magnitude/temperature correlation."},
        Entry{"generation.redGiant", "$generation.redGiant", "Red Giant Frequency"},
        Entry{"generation.redGiantTip", "$generation.redGiantTip", "Frequency of red-giant stars from 0 (none) to 1 (maximum)."},
        Entry{"generation.colorSaturation", "$generation.colorSaturation", "Color Saturation"},
        Entry{"generation.colorSaturationTip", "$generation.colorSaturationTip", "0.5=Realistic, 1.0=Natural, 2.0=Vivid, 4.0=Hyper-saturated."},
        Entry{"generation.magnitudeBias", "$generation.magnitudeBias", "Brightness Distribution"},
        Entry{"generation.magnitudeBiasTip", "$generation.magnitudeBiasTip", "Controls the distribution of apparent visual magnitudes."},
        Entry{"generation.populationBias", "$generation.populationBias", "Stellar Population"},
        Entry{"generation.populationBiasTip", "$generation.populationBiasTip", "Shift toward older/red or younger/blue stars."},
        Entry{"generation.clustering", "$generation.clustering", "Star Clustering"},
        Entry{"generation.clusteringTip", "$generation.clusteringTip", "Strength of hierarchical spatial clustering."},
        Entry{"generation.discFlatness", "$generation.discFlatness", "Disc Flatness"},
        Entry{"generation.discFalloff", "$generation.discFalloff", "Disc Falloff"},
        Entry{"generation.bandBoost", "$generation.bandBoost", "Band Boost"},
        Entry{"generation.bandSharpness", "$generation.bandSharpness", "Band Sharpness"},
        Entry{"generation.bulgeIntensity", "$generation.bulgeIntensity", "Bulge Intensity"},
        Entry{"generation.bulgeWidth", "$generation.bulgeWidth", "Bulge Width"},
        Entry{"generation.bulgeHeight", "$generation.bulgeHeight", "Bulge Height"},
        Entry{"generation.bulgeSoftness", "$generation.bulgeSoftness", "Bulge Softness"},
        Entry{"generation.bulgeNoiseScale", "$generation.bulgeNoiseScale", "Bulge Noise Scale"},
        Entry{"generation.bulgeNoiseStrength", "$generation.bulgeNoiseStrength", "Bulge Noise Strength"},
        Entry{"generation.galacticTip", "$generation.galacticTip", "Controls deterministic galactic distribution and shape."},
        Entry{"generation.generate", "$generation.generate", "Generate Catalog"},
        Entry{"generation.generating", "$generation.generating", "Generating..."},
        Entry{"generation.cancel", "$generation.cancel", "Cancel"},
        Entry{"diagnostics.logging", "$diagnostics.logging", "Diagnostic Logging"},
        Entry{"diagnostics.loggingTip", "$diagnostics.loggingTip", "Write verbose hook, frame, and periodic diagnostics logs. Warnings and errors are always recorded."},
        Entry{"diagnostics.gpuTimings", "$diagnostics.gpuTimings", "GPU Timings"},
        Entry{"diagnostics.catalogStars", "$diagnostics.catalogStars", "Catalog Stars"},
        Entry{"diagnostics.visibleStars", "$diagnostics.visibleStars", "Visible Stars"},
        Entry{"diagnostics.frameTime", "$diagnostics.frameTime", "Frame Time"},
        Entry{"diagnostics.starSplat", "$diagnostics.starSplat", "Star Splat"},
        Entry{"diagnostics.bloomPrefilter", "$diagnostics.bloomPrefilter", "Bloom Prefilter"},
        Entry{"diagnostics.horizontalBlur", "$diagnostics.horizontalBlur", "Horizontal Blur"},
        Entry{"diagnostics.verticalBlur", "$diagnostics.verticalBlur", "Vertical Blur"},
        Entry{"diagnostics.composite", "$diagnostics.composite", "Composite"},
        Entry{"diagnostics.resolution", "$diagnostics.resolution", "Resolution"},
        Entry{"diagnostics.communityShaders", "$diagnostics.communityShaders", "Community Shaders"},
        Entry{"diagnostics.upscaler", "$diagnostics.upscaler", "Upscaler"},
        Entry{"diagnostics.runtime", "$diagnostics.runtime", "Runtime"},
        Entry{"diagnostics.rendererState", "$diagnostics.rendererState", "Renderer State"},
        Entry{"diagnostics.catalogState", "$diagnostics.catalogState", "Catalog State"},
        Entry{"diagnostics.enabled", "$diagnostics.enabled", "Enabled"},
        Entry{"diagnostics.disabled", "$diagnostics.disabled", "Disabled"},
        Entry{"diagnostics.notMeasured", "$diagnostics.notMeasured", "Not measured"},
        Entry{"diagnostics.stale", "$diagnostics.stale", "Stale"},
        Entry{"status.ready", "$status.ready", "Ready"},
        Entry{"status.noCatalog", "$status.noCatalog", "No catalog loaded"},
        Entry{"status.emptyCatalog", "$status.emptyCatalog", "Empty catalog"},
        Entry{"status.loadingCatalog", "$status.loadingCatalog", "Loading catalog..."},
        Entry{"status.savingCatalog", "$status.savingCatalog", "Saving catalog..."},
        Entry{"status.generationPending", "$status.generationPending", "Generation settings changed. Generate to apply them."},
        Entry{"status.catalogLoaded", "$status.catalogLoaded", "Loaded {name} ({count} stars)."},
        Entry{"status.catalogSaved", "$status.catalogSaved", "Catalog saved to {path}."},
        Entry{"status.recipeSaved", "$status.recipeSaved", "Generation recipe saved to {path}."},
        Entry{"status.generationComplete", "$status.generationComplete", "Generated {count} stars in {milliseconds} ms."},
        Entry{"status.generationCancelled", "$status.generationCancelled", "Generation cancelled."},
        Entry{"status.reverted", "$status.reverted", "Reverted to the previous catalog."},
        Entry{"status.defaultsReset", "$status.defaultsReset", "Rendering settings reset to defaults."},
        Entry{"status.dmuiUnavailable", "$status.dmuiUnavailable", "Dear Modding UI is unavailable. Using file-based configuration."},
        Entry{"status.vanillaFallback", "$status.vanillaFallback", "Starry Skies is disabled; using vanilla stars."},
        Entry{"confirm.unlock", "$confirm.unlock", "Unlock {name} for editing? Changes affect the saved catalog only when you save."},
        Entry{"confirm.delete", "$confirm.delete", "Delete {name}? This permanently deletes the catalog file."},
        Entry{"confirm.overwrite", "$confirm.overwrite", "Overwrite existing files?"},
        Entry{"confirm.resetDefaults", "$confirm.resetDefaults", "Reset all rendering settings to their defaults?"},
        Entry{"confirm.revert", "$confirm.revert", "Discard this preview and restore the previous catalog?"},
        Entry{"error.invalidSettings", "$error.invalidSettings", "Invalid settings: {details}"},
        Entry{"error.catalogLoad", "$error.catalogLoad", "Failed to load catalog {path}: {error}"},
        Entry{"error.catalogSave", "$error.catalogSave", "Failed to save catalog {path}: {error}"},
        Entry{"error.recipeLoad", "$error.recipeLoad", "Failed to load generation recipe {path}: {error}"},
        Entry{"error.recipeSave", "$error.recipeSave", "Failed to save generation recipe {path}: {error}"},
        Entry{"error.settings", "$error.settings", "Settings could not be read or saved: {error}"},
        Entry{"error.realSkyMissing", "$error.realSkyMissing", "The default 250k catalog is missing. Restore Data/StarrySkies/Catalogs/hyg_v42_tycho2_250k.bin or select another catalog."},
        Entry{"error.deviceRemoved", "$error.deviceRemoved", "The graphics device was lost. Starry Skies has switched to vanilla stars."},
        Entry{"error.unsupportedRuntime", "$error.unsupportedRuntime", "Starry Skies supports Fallout 4 1.10.163 and 1.11.240. This runtime is unsupported; no hooks were installed."},
        Entry{"error.readOnly", "$error.readOnly", "Catalog is read-only; unlock before editing generation settings."},
        Entry{"error.saveLocation", "$error.saveLocation", "Catalogs must be saved under the Starry Skies user catalog directory."},
        Entry{"error.fileNameRequired", "$error.fileNameRequired", "Enter a file name."},
        Entry{"error.fileExtension", "$error.fileExtension", "Choose a {extension} file."},
        Entry{"error.directoryMissing", "$error.directoryMissing", "The selected directory does not exist."},
        Entry{"error.generation", "$error.generation", "Generation failed: {error}"},
    }};

    const StarrySkies::DmuiStrings::Entry* FindEntry(std::string_view key) noexcept
    {
        for (const auto& entry : kEntries)
        {
            if (key == entry.Key || key == entry.TextKey)
            {
                return &entry;
            }
        }
        return nullptr;
    }
}

namespace StarrySkies::DmuiStrings
{
    std::span<const Entry> All() noexcept
    {
        return kEntries;
    }

    std::string_view English(std::string_view key) noexcept
    {
        const auto* entry = FindEntry(key);
        return entry ? entry->English : std::string_view{};
    }

    std::string_view TranslationKey(std::string_view key) noexcept
    {
        const auto* entry = FindEntry(key);
        return entry ? entry->TextKey : std::string_view{};
    }

    const char* EnglishCStr(std::string_view key) noexcept
    {
        const auto* entry = FindEntry(key);
        return entry ? entry->English.data() : "";
    }

    const char* TranslationKeyCStr(std::string_view key) noexcept
    {
        const auto* entry = FindEntry(key);
        return entry ? entry->TextKey.data() : "";
    }
}
