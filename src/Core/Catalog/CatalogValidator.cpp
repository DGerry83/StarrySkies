#include "CatalogValidator.h"

#include <cmath>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>

namespace
{
    constexpr double DirectionUnitTolerance = 1e-4;
    constexpr std::size_t DisplayNameMaxBytes = 63;
    constexpr std::size_t CreatedUtcMaxBytes = 31;
    constexpr std::size_t GenerationParamsCount = 8;

    bool IsSupportedOrigin(StarrySkies::CatalogOrigin origin) noexcept
    {
        switch (origin)
        {
            case StarrySkies::CatalogOrigin::Hyg:
            case StarrySkies::CatalogOrigin::Legacy:
            case StarrySkies::CatalogOrigin::Procedural:
            case StarrySkies::CatalogOrigin::Synthetic:
                return true;
            default:
                return false;
        }
    }

    bool IsValidRotationComponent(float value) noexcept
    {
        return std::isfinite(value) && value >= 0.0F && value <= 360.0F;
    }

    bool IsValidSpectral(int spectral) noexcept
    {
        return (spectral >= 0 && spectral <= 7) || spectral == 255;
    }

    bool IsValidUtf8(std::string_view bytes) noexcept
    {
        std::size_t i = 0;
        while (i < bytes.size())
        {
            const auto b0 = static_cast<unsigned char>(bytes[i]);
            if (b0 <= 0x7Fu)
            {
                ++i;
                continue;
            }

            std::size_t extra = 0;
            std::uint32_t codePoint = 0;
            if ((b0 & 0xE0u) == 0xC0u)
            {
                extra = 1;
                codePoint = b0 & 0x1Fu;
            }
            else if ((b0 & 0xF0u) == 0xE0u)
            {
                extra = 2;
                codePoint = b0 & 0x0Fu;
            }
            else if ((b0 & 0xF8u) == 0xF0u)
            {
                extra = 3;
                codePoint = b0 & 0x07u;
            }
            else
            {
                return false;
            }

            if (i + extra >= bytes.size())
            {
                return false;
            }
            for (std::size_t j = 1; j <= extra; ++j)
            {
                const auto bj = static_cast<unsigned char>(bytes[i + j]);
                if ((bj & 0xC0u) != 0x80u)
                {
                    return false;
                }
                codePoint = (codePoint << 6) | static_cast<std::uint32_t>(bj & 0x3Fu);
            }

            if ((extra == 1 && codePoint < 0x80u) ||
                (extra == 2 && codePoint < 0x800u) ||
                (extra == 3 && codePoint < 0x10000u) ||
                codePoint > 0x10FFFFu ||
                (codePoint >= 0xD800u && codePoint <= 0xDFFFu))
            {
                return false;
            }
            i += extra + 1;
        }
        return true;
    }

    void AddError(
        StarrySkies::ValidationResult& result,
        std::string field,
        std::string message,
        std::optional<std::size_t> starIndex = std::nullopt)
    {
        result.Errors.push_back(StarrySkies::ValidationError{
            std::move(field), std::move(message), starIndex});
    }

    void ValidateUtf8Field(
        StarrySkies::ValidationResult& result,
        const char* fieldName,
        const std::string& value,
        std::optional<std::size_t> maxBytes)
    {
        if (value.find('\0') != std::string::npos)
        {
            AddError(result, fieldName, "String must not contain an embedded NUL");
        }
        if (!IsValidUtf8(value))
        {
            AddError(result, fieldName, "String must be valid UTF-8");
        }
        if (maxBytes.has_value() && value.size() > *maxBytes)
        {
            AddError(result, fieldName, "String exceeds maximum UTF-8 byte length of " + std::to_string(*maxBytes));
        }
    }
}

