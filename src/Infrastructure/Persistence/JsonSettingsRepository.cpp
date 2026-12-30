#include "JsonSettingsRepository.h"

#include "Core/Generation/RecipeValidator.h"
#include "Core/Rendering/RenderSettingsValidator.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace
{
    using nlohmann::json;
    using namespace StarrySkies;

    constexpr std::uintmax_t kMaxSettingsBytes = 8ULL * 1024ULL * 1024ULL;
    constexpr int kMinPreviewPanelWidth = 320;
    constexpr int kMaxPreviewPanelWidth = 520;

    constexpr std::string_view kAllowedRootKeys[] = {
        "schemaVersion",
        "render.exposure",
        "render.sizeMode",
        "render.angularSigma",
        "render.legacyPixelSigma",
        "render.bloomMode",
        "render.customBloomPipeline",
        "render.bloomQuality",
        "render.bloomThreshold",
        "render.bloomIntensity",
        "render.extinction",
        "render.dimming",
        "ui.scale",
        "ui.previewState",
        "ui.currentPage",
        "ui.selectedCatalog",
        "catalog.activePath",
        "diagnostics.detailedGpu",
        "diagnostics.logging",
        "generator.recipe",
    };

    constexpr std::string_view kAllowedPages[] = {
        "page.rendering",
        "page.catalogs",
        "page.generator",
        "page.diagnostics",
    };

    struct IntField
    {
        const char* Key;
        int GenerationSettings::* Member;
    };

    struct FloatField
    {
        const char* Key;
        float GenerationSettings::* Member;
    };

    constexpr IntField kIntFields[] = {
        {"generation.algorithmVersion", &GenerationSettings::AlgorithmVersion},
        {"generation.seed", &GenerationSettings::Seed},
        {"generation.count", &GenerationSettings::Count},
        {"generation.heroCount", &GenerationSettings::HeroCount},
    };

    constexpr FloatField kFloatFields[] = {
        {"generation.minMagnitude", &GenerationSettings::MinMagnitude},
        {"generation.maxMagnitude", &GenerationSettings::MaxMagnitude},
        {"generation.mainSequenceStrength", &GenerationSettings::MainSequenceStrength},
        {"generation.redGiantFrequency", &GenerationSettings::RedGiantFrequency},
        {"generation.colorSaturation", &GenerationSettings::ColorSaturation},
        {"generation.magnitudeBias", &GenerationSettings::MagnitudeBias},
        {"generation.populationBias", &GenerationSettings::PopulationBias},
        {"generation.clustering", &GenerationSettings::Clustering},
        {"generation.discFlatness", &GenerationSettings::DiscFlatness},
        {"generation.discFalloff", &GenerationSettings::DiscFalloff},
        {"generation.bandBoost", &GenerationSettings::BandBoost},
        {"generation.bandSharpness", &GenerationSettings::BandSharpness},
        {"generation.bulgeIntensity", &GenerationSettings::BulgeIntensity},
        {"generation.bulgeWidth", &GenerationSettings::BulgeWidth},
        {"generation.bulgeHeight", &GenerationSettings::BulgeHeight},
        {"generation.bulgeSoftness", &GenerationSettings::BulgeSoftness},
        {"generation.bulgeNoiseScale", &GenerationSettings::BulgeNoiseScale},
        {"generation.bulgeNoiseStrength", &GenerationSettings::BulgeNoiseStrength},
    };

    template <std::size_t N>
    bool ContainsKey(const std::string_view (&allowed)[N], const std::string& key)
    {
        for (const std::string_view entry : allowed)
        {
            if (entry == key)
            {
                return true;
            }
        }
        return false;
    }

    Error MakeError(
        ErrorCode code,
        std::string message,
        const std::filesystem::path& path,
        std::optional<std::string> field = std::nullopt,
        std::optional<std::size_t> sourceLine = std::nullopt)
    {
        Error error;
        error.Code = code;
        error.Message = std::move(message);
        error.Path = path;
        error.Field = std::move(field);
        error.SourceLine = sourceLine;
        return error;
    }

    template <typename T>
    Result<T> Fail(const Error& error)
    {
        return Result<T>::Failure(error);
    }

    std::size_t LineFromByteOffset(const std::string& text, std::size_t bytePosition) noexcept
    {
        const std::size_t end = bytePosition > 0
            ? std::min(bytePosition - 1, text.size())
            : 0;
        std::size_t line = 1;
        for (std::size_t i = 0; i < end; ++i)
        {
            if (text[i] == '\n')
            {
                ++line;
            }
        }
        return line;
    }

    bool TryReadInt(const json& value, int& out) noexcept
    {
        if (!value.is_number_integer())
        {
            return false;
        }
        if (value.is_number_unsigned())
        {
            const std::uint64_t u = value.get<std::uint64_t>();
            if (u > static_cast<std::uint64_t>(std::numeric_limits<int>::max()))
            {
                return false;
            }
            out = static_cast<int>(u);
            return true;
        }
        const std::int64_t s = value.get<std::int64_t>();
        if (s < static_cast<std::int64_t>(std::numeric_limits<int>::min())
            || s > static_cast<std::int64_t>(std::numeric_limits<int>::max()))
        {
            return false;
        }
        out = static_cast<int>(s);
        return true;
    }

    bool IsIntEqualToOne(const json& value) noexcept
    {
        if (!value.is_number_integer())
        {
            return false;
        }
        if (value.is_number_unsigned())
        {
            return value.get<std::uint64_t>() == 1ULL;
        }
        return value.get<std::int64_t>() == 1;
    }

    bool TryReadFloat(const json& value, float& out) noexcept
    {
        if (!value.is_number() || value.is_boolean())
        {
            return false;
        }
        double d = 0.0;
        try
        {
            d = value.get<double>();
        }
        catch (const nlohmann::json::exception&)
        {
            return false;
        }
        constexpr double maxFloat = static_cast<double>(std::numeric_limits<float>::max());
        if (!std::isfinite(d) || d < -maxFloat || d > maxFloat)
        {
            return false;
        }
        const float f = static_cast<float>(d);
        if (!std::isfinite(f))
        {
            return false;
        }
        out = f;
        return true;
    }

    json FloatToJson(float value)
    {
        char buffer[64];
        const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
        std::string text(buffer, result.ptr);
        if (text.find_first_of(".eE") == std::string::npos)
        {
            text += ".0";
        }
        return json::parse(text);
    }

    std::optional<std::filesystem::path> PathFromUtf8(const std::string& utf8)
    {
        if (utf8.find('\0') != std::string::npos)
        {
            return std::nullopt;
        }
        try
        {
            const std::u8string u8(reinterpret_cast<const char8_t*>(utf8.data()), utf8.size());
            return std::filesystem::path(u8);
        }
        catch (const std::exception&)
        {
            return std::nullopt;
        }
    }

    std::optional<std::string> PathToUtf8(const std::filesystem::path& path)
    {
        try
        {
            const std::u8string u8 = path.u8string();
            return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
        }
        catch (const std::exception&)
        {
            return std::nullopt;
        }
    }

    bool IsValidScale(int scale) noexcept
    {
        return scale == 100 || scale == 125 || scale == 150 || scale == 200;
    }

    bool IsValidPage(const std::string& page) noexcept
    {
        for (const std::string_view allowed : kAllowedPages)
        {
            if (allowed == page)
            {
                return true;
            }
        }
        return false;
    }

    const char* SizeModeToJson(StarSizeMode mode) noexcept
    {
        return mode == StarSizeMode::Angular ? "Angular" : "Legacy";
    }

    const char* BloomModeToJson(BloomMode mode) noexcept
    {
        switch (mode)
        {
            case BloomMode::Game: return "Game";
            case BloomMode::Custom: return "Custom";
            case BloomMode::Off: return "Off";
        }
        return "Game";
    }

    const char* PipelineToJson(CustomBloomPipeline pipeline) noexcept
    {
        return pipeline == CustomBloomPipeline::Classic ? "Classic" : "SoftHdr";
    }

    const char* BloomQualityToJson(BloomQuality quality) noexcept
    {
        switch (quality)
        {
            case BloomQuality::Original: return "Original";
            case BloomQuality::SmoothQuarter: return "SmoothQuarter";
            case BloomQuality::SmoothHalf: return "SmoothHalf";
        }
        return "Original";
    }

    std::optional<Error> ReadFloatMember(
        const json& root,
        const char* key,
        float& target,
        const std::filesystem::path& path)
    {
        if (!root.contains(key))
        {
            return std::nullopt;
        }
        float value = 0.0F;
        if (!TryReadFloat(root.at(key), value))
        {
            return MakeError(
                ErrorCode::InvalidArgument,
                std::string(key) + " must be a finite number.",
                path,
                std::string(key));
        }
        target = value;
        return std::nullopt;
    }

    std::optional<Error> ReadConfinedBytes(
        IFileSystem& fileSystem,
        const std::filesystem::path& path,
        std::string& outBytes)
    {
        if (path.empty())
        {
            return MakeError(ErrorCode::InvalidArgument, "File path must not be empty.", path);
        }
        auto canonical = fileSystem.Canonical(path);
        if (canonical.HasError())
        {
            return canonical.Error();
        }
        const std::filesystem::path& confined = canonical.Value().Path;
        if (fileSystem.IsDirectory(confined))
        {
            return MakeError(ErrorCode::IsDirectory, "Path is a directory.", path);
        }
        if (!fileSystem.Exists(confined))
        {
            return MakeError(ErrorCode::NotFound, "File does not exist.", path);
        }

        std::ifstream stream(confined, std::ios::binary | std::ios::ate);
        if (!stream)
        {
            return MakeError(ErrorCode::Unknown, "Failed to open file for reading.", path);
        }
        const std::streampos endPos = stream.tellg();
        if (endPos < 0)
        {
            return MakeError(ErrorCode::Unknown, "Failed to determine file size.", path);
        }
        const auto size = static_cast<std::uintmax_t>(endPos);
        if (size > kMaxSettingsBytes
            || size > static_cast<std::uintmax_t>(std::numeric_limits<std::streamsize>::max()))
        {
            return MakeError(ErrorCode::InvalidArgument, "File exceeds maximum supported size.", path);
        }
        stream.seekg(0, std::ios::beg);
        std::string bytes(static_cast<std::size_t>(size), '\0');
        if (size > 0)
        {
            stream.read(bytes.data(), static_cast<std::streamsize>(size));
            if (stream.gcount() != static_cast<std::streamsize>(size) || stream.bad())
            {
                return MakeError(ErrorCode::Unknown, "Failed to read complete file.", path);
            }
        }
        outBytes = std::move(bytes);
        return std::nullopt;
    }

    Result<GenerationRecipe> ParseRecipeJson(const json& root, const std::filesystem::path& path)
    {
        if (!root.is_object())
        {
            return Fail<GenerationRecipe>(MakeError(
                ErrorCode::InvalidArgument, "generator.recipe must be a JSON object.", path, "generator.recipe"));
        }
        for (auto it = root.begin(); it != root.end(); ++it)
        {
            const std::string key = it.key();
            if (key != "schemaVersion" && key != "algorithmVersion" && key != "settings")
            {
                return Fail<GenerationRecipe>(MakeError(
                    ErrorCode::InvalidArgument, "Unknown recipe root field.", path, key));
            }
        }
        for (const char* requiredKey : {"schemaVersion", "algorithmVersion", "settings"})
        {
            if (!root.contains(requiredKey))
            {
                return Fail<GenerationRecipe>(MakeError(
                    ErrorCode::InvalidArgument, "Missing required recipe root field.", path, requiredKey));
            }
        }
        if (!root.at("schemaVersion").is_number_integer() || !IsIntEqualToOne(root.at("schemaVersion")))
        {
            return Fail<GenerationRecipe>(MakeError(
                ErrorCode::InvalidArgument, "UnsupportedVersion", path, "schemaVersion"));
        }
        if (!root.at("algorithmVersion").is_number_integer() || !IsIntEqualToOne(root.at("algorithmVersion")))
        {
            return Fail<GenerationRecipe>(MakeError(
                ErrorCode::InvalidArgument, "UnsupportedVersion", path, "algorithmVersion"));
        }

        const json& settingsJson = root.at("settings");
        if (!settingsJson.is_object())
        {
            return Fail<GenerationRecipe>(MakeError(
                ErrorCode::InvalidArgument, "recipe settings must be a JSON object.", path, "settings"));
        }
        for (auto it = settingsJson.begin(); it != settingsJson.end(); ++it)
        {
            const std::string key = it.key();
            bool known = false;
            for (const IntField& field : kIntFields)
            {
                if (key == field.Key)
                {
                    known = true;
                    break;
                }
            }
            if (!known)
            {
                for (const FloatField& field : kFloatFields)
                {
                    if (key == field.Key)
                    {
                        known = true;
                        break;
                    }
                }
            }
            if (!known)
            {
                return Fail<GenerationRecipe>(MakeError(
                    ErrorCode::InvalidArgument, "Unknown generation settings field.", path, key));
            }
        }

        for (const IntField& field : kIntFields)
        {
            if (!settingsJson.contains(field.Key))
            {
                return Fail<GenerationRecipe>(MakeError(
                    ErrorCode::InvalidArgument, "Missing required generation settings field.", path, field.Key));
            }
        }
        for (const FloatField& field : kFloatFields)
        {
            if (!settingsJson.contains(field.Key))
            {
                return Fail<GenerationRecipe>(MakeError(
                    ErrorCode::InvalidArgument, "Missing required generation settings field.", path, field.Key));
            }
        }

        GenerationRecipe recipe{};
        for (const IntField& field : kIntFields)
        {
            int value = 0;
            if (!TryReadInt(settingsJson.at(field.Key), value))
            {
                return Fail<GenerationRecipe>(MakeError(
                    ErrorCode::InvalidArgument, "Integer setting must be a 32-bit integer value.", path, field.Key));
            }
            recipe.Settings.*(field.Member) = value;
        }
        for (const FloatField& field : kFloatFields)
        {
            float value = 0.0F;
            if (!TryReadFloat(settingsJson.at(field.Key), value))
            {
                return Fail<GenerationRecipe>(MakeError(
                    ErrorCode::InvalidArgument, "Float setting must be a finite number value.", path, field.Key));
            }
            recipe.Settings.*(field.Member) = value;
        }

        if (!IsIntEqualToOne(settingsJson.at("generation.algorithmVersion")))
        {
            return Fail<GenerationRecipe>(MakeError(
                ErrorCode::InvalidArgument, "UnsupportedVersion", path, "generation.algorithmVersion"));
        }
        recipe.SchemaVersion = 1;
        recipe.AlgorithmVersion = 1;

        const ValidationResult validation = RecipeValidator::Validate(recipe);
        if (validation.HasErrors())
        {
            return Fail<GenerationRecipe>(MakeError(
                ErrorCode::InvalidArgument,
                validation.Errors.front().Message,
                path,
                validation.Errors.front().Field));
        }
        return Result<GenerationRecipe>::Success(std::move(recipe));
    }

    json RecipeToJson(const GenerationRecipe& recipe)
    {
        json root;
        root["schemaVersion"] = recipe.SchemaVersion;
        root["algorithmVersion"] = recipe.AlgorithmVersion;
        for (const IntField& field : kIntFields)
        {
            root["settings"][field.Key] = recipe.Settings.*(field.Member);
        }
        for (const FloatField& field : kFloatFields)
        {
            root["settings"][field.Key] = FloatToJson(recipe.Settings.*(field.Member));
        }
        return root;
    }

    std::optional<Error> ValidateUi(const UiState& ui, const std::filesystem::path& path)
    {
        if (!IsValidScale(ui.Scale))
        {
            return MakeError(ErrorCode::InvalidArgument, "ui.scale is not supported.", path, "ui.scale");
        }
        if (ui.PreviewPanelWidth < kMinPreviewPanelWidth || ui.PreviewPanelWidth > kMaxPreviewPanelWidth)
        {
            return MakeError(
                ErrorCode::InvalidArgument, "ui.previewState.panelWidth is outside canonical bounds.",
                path, "ui.previewState");
        }
        if (!IsValidPage(ui.CurrentPage))
        {
            return MakeError(
                ErrorCode::InvalidArgument, "ui.currentPage is not a known page.", path, "ui.currentPage");
        }
        if (ui.SelectedCatalog.has_value() && !PathToUtf8(*ui.SelectedCatalog).has_value())
        {
            return MakeError(
                ErrorCode::InvalidArgument, "ui.selectedCatalog cannot be encoded as UTF-8.", path, "ui.selectedCatalog");
        }
        return std::nullopt;
    }

    std::optional<Error> ValidateSnapshot(const SettingsSnapshot& snapshot, const std::filesystem::path& path)
    {
        if (snapshot.SchemaVersion != 1)
        {
            return MakeError(ErrorCode::InvalidArgument, "UnsupportedVersion", path, "schemaVersion");
        }
        const ValidationResult renderValidation = RenderSettingsValidator::Validate(snapshot.Render);
        if (renderValidation.HasErrors())
        {
            std::string field = renderValidation.Errors.front().Field;
            if (field == "render.starSizeMode")
            {
                field = "render.sizeMode";
            }
            return MakeError(
                ErrorCode::InvalidArgument,
                renderValidation.Errors.front().Message,
                path,
                std::move(field));
        }
        if (auto uiError = ValidateUi(snapshot.Ui, path))
        {
            return uiError;
        }
        if (!PathToUtf8(snapshot.ActiveCatalogPath).has_value())
        {
            return MakeError(
                ErrorCode::InvalidArgument, "catalog.activePath cannot be encoded as UTF-8.", path, "catalog.activePath");
        }
        const ValidationResult recipeValidation = RecipeValidator::Validate(snapshot.Recipe);
        if (recipeValidation.HasErrors())
        {
            return MakeError(
                ErrorCode::InvalidArgument,
                recipeValidation.Errors.front().Message,
                path,
                recipeValidation.Errors.front().Field);
        }
        return std::nullopt;
    }

    Result<SettingsSnapshot> ParseSettingsJson(const std::string& text, const std::filesystem::path& path)
    {
        json root;
        try
        {
            root = json::parse(text, nullptr, true, true);
        }
        catch (const json::parse_error& ex)
        {
            return Fail<SettingsSnapshot>(MakeError(
                ErrorCode::InvalidArgument, "Malformed settings JSON document.", path, std::string("schemaVersion"),
                LineFromByteOffset(text, ex.byte)));
        }
        catch (const json::exception&)
        {
            return Fail<SettingsSnapshot>(MakeError(
                ErrorCode::InvalidArgument, "Malformed settings JSON document.", path, std::string("schemaVersion")));
        }

        try
        {
            if (!root.is_object())
            {
                return Fail<SettingsSnapshot>(MakeError(
                    ErrorCode::InvalidArgument, "Settings root must be a JSON object.", path));
            }
            if (!root.contains("schemaVersion"))
            {
                return Fail<SettingsSnapshot>(MakeError(
                    ErrorCode::InvalidArgument, "Missing required settings schemaVersion key.", path, "schemaVersion"));
            }
            if (!root.at("schemaVersion").is_number_integer())
            {
                return Fail<SettingsSnapshot>(MakeError(
                    ErrorCode::InvalidArgument, "schemaVersion must be an integer.", path, "schemaVersion"));
            }
            if (!IsIntEqualToOne(root.at("schemaVersion")))
            {
                return Fail<SettingsSnapshot>(MakeError(
                    ErrorCode::InvalidArgument, "UnsupportedVersion", path, "schemaVersion"));
            }

            for (auto it = root.begin(); it != root.end(); ++it)
            {
                if (!ContainsKey(kAllowedRootKeys, it.key()))
                {
                    return Fail<SettingsSnapshot>(MakeError(
                        ErrorCode::InvalidArgument, "Unknown settings root key.", path, it.key()));
                }
            }

            SettingsSnapshot snapshot{};
            const std::pair<const char*, float*> renderFloatMembers[] = {
                {"render.exposure", &snapshot.Render.Exposure},
                {"render.angularSigma", &snapshot.Render.AngularSigma},
                {"render.legacyPixelSigma", &snapshot.Render.LegacyPixelSigma},
                {"render.bloomThreshold", &snapshot.Render.BloomThreshold},
                {"render.bloomIntensity", &snapshot.Render.BloomIntensity},
                {"render.extinction", &snapshot.Render.Extinction},
                {"render.dimming", &snapshot.Render.Dimming},
            };
            for (const auto& entry : renderFloatMembers)
            {
                if (auto error = ReadFloatMember(root, entry.first, *entry.second, path))
                {
                    return Fail<SettingsSnapshot>(*error);
                }
            }

            if (root.contains("render.sizeMode"))
            {
                const json& value = root.at("render.sizeMode");
                if (!value.is_string())
                {
                    return Fail<SettingsSnapshot>(MakeError(
                        ErrorCode::InvalidArgument, "render.sizeMode must be a string.", path, "render.sizeMode"));
                }
                const std::string mode = value.get<std::string>();
                if (mode == "Angular")
                {
                    snapshot.Render.SizeMode = StarSizeMode::Angular;
                }
                else if (mode == "Legacy")
                {
                    snapshot.Render.SizeMode = StarSizeMode::Legacy;
                }
                else
                {
                    return Fail<SettingsSnapshot>(MakeError(
                        ErrorCode::InvalidArgument, "render.sizeMode is not a supported value.", path, "render.sizeMode"));
                }
            }

            if (root.contains("render.bloomMode"))
            {
                const json& value = root.at("render.bloomMode");
                if (!value.is_string())
                {
                    return Fail<SettingsSnapshot>(MakeError(
                        ErrorCode::InvalidArgument, "render.bloomMode must be a string.", path, "render.bloomMode"));
                }
                const std::string mode = value.get<std::string>();
                if (mode == "Game")
                {
                    snapshot.Render.BloomMode = StarrySkies::BloomMode::Game;
                }
                else if (mode == "Custom")
                {
                    snapshot.Render.BloomMode = StarrySkies::BloomMode::Custom;
                }
                else if (mode == "Off")
                {
                    snapshot.Render.BloomMode = StarrySkies::BloomMode::Off;
                }
                else
                {
                    return Fail<SettingsSnapshot>(MakeError(
                        ErrorCode::InvalidArgument, "render.bloomMode is not a supported value.", path, "render.bloomMode"));
                }
            }

            if (root.contains("render.customBloomPipeline"))
            {
                const json& value = root.at("render.customBloomPipeline");
                if (!value.is_string())
                {
                    return Fail<SettingsSnapshot>(MakeError(
                        ErrorCode::InvalidArgument, "render.customBloomPipeline must be a string.", path,
                        "render.customBloomPipeline"));
                }
                const std::string pipeline = value.get<std::string>();
                if (pipeline == "Classic")
                {
                    snapshot.Render.BloomPipeline = CustomBloomPipeline::Classic;
                }
                else if (pipeline == "SoftHdr")
                {
                    snapshot.Render.BloomPipeline = CustomBloomPipeline::SoftHdr;
                }
                else
                {
                    return Fail<SettingsSnapshot>(MakeError(
                        ErrorCode::InvalidArgument, "render.customBloomPipeline is not a supported value.", path,
                        "render.customBloomPipeline"));
                }
            }

            if (root.contains("render.bloomQuality"))
            {
                const json& value = root.at("render.bloomQuality");
                if (!value.is_string())
                {
                    return Fail<SettingsSnapshot>(MakeError(
                        ErrorCode::InvalidArgument, "render.bloomQuality must be a string.", path,
                        "render.bloomQuality"));
                }
                const std::string quality = value.get<std::string>();
                if (quality == "Original")
                {
                    snapshot.Render.Quality = BloomQuality::Original;
                }
                else if (quality == "SmoothQuarter")
                {
                    snapshot.Render.Quality = BloomQuality::SmoothQuarter;
                }
                else if (quality == "SmoothHalf")
                {
                    snapshot.Render.Quality = BloomQuality::SmoothQuarter;
                }
                else
                {
                    return Fail<SettingsSnapshot>(MakeError(
                        ErrorCode::InvalidArgument, "render.bloomQuality is not a supported value.", path,
                        "render.bloomQuality"));
                }
            }

            if (root.contains("ui.scale"))
            {
                int scale = 0;
                if (!TryReadInt(root.at("ui.scale"), scale) || !IsValidScale(scale))
                {
                    return Fail<SettingsSnapshot>(MakeError(
                        ErrorCode::InvalidArgument, "ui.scale must be 100, 125, 150, or 200.", path, "ui.scale"));
                }
                snapshot.Ui.Scale = scale;
            }

            if (root.contains("ui.previewState"))
            {
                const json& preview = root.at("ui.previewState");
                if (!preview.is_object())
                {
                    return Fail<SettingsSnapshot>(MakeError(
                        ErrorCode::InvalidArgument, "ui.previewState must be an object.", path, "ui.previewState"));
                }
                for (auto it = preview.begin(); it != preview.end(); ++it)
                {
                    const std::string key = it.key();
                    if (key != "visible" && key != "panelWidth")
                    {
                        return Fail<SettingsSnapshot>(MakeError(
                            ErrorCode::InvalidArgument, "Unknown ui.previewState key.", path, key));
                    }
                }
                if (!preview.contains("visible") || !preview.at("visible").is_boolean())
                {
                    return Fail<SettingsSnapshot>(MakeError(
                        ErrorCode::InvalidArgument, "ui.previewState.visible must be a boolean.", path, "visible"));
                }
                int panelWidth = 0;
                if (!preview.contains("panelWidth") || !TryReadInt(preview.at("panelWidth"), panelWidth)
                    || panelWidth < kMinPreviewPanelWidth || panelWidth > kMaxPreviewPanelWidth)
                {
                    return Fail<SettingsSnapshot>(MakeError(
                        ErrorCode::InvalidArgument, "ui.previewState.panelWidth must be in 320-520.", path, "panelWidth"));
                }
                snapshot.Ui.PreviewVisible = preview.at("visible").get<bool>();
                snapshot.Ui.PreviewPanelWidth = panelWidth;
            }

            if (root.contains("ui.currentPage"))
            {
                const json& value = root.at("ui.currentPage");
                if (!value.is_string() || !IsValidPage(value.get<std::string>()))
                {
                    return Fail<SettingsSnapshot>(MakeError(
                        ErrorCode::InvalidArgument, "ui.currentPage is not a known page.", path, "ui.currentPage"));
                }
                snapshot.Ui.CurrentPage = value.get<std::string>();
            }

            if (root.contains("ui.selectedCatalog"))
            {
                const json& value = root.at("ui.selectedCatalog");
                if (!value.is_string())
                {
                    return Fail<SettingsSnapshot>(MakeError(
                        ErrorCode::InvalidArgument, "ui.selectedCatalog must be a string.", path, "ui.selectedCatalog"));
                }
                const std::string textValue = value.get<std::string>();
                if (textValue.empty())
                {
                    snapshot.Ui.SelectedCatalog = std::nullopt;
                }
                else
                {
                    auto selected = PathFromUtf8(textValue);
                    if (!selected.has_value() || selected->empty())
                    {
                        return Fail<SettingsSnapshot>(MakeError(
                            ErrorCode::InvalidArgument, "ui.selectedCatalog is not a valid UTF-8 path.", path,
                            "ui.selectedCatalog"));
                    }
                    snapshot.Ui.SelectedCatalog = std::move(*selected);
                }
            }

            if (root.contains("catalog.activePath"))
            {
                const json& value = root.at("catalog.activePath");
                if (!value.is_string())
                {
                    return Fail<SettingsSnapshot>(MakeError(
                        ErrorCode::InvalidArgument, "catalog.activePath must be a string.", path, "catalog.activePath"));
                }
                auto activePath = PathFromUtf8(value.get<std::string>());
                if (!activePath.has_value())
                {
                    return Fail<SettingsSnapshot>(MakeError(
                        ErrorCode::InvalidArgument, "catalog.activePath is not a valid UTF-8 path.", path,
                        "catalog.activePath"));
                }
                snapshot.ActiveCatalogPath = std::move(*activePath);
            }

            if (root.contains("diagnostics.detailedGpu"))
            {
                const json& value = root.at("diagnostics.detailedGpu");
                if (!value.is_boolean())
                {
                    return Fail<SettingsSnapshot>(MakeError(
                        ErrorCode::InvalidArgument, "diagnostics.detailedGpu must be a boolean.", path,
                        "diagnostics.detailedGpu"));
                }
                snapshot.DetailedGpuDiagnostics = value.get<bool>();
            }

            if (root.contains("diagnostics.logging"))
            {
                const json& value = root.at("diagnostics.logging");
                if (!value.is_boolean())
                {
                    return Fail<SettingsSnapshot>(MakeError(
                        ErrorCode::InvalidArgument, "diagnostics.logging must be a boolean.", path,
                        "diagnostics.logging"));
                }
                snapshot.DiagnosticLogging = value.get<bool>();
            }

            if (root.contains("generator.recipe"))
            {
                auto recipeResult = ParseRecipeJson(root.at("generator.recipe"), path);
                if (recipeResult.HasError())
                {
                    return Fail<SettingsSnapshot>(recipeResult.Error());
                }
                snapshot.Recipe = std::move(recipeResult.Value());
            }

            const ValidationResult renderValidation = RenderSettingsValidator::Validate(snapshot.Render);
            if (renderValidation.HasErrors())
            {
                std::string field = renderValidation.Errors.front().Field;
                if (field == "render.starSizeMode")
                {
                    field = "render.sizeMode";
                }
                return Fail<SettingsSnapshot>(MakeError(
                    ErrorCode::InvalidArgument,
                    renderValidation.Errors.front().Message,
                    path,
                    std::move(field)));
            }

            return Result<SettingsSnapshot>::Success(std::move(snapshot));
        }
        catch (const json::exception&)
        {
            return Fail<SettingsSnapshot>(MakeError(
                ErrorCode::InvalidArgument, "Invalid settings JSON value.", path));
        }
    }

    json SnapshotToJson(const SettingsSnapshot& snapshot)
    {
        json root;
        root["schemaVersion"] = snapshot.SchemaVersion;
        root["render.exposure"] = FloatToJson(snapshot.Render.Exposure);
        root["render.sizeMode"] = SizeModeToJson(snapshot.Render.SizeMode);
        root["render.angularSigma"] = FloatToJson(snapshot.Render.AngularSigma);
        root["render.legacyPixelSigma"] = FloatToJson(snapshot.Render.LegacyPixelSigma);
        root["render.bloomMode"] = BloomModeToJson(snapshot.Render.BloomMode);
        root["render.customBloomPipeline"] = PipelineToJson(snapshot.Render.BloomPipeline);
        root["render.bloomQuality"] = BloomQualityToJson(snapshot.Render.Quality);
        root["render.bloomThreshold"] = FloatToJson(snapshot.Render.BloomThreshold);
        root["render.bloomIntensity"] = FloatToJson(snapshot.Render.BloomIntensity);
        root["render.extinction"] = FloatToJson(snapshot.Render.Extinction);
        root["render.dimming"] = FloatToJson(snapshot.Render.Dimming);
        root["ui.scale"] = snapshot.Ui.Scale;
        root["ui.previewState"] = {
            {"visible", snapshot.Ui.PreviewVisible},
            {"panelWidth", snapshot.Ui.PreviewPanelWidth},
        };
        root["ui.currentPage"] = snapshot.Ui.CurrentPage;
        root["ui.selectedCatalog"] = snapshot.Ui.SelectedCatalog.has_value()
            ? PathToUtf8(*snapshot.Ui.SelectedCatalog).value_or(std::string{})
            : std::string{};
        root["catalog.activePath"] = PathToUtf8(snapshot.ActiveCatalogPath).value_or(std::string{});
        root["diagnostics.detailedGpu"] = snapshot.DetailedGpuDiagnostics;
        root["diagnostics.logging"] = snapshot.DiagnosticLogging;
        root["generator.recipe"] = RecipeToJson(snapshot.Recipe);
        return root;
    }
}

