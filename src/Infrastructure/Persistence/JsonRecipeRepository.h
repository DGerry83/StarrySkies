#pragma once

#include "Application/Generation/IRecipeRepository.h"

namespace StarrySkies
{
    class IFileSystem;
    class IAtomicFileWriter;

    class JsonRecipeRepository final : public IRecipeRepository
    {
    public:
        JsonRecipeRepository(IFileSystem& fileSystem, IAtomicFileWriter& atomicWriter) noexcept;

        Result<GenerationRecipe> Load(const std::filesystem::path& path) const override;
        Result<SaveReceipt> Save(
            const std::filesystem::path& path,
            const GenerationRecipe& recipe,
            bool overwrite = true) const override;

    private:
        IFileSystem* fileSystem_;
        IAtomicFileWriter* atomicWriter_;
    };
}
