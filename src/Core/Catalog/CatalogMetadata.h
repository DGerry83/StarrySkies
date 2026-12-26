#pragma once

#include "MathTypes.h"

#include <array>
#include <cstdint>
#include <string>

namespace StarrySkies
{
    enum class CatalogOrigin : std::uint32_t
    {
        Hyg = 0,
        Legacy = 1,
        Procedural = 2,
        Synthetic = 3
    };

    constexpr bool IsProcedural(CatalogOrigin origin) noexcept
    {
        return origin == CatalogOrigin::Procedural;
    }

    struct CatalogMetadata
    {
        std::string DisplayName;
        CatalogOrigin Origin = CatalogOrigin::Procedural;
        bool ReadOnly = false;
        bool HasCustomName = false;
        std::uint32_t HeroCount = 0;
        std::int32_t GenerationSeed = 0;
        std::array<float, 8> GenerationParams{};
        EulerDegrees Rotation{};
        std::string CreatedUtc;
        std::string SourceName;
        std::string SourceVersion;
        std::string DataLicense;

        bool IsProcedural() const noexcept { return StarrySkies::IsProcedural(Origin); }

        bool operator==(const CatalogMetadata&) const = default;
    };
}
