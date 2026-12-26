#pragma once

#include "../Catalog/ValidationResult.h"
#include "GenerationRecipe.h"

namespace StarrySkies
{
    class RecipeValidator
    {
    public:
        static ValidationResult Validate(const GenerationRecipe& recipe);
    };
}
