#pragma once

#include "Catalog.h"
#include "ValidationResult.h"

namespace StarrySkies
{
    class CatalogValidator
    {
    public:
        static ValidationResult Validate(const Catalog& catalog);
    };
}
