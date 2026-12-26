#pragma once

#include "CatalogMetadata.h"
#include "MathTypes.h"

#include <cstdint>

namespace StarrySkies
{
    struct SourceRecordId
    {
        CatalogOrigin Origin = CatalogOrigin::Hyg;
        std::uint64_t Value = 0;

        bool operator==(const SourceRecordId&) const = default;
    };

    struct StarRecord
    {
        SourceRecordId Id{};
        Vector3 Direction{};
        float ApparentMagnitude = 0.0F;
        Color3 Color{};
        float TemperatureK = 0.0F;
        float DistancePc = 0.0F;
        int Spectral = 255;
        bool Hero = false;

        bool operator==(const StarRecord&) const = default;
    };
}
