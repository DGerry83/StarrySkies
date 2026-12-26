#pragma once

#include "../../Core/Generation/GenerationRecipe.h"
#include "../Persistence/IAtomicFileWriter.h"
#include "../Persistence/Result.h"

#include <filesystem>

namespace StarrySkies
{
    class IRecipeRepository
    {
    public:
        virtual ~IRecipeRepository() = default;

        virtual Result<GenerationRecipe> Load(const std::filesystem::path& path) const = 0;
        virtual Result<SaveReceipt> Save(
            const std::filesystem::path& path,
            const GenerationRecipe& recipe,
            bool overwrite = true) const = 0;
    };
}
