#include "../../src/Core/Generation/RecipeValidator.h"

#include <cmath>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>

namespace
{
    int failures = 0;
    int checks = 0;

    void Check(bool condition, std::string_view label)
    {
        ++checks;
        if (!condition)
        {
            ++failures;
            std::cout << "FAIL: " << label << '\n';
        }
    }

    bool HasError(const StarrySkies::ValidationResult& result, std::string_view field)
    {
        for (const auto& error : result.Errors)
        {
            if (error.Field == field)
            {
                return true;
            }
        }
        return false;
    }

    bool HasErrorMessage(const StarrySkies::ValidationResult& result, std::string_view field, std::string_view message)
    {
        for (const auto& error : result.Errors)
        {
            if (error.Field == field && error.Message == message)
            {
                return true;
            }
        }
        return false;
    }

    bool IsSingleFieldError(
        const StarrySkies::ValidationResult& result,
        std::string_view field,
        std::string_view message)
    {
        return result.HasErrors() && result.ErrorCount() == 1
            && HasErrorMessage(result, field, message);
    }

    struct FloatCase
    {
        const char* FieldName;
        float StarrySkies::GenerationSettings::* Member;
        float Min;
        float Max;
    };

    const FloatCase kFloatCases[] = {
        {"generation.minMagnitude", &StarrySkies::GenerationSettings::MinMagnitude, -2.0F, 3.0F},
        {"generation.maxMagnitude", &StarrySkies::GenerationSettings::MaxMagnitude, 5.0F, 12.0F},
        {"generation.mainSequenceStrength", &StarrySkies::GenerationSettings::MainSequenceStrength, 0.0F, 1.0F},
        {"generation.redGiantFrequency", &StarrySkies::GenerationSettings::RedGiantFrequency, 0.0F, 1.0F},
        {"generation.colorSaturation", &StarrySkies::GenerationSettings::ColorSaturation, 0.5F, 4.0F},
        {"generation.magnitudeBias", &StarrySkies::GenerationSettings::MagnitudeBias, 0.02F, 0.5F},
        {"generation.populationBias", &StarrySkies::GenerationSettings::PopulationBias, -1.0F, 1.0F},
        {"generation.clustering", &StarrySkies::GenerationSettings::Clustering, 0.0F, 1.0F},
        {"generation.discFlatness", &StarrySkies::GenerationSettings::DiscFlatness, 0.0F, 1.0F},
        {"generation.discFalloff", &StarrySkies::GenerationSettings::DiscFalloff, 0.5F, 10.0F},
        {"generation.bandBoost", &StarrySkies::GenerationSettings::BandBoost, 0.0F, 10.0F},
        {"generation.bandSharpness", &StarrySkies::GenerationSettings::BandSharpness, 1.0F, 50.0F},
        {"generation.bulgeIntensity", &StarrySkies::GenerationSettings::BulgeIntensity, 0.0F, 20.0F},
        {"generation.bulgeWidth", &StarrySkies::GenerationSettings::BulgeWidth, 0.01F, 1.57F},
        {"generation.bulgeHeight", &StarrySkies::GenerationSettings::BulgeHeight, 0.01F, 1.0F},
        {"generation.bulgeSoftness", &StarrySkies::GenerationSettings::BulgeSoftness, 0.0F, 1.0F},
        {"generation.bulgeNoiseScale", &StarrySkies::GenerationSettings::BulgeNoiseScale, 0.0F, 100.0F},
        {"generation.bulgeNoiseStrength", &StarrySkies::GenerationSettings::BulgeNoiseStrength, 0.0F, 1.0F},
    };

