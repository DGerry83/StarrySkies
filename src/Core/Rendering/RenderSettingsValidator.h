#pragma once

#include "RenderSettings.h"
#include "../Catalog/ValidationResult.h"

namespace StarrySkies
{
    class RenderSettingsValidator
    {
    public:
        static ValidationResult Validate(const RenderSettings& settings);
        static void Reset(RenderSettings& settings) noexcept;
    };
}
