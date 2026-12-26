#include "RecipeValidator.h"

#include <optional>
#include <string>
#include <string_view>

namespace StarrySkies
{
namespace
{
    constexpr double kHeroMagnitudeSeparation = 1.17;

    void AddFieldError(ValidationResult& result, std::string_view field, std::string_view message)
    {
        result.Errors.push_back(ValidationError{
            std::string(field),
            std::string(message),
            std::nullopt});
    }

    bool CheckFloatField(
        ValidationResult& result,
        std::string_view field,
        float value,
        float minimum,
        float maximum)
    {
        if (!std::isfinite(value))
        {
            AddFieldError(result, field, "Value must be finite.");
            return false;
        }

        if (value < minimum || value > maximum)
        {
            AddFieldError(result, field, "Value is outside canonical bounds.");
            return false;
        }
        return true;
    }

    bool CheckIntegerField(
        ValidationResult& result,
        std::string_view field,
        int value,
        int minimum,
        int maximum)
    {
        if (value < minimum || value > maximum)
        {
            AddFieldError(result, field, "Value is outside canonical bounds.");
            return false;
        }
        return true;
    }
}

    ValidationResult RecipeValidator::Validate(const GenerationRecipe& recipe)
    {
        ValidationResult result{};
        const GenerationSettings& settings = recipe.Settings;

        CheckIntegerField(result, "generation.algorithmVersion", settings.AlgorithmVersion, 1, 1);
        CheckIntegerField(result, "generation.seed", settings.Seed, 0, 2147483647);
        const bool countValid = CheckIntegerField(result, "generation.count", settings.Count, 1, 500000);
        const bool minMagnitudeValid = CheckFloatField(result, "generation.minMagnitude", settings.MinMagnitude, -2.0F, 3.0F);
        const bool maxMagnitudeValid = CheckFloatField(result, "generation.maxMagnitude", settings.MaxMagnitude, 5.0F, 12.0F);
        const bool heroCountValid = CheckIntegerField(result, "generation.heroCount", settings.HeroCount, 16, 1024);
        CheckFloatField(result, "generation.mainSequenceStrength", settings.MainSequenceStrength, 0.0F, 1.0F);
        CheckFloatField(result, "generation.redGiantFrequency", settings.RedGiantFrequency, 0.0F, 1.0F);
        CheckFloatField(result, "generation.colorSaturation", settings.ColorSaturation, 0.5F, 4.0F);
        CheckFloatField(result, "generation.magnitudeBias", settings.MagnitudeBias, 0.02F, 0.5F);
        CheckFloatField(result, "generation.populationBias", settings.PopulationBias, -1.0F, 1.0F);
        CheckFloatField(result, "generation.clustering", settings.Clustering, 0.0F, 1.0F);
        CheckFloatField(result, "generation.discFlatness", settings.DiscFlatness, 0.0F, 1.0F);
        CheckFloatField(result, "generation.discFalloff", settings.DiscFalloff, 0.5F, 10.0F);
        CheckFloatField(result, "generation.bandBoost", settings.BandBoost, 0.0F, 10.0F);
        CheckFloatField(result, "generation.bandSharpness", settings.BandSharpness, 1.0F, 50.0F);
        CheckFloatField(result, "generation.bulgeIntensity", settings.BulgeIntensity, 0.0F, 20.0F);
        CheckFloatField(result, "generation.bulgeWidth", settings.BulgeWidth, 0.01F, 1.57F);
        CheckFloatField(result, "generation.bulgeHeight", settings.BulgeHeight, 0.01F, 1.0F);
        CheckFloatField(result, "generation.bulgeSoftness", settings.BulgeSoftness, 0.0F, 1.0F);
        CheckFloatField(result, "generation.bulgeNoiseScale", settings.BulgeNoiseScale, 0.0F, 100.0F);
        CheckFloatField(result, "generation.bulgeNoiseStrength", settings.BulgeNoiseStrength, 0.0F, 1.0F);

        if (minMagnitudeValid && maxMagnitudeValid
            && !(static_cast<double>(settings.MaxMagnitude)
                > static_cast<double>(settings.MinMagnitude) + kHeroMagnitudeSeparation))
        {
            AddFieldError(
                result,
                "generation.maxMagnitude",
                "MaxMagnitude does not exceed MinMagnitude by hero separation.");
        }

        if (countValid && heroCountValid && settings.HeroCount > settings.Count / 4)
        {
            AddFieldError(
                result,
                "generation.heroCount",
                "HeroCount exceeds Count divided by four.");
        }

        if (recipe.SchemaVersion != 1)
        {
            AddFieldError(result, "recipe.schemaVersion", "Recipe schema version is not supported.");
        }

        if (recipe.AlgorithmVersion != 1 || recipe.AlgorithmVersion != recipe.Settings.AlgorithmVersion)
        {
            AddFieldError(
                result,
                "recipe.algorithmVersion",
                "Recipe algorithm version is unsupported or does not match settings.");
        }

        const bool valid = result.IsValid();
        result.AcceptedCount = valid ? 1 : 0;
        result.RejectedCount = valid ? 0 : 1;
        return result;
    }
}
