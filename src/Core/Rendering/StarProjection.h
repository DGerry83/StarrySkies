#pragma once

#include "../Catalog/MathTypes.h"
#include "RenderSettings.h"

#include <cstdint>

namespace StarrySkies
{
    struct CameraBasis
    {
        Vector3 Right{};
        Vector3 Up{};
        Vector3 Forward{};
        float VerticalFovRadians = 0.0F;

        bool operator==(const CameraBasis&) const = default;
    };

    struct ProjectionTarget
    {
        std::uint32_t Width = 0;
        std::uint32_t Height = 0;

        bool operator==(const ProjectionTarget&) const = default;
    };

    struct ProjectionResult
    {
        bool IsVisible = false;
        float CenterX = 0.0F;
        float CenterY = 0.0F;
        float SigmaPixels = 0.5F;
        float HalfExtentPixels = 0.0F;
        float ViewZ = 0.0F;

        bool operator==(const ProjectionResult&) const = default;
    };

    ProjectionResult ProjectStar(
        const Vector3& rotatedDirection,
        const CameraBasis& cameraBasis,
        const ProjectionTarget& target,
        StarSizeMode sizeMode,
        float angularSigma,
        float legacyPixelSigma) noexcept;
}