namespace StarrySkies
{
    ValidationResult CatalogValidator::Validate(const Catalog& catalog)
    {
        ValidationResult result;
        const CatalogMetadata& metadata = catalog.Metadata;
        const std::vector<StarRecord>& stars = catalog.Stars;

        if (!IsSupportedOrigin(metadata.Origin))
        {
            AddError(result, "metadata.origin", "Metadata origin must be a supported CatalogOrigin value (0-3)");
        }

        ValidateUtf8Field(result, "metadata.displayName", metadata.DisplayName, DisplayNameMaxBytes);
        ValidateUtf8Field(result, "metadata.createdUtc", metadata.CreatedUtc, CreatedUtcMaxBytes);
        ValidateUtf8Field(result, "metadata.sourceName", metadata.SourceName, std::nullopt);
        ValidateUtf8Field(result, "metadata.sourceVersion", metadata.SourceVersion, std::nullopt);
        ValidateUtf8Field(result, "metadata.dataLicense", metadata.DataLicense, std::nullopt);

        if (!IsValidRotationComponent(metadata.Rotation.X))
        {
            AddError(result, "metadata.rotationX", "Rotation X must be finite and within [0, 360] degrees");
        }
        if (!IsValidRotationComponent(metadata.Rotation.Y))
        {
            AddError(result, "metadata.rotationY", "Rotation Y must be finite and within [0, 360] degrees");
        }
        if (!IsValidRotationComponent(metadata.Rotation.Z))
        {
            AddError(result, "metadata.rotationZ", "Rotation Z must be finite and within [0, 360] degrees");
        }

        for (std::size_t i = 0; i < GenerationParamsCount; ++i)
        {
            if (!std::isfinite(metadata.GenerationParams[i]))
            {
                AddError(
                    result,
                    "metadata.generationParams[" + std::to_string(i) + "]",
                    "Generation parameters must all be finite");
            }
        }

        std::uint64_t actualHeroCount = 0;
        for (const StarRecord& star : stars)
        {
            if (star.Hero)
            {
                ++actualHeroCount;
            }
        }
        if (static_cast<std::uint64_t>(metadata.HeroCount) != actualHeroCount)
        {
            AddError(result, "metadata.heroCount", "Metadata hero count must equal the number of hero-flagged stars");
        }

        std::set<std::pair<std::uint32_t, std::uint64_t>> seenIds;
        std::size_t rejectedCount = 0;
        for (std::size_t i = 0; i < stars.size(); ++i)
        {
            const StarRecord& star = stars[i];
            const std::size_t errorsBefore = result.Errors.size();
            const std::string prefix = "stars[" + std::to_string(i) + "].";

            if (!IsSupportedOrigin(star.Id.Origin))
            {
                AddError(result, prefix + "id.origin", "Star source ID origin must be a supported CatalogOrigin value (0-3)", i);
            }

            const auto key = std::make_pair(static_cast<std::uint32_t>(star.Id.Origin), star.Id.Value);
            if (!seenIds.insert(key).second)
            {
                AddError(result, prefix + "id", "Duplicate origin-qualified source record ID", i);
            }

            if (!star.Direction.IsFinite())
            {
                AddError(result, prefix + "direction", "Direction components must be finite", i);
            }
            else
            {
                const double x = static_cast<double>(star.Direction.X);
                const double y = static_cast<double>(star.Direction.Y);
                const double z = static_cast<double>(star.Direction.Z);
                const double length = std::sqrt(x * x + y * y + z * z);
                if (std::abs(length - 1.0) > DirectionUnitTolerance)
                {
                    AddError(result, prefix + "direction", "Direction length must be within 1e-4 of 1", i);
                }
            }

            if (!std::isfinite(star.ApparentMagnitude))
            {
                AddError(result, prefix + "apparentMagnitude", "Apparent magnitude must be finite", i);
            }

            if (!star.Color.IsFinite() || star.Color.R < 0.0F || star.Color.G < 0.0F || star.Color.B < 0.0F)
            {
                AddError(result, prefix + "color", "Linear RGB color components must be finite and non-negative", i);
            }

            if (!std::isfinite(star.TemperatureK) || star.TemperatureK <= 0.0F)
            {
                AddError(result, prefix + "temperatureK", "Temperature must be finite and greater than 0 K", i);
            }

            if (!std::isfinite(star.DistancePc) || star.DistancePc < 0.0F)
            {
                AddError(result, prefix + "distancePc", "Distance must be finite and >= 0 parsecs (0 means unknown)", i);
            }

            if (!IsValidSpectral(star.Spectral))
            {
                AddError(result, prefix + "spectral", "Spectral value must be in [0, 7] or 255 (unknown)", i);
            }

            if (result.Errors.size() > errorsBefore)
            {
                ++rejectedCount;
            }
        }

        result.RejectedCount = rejectedCount;
        result.AcceptedCount = stars.size() - rejectedCount;
        return result;
    }
}
