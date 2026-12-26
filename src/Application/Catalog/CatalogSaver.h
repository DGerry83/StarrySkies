#pragma once

#include "ICatalogRepository.h"
#include "../Persistence/IFileSystem.h"
#include "../Persistence/Result.h"

#include <filesystem>
#include <vector>

namespace StarrySkies
{
    class CatalogSaver
    {
    public:
        CatalogSaver(
            ICatalogRepository& repository,
            IFileSystem& fileSystem,
            std::vector<ApprovedRoot> approvedRoots) noexcept;

        Result<SaveReceipt> Save(
            const std::filesystem::path& path,
            const Catalog& catalog,
            bool overwrite = true) const;

    private:
        ICatalogRepository* repository_;
        IFileSystem* fileSystem_;
        std::vector<ApprovedRoot> approvedRoots_;
    };
}
