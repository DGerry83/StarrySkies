#pragma once

#include "Core/Catalog/Catalog.h"
#include "Core/Generation/GenerationRecipe.h"

#include <TheStars/Core/Catalog.h>
#include <TheStars/Core/GenerationSettings.h>

#include <filesystem>

namespace StarrySkies
{
    TheStars::GenerationRecipe ToTheStarsRecipe(const GenerationRecipe& recipe);

    Catalog ConvertCatalog(
        const TheStars::Catalog& source,
        const std::filesystem::path& canonicalPath = {});

    TheStars::Catalog ConvertCatalog(const Catalog& source);
}
