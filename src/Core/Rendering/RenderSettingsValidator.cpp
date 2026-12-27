#include "RenderSettingsValidator.h"

#include <optional>

namespace
{
    void CheckFloatField(StarrySkies::ValidationResult& result, const char* field, float value, float minimum, float maximum)
    {
        if (!std::isfinite(value))
        {
            result.Errors.push_back(StarrySkies::ValidationError{field, "Value must be finite.", std::nullopt});
            return;
        }

        if (value < minimum || value > maximum)
        {
            result.Errors.push_back(StarrySkies::ValidationError{field, "Value is outside canonical bounds.", std::nullopt});
        }
    }

    bool IsValidSizeMode(StarrySkies::StarSizeMode mode) noexcept
    {
        switch (mode)
        {
            case StarrySkies::StarSizeMode::Angular:
            case StarrySkies::StarSizeMode::Legacy:
                return true;
            default:
                return false;
        }
    }

    bool IsValidBloomMode(StarrySkies::BloomMode mode) noexcept
    {
        switch (mode)
        {
            case StarrySkies::BloomMode::Game:
            case StarrySkies::BloomMode::Custom:
            case StarrySkies::BloomMode::Off:
                return true;
            default:
                return false;
        }
    }

    bool IsValidCustomBloomPipeline(StarrySkies::CustomBloomPipeline pipeline) noexcept
    {
        switch (pipeline)
        {
            case StarrySkies::CustomBloomPipeline::Classic:
            case StarrySkies::CustomBloomPipeline::SoftHdr:
                return true;
            default:
                return false;
        }
    }

    bool IsValidBloomQuality(StarrySkies::BloomQuality quality) noexcept
    {
        switch (quality)
        {
            case StarrySkies::BloomQuality::Original:
            case StarrySkies::BloomQuality::SmoothQuarter:
            case StarrySkies::BloomQuality::SmoothHalf:
                return true;
            default:
                return false;
        }
    }

    void CheckEnumField(bool valid, StarrySkies::ValidationResult& result, const char* field)
    {
        if (!valid)
        {
            result.Errors.push_back(StarrySkies::ValidationError{field, "Enumeration value is not supported.", std::nullopt});
        }
    }
}

namespace StarrySkies
{
    ValidationResult RenderSettingsValidator::Validate(const RenderSettings& settings)
    {
        ValidationResult result{};
        CheckFloatField(result, "render.exposure", settings.Exposure, -2.0F, 8.0F);
        CheckEnumField(IsValidSizeMode(settings.SizeMode), result, "render.starSizeMode");
        CheckFloatField(result, "render.angularSigma", settings.AngularSigma, 1.0F, 2.0F);
        CheckFloatField(result, "render.legacyPixelSigma", settings.LegacyPixelSigma, 0.5F, 4.0F);
        CheckEnumField(IsValidBloomMode(settings.BloomMode), result, "render.bloomMode");
        CheckEnumField(IsValidCustomBloomPipeline(settings.BloomPipeline), result, "render.customBloomPipeline");
        CheckEnumField(IsValidBloomQuality(settings.Quality), result, "render.bloomQuality");
        CheckFloatField(result, "render.bloomThreshold", settings.BloomThreshold, 0.0F, 0.1F);
        CheckFloatField(result, "render.bloomIntensity", settings.BloomIntensity, 0.0F, 2.0F);
        CheckFloatField(result, "render.extinction", settings.Extinction, 0.0F, 2.0F);
        CheckFloatField(result, "render.dimming", settings.Dimming, 0.0F, 2.0F);
        return result;
    }

    void RenderSettingsValidator::Reset(RenderSettings& settings) noexcept
    {
        settings = RenderSettings{};
    }
}
