#pragma once

#include "Application/Catalog/ICatalogRepository.h"
#include "Application/Persistence/IAtomicFileWriter.h"
#include "Application/Persistence/IFileSystem.h"

#include <filesystem>

namespace StarrySkies
{
    class StrcCatalogRepository final : public ICatalogRepository
    {
    public:
        StrcCatalogRepository(IFileSystem& fileSystem, IAtomicFileWriter& writer) noexcept;

        Result<Catalog> Load(const std::filesystem::path& path) const override;
        Result<SaveReceipt> Save(
            const std::filesystem::path& path,
            const Catalog& catalog,
            bool overwrite = true) const override;
        Result<CatalogSummaryList> Enumerate(const std::filesystem::path& directory) const override;
        Result<Unit> Delete(const std::filesystem::path& path) override;

    private:
        IFileSystem* fileSystem_;
        IAtomicFileWriter* writer_;
    };
}
