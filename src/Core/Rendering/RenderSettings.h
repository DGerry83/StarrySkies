#pragma once

#include <cmath>

namespace StarrySkies
{
    enum class StarSizeMode
    {
        Angular = 0,
        Legacy = 1
    };

    enum class BloomMode
    {
        Game = 0,
        Custom = 1,
        Off = 2
    };

    enum class CustomBloomPipeline
    {
        Classic = 0,
        SoftHdr = 1
    };

    enum class BloomQuality
    {
        Original = 0,
        SmoothQuarter = 1,
        SmoothHalf = 2
    };

    struct RenderSettings
    {
        float Exposure = 5.0F;
        StarSizeMode SizeMode = StarSizeMode::Legacy;
        float AngularSigma = 1.0F;
        float LegacyPixelSigma = 0.5F;
        StarrySkies::BloomMode BloomMode = StarrySkies::BloomMode::Game;
        CustomBloomPipeline BloomPipeline = CustomBloomPipeline::SoftHdr;
        BloomQuality Quality = BloomQuality::SmoothQuarter;
        float BloomThreshold = 0.08F;
        float BloomIntensity = 0.5F;
        float Extinction = 0.0F;
        float Dimming = 0.0F;

        bool IsFinite() const noexcept
        {
            return std::isfinite(Exposure) && std::isfinite(AngularSigma)
                && std::isfinite(LegacyPixelSigma) && std::isfinite(BloomThreshold)
                && std::isfinite(BloomIntensity) && std::isfinite(Extinction)
                && std::isfinite(Dimming);
        }

        bool operator==(const RenderSettings&) const = default;
    };

    constexpr float BloomThresholdToUi(float linear) noexcept
    {
        return linear * 100.0F;
    }

    constexpr float BloomThresholdFromUi(float display) noexcept
    {
        return display / 100.0F;
    }

    inline float BloomIntensityToUi(float linear) noexcept
    {
        return std::sqrt(2.0F * linear);
    }

    constexpr float BloomIntensityFromUi(float display) noexcept
    {
        return display * display * 0.5F;
    }
}