    void TestDefaults()
    {
        using StarrySkies::GenerationRecipe;
        using StarrySkies::RecipeValidator;

        const GenerationRecipe recipe{};
        Check(recipe == GenerationRecipe{}, "Default equality operator");
        Check(recipe.SchemaVersion == 1, "Default SchemaVersion");
        Check(recipe.AlgorithmVersion == 1, "Default root AlgorithmVersion");
        Check(recipe.Settings.AlgorithmVersion == 1, "Default settings AlgorithmVersion");
        Check(recipe.Settings.Seed == 12345, "Default Seed");
        Check(recipe.Settings.Count == 50000, "Default Count");
        Check(recipe.Settings.HeroCount == 128, "Default HeroCount");
        Check(recipe.Settings.MinMagnitude == -1.0F, "Default MinMagnitude");
        Check(recipe.Settings.MaxMagnitude == 10.0F, "Default MaxMagnitude");
        Check(recipe.Settings.MainSequenceStrength == 0.8F, "Default MainSequenceStrength");
        Check(recipe.Settings.RedGiantFrequency == 0.05F, "Default RedGiantFrequency");
        Check(recipe.Settings.ColorSaturation == 1.0F, "Default ColorSaturation");
        Check(recipe.Settings.MagnitudeBias == 0.25F, "Default MagnitudeBias");
        Check(recipe.Settings.PopulationBias == 0.0F, "Default PopulationBias");
        Check(recipe.Settings.Clustering == 0.6F, "Default Clustering");
        Check(recipe.Settings.DiscFlatness == 0.85F, "Default DiscFlatness");
        Check(recipe.Settings.DiscFalloff == 3.0F, "Default DiscFalloff");
        Check(recipe.Settings.BandBoost == 0.0F, "Default BandBoost");
        Check(recipe.Settings.BandSharpness == 20.0F, "Default BandSharpness");
        Check(recipe.Settings.BulgeIntensity == 5.0F, "Default BulgeIntensity");
        Check(recipe.Settings.BulgeWidth == 0.5F, "Default BulgeWidth");
        Check(recipe.Settings.BulgeHeight == 0.5F, "Default BulgeHeight");
        Check(recipe.Settings.BulgeSoftness == 0.0F, "Default BulgeSoftness");
        Check(recipe.Settings.BulgeNoiseScale == 20.0F, "Default BulgeNoiseScale");
        Check(recipe.Settings.BulgeNoiseStrength == 0.0F, "Default BulgeNoiseStrength");
        Check(recipe.Settings.IsFinite(), "Default IsFinite");

        const auto result1 = RecipeValidator::Validate(recipe);
        const auto result2 = RecipeValidator::Validate(recipe);
        Check(result1.IsValid() && !result1.HasErrors() && result1.ErrorCount() == 0, "Default recipe valid");
        Check(result1.Errors.empty(), "Default valid result has empty error vector");
        Check(result1.AcceptedCount == 1 && result1.RejectedCount == 0, "Default valid result counts");
        Check(result1 == result2, "Validation determinism for default recipe");

        GenerationRecipe modified{};
        modified.Settings.BandBoost = 1.0F;
        Check(!(modified == recipe), "Inequality when a field changes");
    }

