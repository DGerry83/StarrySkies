#include "JsonRecipeRepository.h"

#include "../../Core/Generation/RecipeValidator.h"
#include "Application/Persistence/IFileSystem.h"

#include <nlohmann/json.hpp>

#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <span>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace StarrySkies
{
namespace
{
    using nlohmann::json;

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

    Error MakeError(
        ErrorCode code,
        std::string_view field,
        std::string_view message,
        const std::filesystem::path& path)
    {
        Error error;
        error.Code = code;
        error.Message = std::string(message);
        error.Path = path;
        if (!field.empty())
        {
            error.Field = std::string(field);
        }
        return error;
    }

    template <typename T>
    Result<T> FailWithField(
        ErrorCode code,
        std::string_view field,
        std::string_view message,
        const std::filesystem::path& path)
    {
        return Result<T>::Failure(MakeError(code, field, message, path));
    }

    template <typename T>
    Result<T> FailIo(
        ErrorCode code,
        std::string_view message,
        const std::filesystem::path& path)
    {
        return Result<T>::Failure(MakeError(code, {}, message, path));
    }

    bool IsKnownSettingsKey(const std::string& key)
    {
        for (const IntField& field : kIntFields)
        {
            if (key == field.Key)
            {
                return true;
            }
        }
        for (const FloatField& field : kFloatFields)
        {
            if (key == field.Key)
            {
                return true;
            }
        }
        return false;
    }

    std::optional<std::uint64_t> IntegerValue(const json& value)
    {
        if (!value.is_number_integer())
        {
            return std::nullopt;
        }
        if (value.is_number_unsigned())
        {
            return value.get<std::uint64_t>();
        }
        const auto signedValue = value.get<std::int64_t>();
        return static_cast<std::uint64_t>(signedValue);
    }

    bool TryReadInt(const json& obj, const char* key, int& out)
    {
        const json& value = obj.at(key);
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

    bool TryReadFloat(const json& obj, const char* key, float& out)
    {
        const json& value = obj.at(key);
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
        constexpr double MaxFloat = static_cast<double>(std::numeric_limits<float>::max());
        if (!std::isfinite(d) || d < -MaxFloat || d > MaxFloat)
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

    std::optional<Error> ValidateRecipeError(
        const GenerationRecipe& recipe,
        const std::filesystem::path& path)
    {
        const ValidationResult report = RecipeValidator::Validate(recipe);
        if (!report.HasErrors())
        {
            return std::nullopt;
        }
        Error error = MakeError(
            ErrorCode::InvalidArgument,
            report.Errors.front().Field,
            report.Errors.front().Message,
            path);
        return error;
    }
}

    JsonRecipeRepository::JsonRecipeRepository(
        IFileSystem& fileSystem,
        IAtomicFileWriter& atomicWriter) noexcept
        : fileSystem_(&fileSystem)
        , atomicWriter_(&atomicWriter)
    {
    }

    Result<GenerationRecipe> JsonRecipeRepository::Load(const std::filesystem::path& path) const
    {
        const auto canonical = fileSystem_->Canonical(path);
        if (!canonical.HasValue())
        {
            return Result<GenerationRecipe>::Failure(canonical.Error());
        }
        const std::filesystem::path resolvedPath = canonical.Value().Path;
        if (fileSystem_->IsDirectory(resolvedPath))
        {
            return FailIo<GenerationRecipe>(ErrorCode::IsDirectory, "Recipe path is a directory.", path);
        }
        if (!fileSystem_->Exists(resolvedPath))
        {
            return FailIo<GenerationRecipe>(ErrorCode::NotFound, "Recipe file does not exist.", path);
        }

        std::ifstream stream(resolvedPath, std::ios::binary);
        if (!stream.is_open())
        {
            return FailIo<GenerationRecipe>(ErrorCode::Unknown, "Failed to open recipe file.", path);
        }
        std::string text(
            (std::istreambuf_iterator<char>(stream)),
            std::istreambuf_iterator<char>());
        if (stream.bad())
        {
            return FailIo<GenerationRecipe>(ErrorCode::Unknown, "Failed to read recipe file.", path);
        }

        try
        {
            const json root = json::parse(text, nullptr, true, true);

            if (!root.is_object())
            {
                return FailWithField<GenerationRecipe>(
                    ErrorCode::InvalidArgument, "recipe", "Recipe root must be a JSON object.", path);
            }

            for (auto it = root.begin(); it != root.end(); ++it)
            {
                const std::string key = it.key();
                if (key != "schemaVersion" && key != "algorithmVersion" && key != "settings")
                {
                    return FailWithField<GenerationRecipe>(
                        ErrorCode::InvalidArgument, key, "Unknown root recipe field.", path);
                }
            }
            for (const char* requiredKey : {"schemaVersion", "algorithmVersion", "settings"})
            {
                if (!root.contains(requiredKey))
                {
                    return FailWithField<GenerationRecipe>(
                        ErrorCode::InvalidArgument, requiredKey, "Missing required root recipe field.", path);
                }
            }

            if (!root.at("schemaVersion").is_number_integer())
            {
                return FailWithField<GenerationRecipe>(
                    ErrorCode::InvalidArgument, "schemaVersion", "schemaVersion must be an integer.", path);
            }
            const std::optional<std::uint64_t> schemaInt = IntegerValue(root.at("schemaVersion"));
            if (!schemaInt.has_value() || schemaInt.value() != 1ULL)
            {
                return FailWithField<GenerationRecipe>(
                    ErrorCode::InvalidArgument, "recipe.schemaVersion", "UnsupportedVersion", path);
            }

            if (!root.at("algorithmVersion").is_number_integer())
            {
                return FailWithField<GenerationRecipe>(
                    ErrorCode::InvalidArgument, "algorithmVersion", "algorithmVersion must be an integer.", path);
            }
            const std::optional<std::uint64_t> rootAlgoInt = IntegerValue(root.at("algorithmVersion"));
            if (!rootAlgoInt.has_value() || rootAlgoInt.value() != 1ULL)
            {
                return FailWithField<GenerationRecipe>(
                    ErrorCode::InvalidArgument, "recipe.algorithmVersion", "UnsupportedVersion", path);
            }

            if (!root.at("settings").is_object())
            {
                return FailWithField<GenerationRecipe>(
                    ErrorCode::InvalidArgument, "settings", "settings must be a JSON object.", path);
            }
            const json& settingsJson = root.at("settings");
            for (auto it = settingsJson.begin(); it != settingsJson.end(); ++it)
            {
                if (!IsKnownSettingsKey(it.key()))
                {
                    return FailWithField<GenerationRecipe>(
                        ErrorCode::InvalidArgument, it.key(), "Unknown generation settings field.", path);
                }
            }
            for (const IntField& field : kIntFields)
            {
                if (!settingsJson.contains(field.Key))
                {
                    return FailWithField<GenerationRecipe>(
                        ErrorCode::InvalidArgument, field.Key, "Missing required generation settings field.", path);
                }
            }
            for (const FloatField& field : kFloatFields)
            {
                if (!settingsJson.contains(field.Key))
                {
                    return FailWithField<GenerationRecipe>(
                        ErrorCode::InvalidArgument, field.Key, "Missing required generation settings field.", path);
                }
            }

            GenerationRecipe recipe;
            int settingsAlgo = 0;
            if (!TryReadInt(settingsJson, "generation.algorithmVersion", settingsAlgo))
            {
                return FailWithField<GenerationRecipe>(
                    ErrorCode::InvalidArgument, "generation.algorithmVersion",
                    "generation.algorithmVersion must be a 32-bit integer.", path);
            }
            if (settingsAlgo != 1)
            {
                return FailWithField<GenerationRecipe>(
                    ErrorCode::InvalidArgument, "recipe.algorithmVersion", "UnsupportedVersion", path);
            }
            recipe.SchemaVersion = static_cast<int>(schemaInt.value());
            recipe.AlgorithmVersion = static_cast<int>(rootAlgoInt.value());
            recipe.Settings.AlgorithmVersion = settingsAlgo;
            if (recipe.AlgorithmVersion != recipe.Settings.AlgorithmVersion)
            {
                return FailWithField<GenerationRecipe>(
                    ErrorCode::InvalidArgument, "recipe.algorithmVersion", "UnsupportedVersion", path);
            }

            for (const IntField& field : kIntFields)
            {
                if (field.Member == &GenerationSettings::AlgorithmVersion)
                {
                    continue;
                }
                if (!TryReadInt(settingsJson, field.Key, recipe.Settings.*(field.Member)))
                {
                    return FailWithField<GenerationRecipe>(
                        ErrorCode::InvalidArgument, field.Key,
                        "Integer setting must be a 32-bit integer value.", path);
                }
            }
            for (const FloatField& field : kFloatFields)
            {
                if (!TryReadFloat(settingsJson, field.Key, recipe.Settings.*(field.Member)))
                {
                    return FailWithField<GenerationRecipe>(
                        ErrorCode::InvalidArgument, field.Key,
                        "Float setting must be a finite number value.", path);
                }
            }

            if (const auto validationError = ValidateRecipeError(recipe, path); validationError.has_value())
            {
                return Result<GenerationRecipe>::Failure(*validationError);
            }
            return Result<GenerationRecipe>::Success(recipe);
        }
        catch (const nlohmann::json::exception&)
        {
            return FailWithField<GenerationRecipe>(
                ErrorCode::InvalidArgument, "schemaVersion", "Malformed recipe JSON document.", path);
        }
    }

    Result<SaveReceipt> JsonRecipeRepository::Save(
        const std::filesystem::path& path,
        const GenerationRecipe& recipe,
        bool overwrite) const
    {
        if (const auto validationError = ValidateRecipeError(recipe, path); validationError.has_value())
        {
            return Result<SaveReceipt>::Failure(*validationError);
        }

        try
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

            std::string text = root.dump(2);
            text.push_back('\n');

            const auto* raw = reinterpret_cast<const std::byte*>(text.data());
            return atomicWriter_->WriteAtomic(path, std::span<const std::byte>(raw, text.size()), overwrite);
        }
        catch (const nlohmann::json::exception&)
        {
            return FailWithField<SaveReceipt>(
                ErrorCode::InvalidArgument, "schemaVersion", "Failed to encode recipe JSON.", path);
        }
    }
}
