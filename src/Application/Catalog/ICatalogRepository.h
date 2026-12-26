#pragma once

#include "../../Core/Catalog/Catalog.h"
#include "../../Core/Catalog/CatalogMetadata.h"
#include "../Persistence/IAtomicFileWriter.h"
#include "../Persistence/Result.h"

#include <filesystem>
#include <vector>

namespace StarrySkies
{
    struct CatalogMetadataEntry
    {
        std::filesystem::path Path;
        CatalogMetadata Metadata;

        bool operator==(const CatalogMetadataEntry&) const = default;
    };

    using CatalogSummaryList = std::vector<CatalogMetadataEntry>;

    class ICatalogRepository
    {
    public:
        virtual ~ICatalogRepository() = default;

        virtual Result<Catalog> Load(const std::filesystem::path& path) const = 0;
        virtual Result<SaveReceipt> Save(
            const std::filesystem::path& path,
            const Catalog& catalog,
            bool overwrite = true) const = 0;
        virtual Result<CatalogSummaryList> Enumerate(const std::filesystem::path& directory) const = 0;
        virtual Result<Unit> Delete(const std::filesystem::path& path) = 0;
    };
}