    void TestSchemaAndAlgorithmVersions()
    {
        using StarrySkies::GenerationRecipe;
        using StarrySkies::RecipeValidator;

        for (int schema : {0, 2, -1, 2147483647})
        {
            GenerationRecipe recipe{};
            recipe.SchemaVersion = schema;
            const auto result = RecipeValidator::Validate(recipe);
            Check(!result.IsValid() && result.HasErrors(), "Invalid SchemaVersion rejected");
            Check(IsSingleFieldError(result, "recipe.schemaVersion", "Recipe schema version is not supported."),
                "SchemaVersion single error field/message");
            Check(result.AcceptedCount == 0 && result.RejectedCount == 1, "SchemaVersion rejected counts");
        }

        for (int algorithm : {0, 2, -1})
        {
            GenerationRecipe rootOnly{};
            rootOnly.AlgorithmVersion = algorithm;
            const auto rootResult = RecipeValidator::Validate(rootOnly);
            Check(IsSingleFieldError(rootResult, "recipe.algorithmVersion",
                "Recipe algorithm version is unsupported or does not match settings."),
                "Root-only AlgorithmVersion rejected with recipe.algorithmVersion");

            GenerationRecipe nestedOnly{};
            nestedOnly.Settings.AlgorithmVersion = algorithm;
            const auto nestedResult = RecipeValidator::Validate(nestedOnly);
            Check(nestedResult.HasErrors() && nestedResult.ErrorCount() == 2
                && HasErrorMessage(nestedResult, "generation.algorithmVersion", "Value is outside canonical bounds.")
                && HasError(nestedResult, "recipe.algorithmVersion"),
                "Nested-only AlgorithmVersion produces generation and recipe algorithm errors");
        }

        GenerationRecipe both{};
        both.AlgorithmVersion = 2;
        both.Settings.AlgorithmVersion = 2;
        const auto bothResult = RecipeValidator::Validate(both);
        Check(!bothResult.IsValid() && HasError(bothResult, "recipe.algorithmVersion")
            && HasError(bothResult, "generation.algorithmVersion"),
            "Both algorithm versions 2 rejected");

        GenerationRecipe mismatch{};
        mismatch.AlgorithmVersion = 1;
        mismatch.Settings.AlgorithmVersion = 1;
        Check(RecipeValidator::Validate(mismatch).IsValid(), "Matching algorithm version 1 valid");
    }

    void TestIntegerRanges()
    {
        using StarrySkies::GenerationRecipe;
        using StarrySkies::RecipeValidator;
        constexpr std::string_view kBoundsMessage = "Value is outside canonical bounds.";

        for (int seed : {-1, -5, std::numeric_limits<int>::min()})
        {
            GenerationRecipe recipe{};
            recipe.Settings.Seed = seed;
            Check(IsSingleFieldError(RecipeValidator::Validate(recipe), "generation.seed", kBoundsMessage),
                "Seed below minimum rejected");
        }
        for (int seed : {0, 99999, 2147483647})
        {
            GenerationRecipe recipe{};
            recipe.Settings.Seed = seed;
            Check(RecipeValidator::Validate(recipe).IsValid(), "Seed API boundary valid");
        }

        for (int count : {0, -1, std::numeric_limits<int>::min()})
        {
            GenerationRecipe recipe{};
            recipe.Settings.Count = count;
            const auto result = RecipeValidator::Validate(recipe);
            Check(IsSingleFieldError(result, "generation.count", kBoundsMessage),
                "Count below minimum rejected without cross-field cascade");
        }
        {
            GenerationRecipe above{};
            above.Settings.Count = 500001;
            Check(IsSingleFieldError(RecipeValidator::Validate(above), "generation.count", kBoundsMessage),
                "Count above API maximum 500000 rejected");
            GenerationRecipe maxCount{};
            maxCount.Settings.Count = 500000;
            Check(RecipeValidator::Validate(maxCount).IsValid(), "Count API maximum 500000 valid");
            GenerationRecipe uiLow{};
            uiLow.Settings.Count = 500;
            uiLow.Settings.HeroCount = 16;
            Check(RecipeValidator::Validate(uiLow).IsValid(), "Count 500 valid under API range (below UI min 1000)");
        }

        for (int heroes : {0, 15, -1, 1025, 100000})
        {
            GenerationRecipe recipe{};
            recipe.Settings.HeroCount = heroes;
            recipe.Settings.Count = 500000;
            Check(IsSingleFieldError(RecipeValidator::Validate(recipe), "generation.heroCount", kBoundsMessage),
                "HeroCount outside [16,1024] rejected with range message only");
        }
        for (int heroes : {16, 1024})
        {
            GenerationRecipe recipe{};
            recipe.Settings.HeroCount = heroes;
            recipe.Settings.Count = 500000;
            Check(RecipeValidator::Validate(recipe).IsValid(), "HeroCount API range boundary valid");
        }
    }

