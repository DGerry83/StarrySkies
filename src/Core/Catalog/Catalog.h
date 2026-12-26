#pragma once

#include "CatalogMetadata.h"
#include "StarRecord.h"

#include <cstdint>
#include <filesystem>
#include <vector>

namespace StarrySkies
{
    struct CatalogId
    {
        std::uint64_t High = 0;
        std::uint64_t Low = 0;

        bool operator==(const CatalogId&) const = default;
    };

    struct Catalog
    {
        CatalogId Id{};
        CatalogMetadata Metadata{};
        std::vector<StarRecord> Stars;
        std::filesystem::path SourcePath;

        bool operator==(const Catalog&) const = default;
    };
}
