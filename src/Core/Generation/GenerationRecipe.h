#pragma once

#include <cmath>

namespace StarrySkies
{
    struct GenerationSettings
    {
        int AlgorithmVersion = 1;
        int Seed = 12345;
        int Count = 50000;
        int HeroCount = 128;
        float MinMagnitude = -1.0F;
        float MaxMagnitude = 10.0F;
        float MainSequenceStrength = 0.8F;
        float RedGiantFrequency = 0.05F;
        float ColorSaturation = 1.0F;
        float MagnitudeBias = 0.25F;
        float PopulationBias = 0.0F;
        float Clustering = 0.6F;
        float DiscFlatness = 0.85F;
        float DiscFalloff = 3.0F;
        float BandBoost = 0.0F;
        float BandSharpness = 20.0F;
        float BulgeIntensity = 5.0F;
        float BulgeWidth = 0.5F;
        float BulgeHeight = 0.5F;
        float BulgeSoftness = 0.0F;
        float BulgeNoiseScale = 20.0F;
        float BulgeNoiseStrength = 0.0F;

        bool IsFinite() const noexcept
        {
            return std::isfinite(MinMagnitude) && std::isfinite(MaxMagnitude)
                && std::isfinite(MainSequenceStrength) && std::isfinite(RedGiantFrequency)
                && std::isfinite(ColorSaturation) && std::isfinite(MagnitudeBias)
                && std::isfinite(PopulationBias) && std::isfinite(Clustering)
                && std::isfinite(DiscFlatness) && std::isfinite(DiscFalloff)
                && std::isfinite(BandBoost) && std::isfinite(BandSharpness)
                && std::isfinite(BulgeIntensity) && std::isfinite(BulgeWidth)
                && std::isfinite(BulgeHeight) && std::isfinite(BulgeSoftness)
                && std::isfinite(BulgeNoiseScale) && std::isfinite(BulgeNoiseStrength);
        }

        bool operator==(const GenerationSettings&) const = default;
    };

    struct GenerationRecipe
    {
        int SchemaVersion = 1;
        int AlgorithmVersion = 1;
        GenerationSettings Settings{};

        bool operator==(const GenerationRecipe&) const = default;
    };
}