    void TestFloatRangesAndFiniteValues()
    {
        using StarrySkies::GenerationRecipe;
        using StarrySkies::RecipeValidator;
        const float negativeInfinity = -std::numeric_limits<float>::infinity();
        const float positiveInfinity = std::numeric_limits<float>::infinity();
        const float nan = std::numeric_limits<float>::quiet_NaN();

        Check(sizeof(kFloatCases) / sizeof(kFloatCases[0]) == 18, "Exactly 18 float fields covered");

        for (const auto& fc : kFloatCases)
        {
            {
                GenerationRecipe minRecipe{};
                minRecipe.Settings.*(fc.Member) = fc.Min;
                Check(RecipeValidator::Validate(minRecipe).IsValid(), std::string("Exact min valid: ") + fc.FieldName);
            }
            {
                GenerationRecipe maxRecipe{};
                maxRecipe.Settings.*(fc.Member) = fc.Max;
                Check(RecipeValidator::Validate(maxRecipe).IsValid(), std::string("Exact max valid: ") + fc.FieldName);
            }
            {
                GenerationRecipe below{};
                below.Settings.*(fc.Member) = std::nextafter(fc.Min, negativeInfinity);
                Check(IsSingleFieldError(RecipeValidator::Validate(below), fc.FieldName, "Value is outside canonical bounds."),
                    std::string("Adjacent float below min rejected: ") + fc.FieldName);
            }
            {
                GenerationRecipe above{};
                above.Settings.*(fc.Member) = std::nextafter(fc.Max, positiveInfinity);
                Check(IsSingleFieldError(RecipeValidator::Validate(above), fc.FieldName, "Value is outside canonical bounds."),
                    std::string("Adjacent float above max rejected: ") + fc.FieldName);
            }
            for (float nonFinite : {nan, positiveInfinity, negativeInfinity})
            {
                GenerationRecipe recipe{};
                recipe.Settings.*(fc.Member) = nonFinite;
                const auto result = RecipeValidator::Validate(recipe);
                Check(IsSingleFieldError(result, fc.FieldName, "Value must be finite."),
                    std::string("Non-finite rejected with finite error: ") + fc.FieldName);
            }
        }
    }

    void TestMagnitudeCrossFieldAndBoundaries()
    {
        using StarrySkies::GenerationRecipe;
        using StarrySkies::RecipeValidator;

        GenerationRecipe extremes{};
        extremes.Settings.MinMagnitude = 3.0F;
        extremes.Settings.MaxMagnitude = 5.0F;
        Check(RecipeValidator::Validate(extremes).IsValid(), "Closest in-range magnitude pair min=3 max=5 valid");

        GenerationRecipe narrow{};
        narrow.Settings.MinMagnitude = 1.0F;
        narrow.Settings.MaxMagnitude = 2.0F;
        const auto narrowResult = RecipeValidator::Validate(narrow);
        Check(HasError(narrowResult, "generation.maxMagnitude") && !narrowResult.IsValid(),
            "Narrow magnitude spread rejected on generation.maxMagnitude (TheStars case)");
        Check(!HasErrorMessage(narrowResult, "generation.maxMagnitude",
            "MaxMagnitude does not exceed MinMagnitude by hero separation."),
            "Magnitude cross-field branch skipped when maxMagnitude out of range");

        bool separationHoldsForAllRangeValidSamples = true;
        int minSamples = 0;
        int maxSamples = 0;
        for (float minM = -2.0F; minM <= 3.0F + 1e-6F; minM += 0.05F)
        {
            ++minSamples;
            for (float maxM = 5.0F; maxM <= 12.0F + 1e-6F; maxM += 0.05F)
            {
                ++maxSamples;
                if (!(static_cast<double>(maxM) > static_cast<double>(minM) + 1.17))
                {
                    separationHoldsForAllRangeValidSamples = false;
                }
            }
        }
        Check(separationHoldsForAllRangeValidSamples,
            "double(max) > double(min)+1.17 holds across sampled in-range grid (min<=3, max>=5)");
    }