namespace StarrySkies
{
    JsonSettingsRepository::JsonSettingsRepository(IFileSystem& fileSystem, IAtomicFileWriter& writer) noexcept
        : fileSystem_(&fileSystem)
        , writer_(&writer)
    {
    }

    Result<SettingsSnapshot> JsonSettingsRepository::Load(const std::filesystem::path& path) const
    {
        std::string text;
        if (auto readError = ReadConfinedBytes(*fileSystem_, path, text))
        {
            return Fail<SettingsSnapshot>(*readError);
        }
        return ParseSettingsJson(text, path);
    }

    Result<SaveReceipt> JsonSettingsRepository::Save(
        const std::filesystem::path& path,
        const SettingsSnapshot& snapshot) const
    {
        if (path.empty())
        {
            return Fail<SaveReceipt>(MakeError(
                ErrorCode::InvalidArgument, "Target path must not be empty.", path));
        }
        if (auto validationError = ValidateSnapshot(snapshot, path))
        {
            return Fail<SaveReceipt>(*validationError);
        }

        auto canonical = fileSystem_->Canonical(path);
        if (canonical.HasError())
        {
            return Fail<SaveReceipt>(canonical.Error());
        }
        const std::filesystem::path& confined = canonical.Value().Path;
        if (fileSystem_->IsDirectory(confined))
        {
            return Fail<SaveReceipt>(MakeError(ErrorCode::IsDirectory, "Target path is a directory.", path));
        }

        std::string text;
        try
        {
            text = SnapshotToJson(snapshot).dump(2);
            text.push_back('\n');
        }
        catch (const std::exception&)
        {
            return Fail<SaveReceipt>(MakeError(
                ErrorCode::InvalidArgument, "Failed to encode settings JSON.", path));
        }

        if (fileSystem_->Exists(confined) && !fileSystem_->IsDirectory(confined))
        {
            std::string existingText;
            if (auto readError = ReadConfinedBytes(*fileSystem_, path, existingText))
            {
                return Fail<SaveReceipt>(*readError);
            }
            try
            {
                const json existing = json::parse(existingText, nullptr, true, true);
                if (existing.is_object() && existing.contains("schemaVersion"))
                {
                    const json& version = existing.at("schemaVersion");
                    if (version.is_number_integer())
                    {
                        bool isFuture = false;
                        if (version.is_number_unsigned())
                        {
                            isFuture = version.get<std::uint64_t>() > 1ULL;
                        }
                        else
                        {
                            isFuture = version.get<std::int64_t>() > 1;
                        }
                        if (isFuture)
                        {
                            return Fail<SaveReceipt>(MakeError(
                                ErrorCode::InvalidArgument,
                                "Existing settings have a newer schemaVersion; overwrite refused.",
                                path,
                                "schemaVersion"));
                        }
                    }
                }
            }
            catch (const json::exception&)
            {
            }
        }

        const std::filesystem::path parent = confined.parent_path();
        if (!parent.empty() && !fileSystem_->IsDirectory(parent))
        {
            auto created = fileSystem_->CreateDirectories(parent);
            if (created.HasError())
            {
                return Fail<SaveReceipt>(created.Error());
            }
        }

        const std::span<const std::byte> bytes(
            reinterpret_cast<const std::byte*>(text.data()), text.size());
        return writer_->WriteAtomic(path, bytes, true);
    }

    Result<BackupReceipt> JsonSettingsRepository::Backup(const std::filesystem::path& path) const
    {
        std::string originalBytes;
        if (auto readError = ReadConfinedBytes(*fileSystem_, path, originalBytes))
        {
            return Fail<BackupReceipt>(*readError);
        }

        const std::filesystem::path backupPath{path.wstring() + L".bak"};
        const std::span<const std::byte> bytes(
            reinterpret_cast<const std::byte*>(originalBytes.data()), originalBytes.size());
        auto written = writer_->WriteAtomic(backupPath, bytes, true);
        if (written.HasError())
        {
            return Fail<BackupReceipt>(written.Error());
        }

        BackupReceipt receipt;
        receipt.SourcePath = path;
        receipt.BackupPath = backupPath;
        receipt.BytesWritten = written.Value().BytesWritten;
        receipt.Overwritten = written.Value().Overwritten;
        return Result<BackupReceipt>::Success(std::move(receipt));
    }
}