    void TestHeroCrossField()
    {
        using StarrySkies::GenerationRecipe;
        using StarrySkies::RecipeValidator;
        constexpr std::string_view kHeroRatioMessage = "HeroCount exceeds Count divided by four.";

        struct RatioCase
        {
            int Count;
            int HeroCount;
            bool ExpectedValid;
        };
        const RatioCase cases[] = {
            {64, 16, true},
            {65, 16, true},
            {63, 16, false},
            {4096, 1024, true},
            {4095, 1024, false},
            {400, 100, true},
            {400, 101, false},
            {400, 200, false},
            {1, 16, false},
            {500000, 1024, true},
        };
        for (const auto& tc : cases)
        {
            GenerationRecipe recipe{};
            recipe.Settings.Count = tc.Count;
            recipe.Settings.HeroCount = tc.HeroCount;
            const auto result = RecipeValidator::Validate(recipe);
            Check(result.IsValid() == tc.ExpectedValid,
                "Hero ratio result for count=" + std::to_string(tc.Count) + " heroes=" + std::to_string(tc.HeroCount));
            if (!tc.ExpectedValid)
            {
                Check(IsSingleFieldError(result, "generation.heroCount", kHeroRatioMessage),
                    "Hero ratio failure reports generation.heroCount message only");
            }
        }

        GenerationRecipe badCount{};
        badCount.Settings.Count = 0;
        badCount.Settings.HeroCount = 128;
        const auto badCountResult = RecipeValidator::Validate(badCount);
        Check(badCountResult.ErrorCount() == 1 && HasError(badCountResult, "generation.count")
            && !HasErrorMessage(badCountResult, "generation.heroCount", kHeroRatioMessage),
            "Hero cross-field skipped when count fails range");

        GenerationRecipe badHero{};
        badHero.Settings.Count = 100;
        badHero.Settings.HeroCount = 2000;
        const auto badHeroResult = RecipeValidator::Validate(badHero);
        Check(badHeroResult.ErrorCount() == 1 && HasError(badHeroResult, "generation.heroCount")
            && HasErrorMessage(badHeroResult, "generation.heroCount", "Value is outside canonical bounds."),
            "Hero cross-field skipped when heroCount fails range");
    }

    void TestMultipleErrorsAndDeterminism()
    {
        using StarrySkies::GenerationRecipe;
        using StarrySkies::RecipeValidator;

        GenerationRecipe recipe{};
        recipe.SchemaVersion = 3;
        recipe.AlgorithmVersion = 4;
        recipe.Settings.Seed = -10;
        recipe.Settings.BulgeWidth = std::numeric_limits<float>::quiet_NaN();
        const auto first = RecipeValidator::Validate(recipe);
        const auto second = RecipeValidator::Validate(recipe);
        Check(first.HasErrors() && !first.IsValid(), "Multiple failures result invalid");
        Check(first.ErrorCount() == 4, "Multiple independent failures all reported (expected 4)");
        Check(HasError(first, "recipe.schemaVersion"), "Multiple errors include schemaVersion");
        Check(HasError(first, "recipe.algorithmVersion"), "Multiple errors include algorithmVersion");
        Check(HasError(first, "generation.seed"), "Multiple errors include seed");
        Check(HasError(first, "generation.bulgeWidth"), "Multiple errors include bulgeWidth");
        Check(first == second, "Deterministic ValidationResult equality across repeated calls");
    }
}

int main()
{
    TestDefaults();
    TestSchemaAndAlgorithmVersions();
    TestIntegerRanges();
    TestFloatRangesAndFiniteValues();
    TestMagnitudeCrossFieldAndBoundaries();
    TestHeroCrossField();
    TestMultipleErrorsAndDeterminism();

    if (failures == 0)
    {
        std::cout << "PASS RecipeTests checks=" << checks << " failures=" << failures << '\n';
        return 0;
    }

    std::cout << "FAIL RecipeTests checks=" << checks << " failures=" << failures << '\n';
    return 1;
}
