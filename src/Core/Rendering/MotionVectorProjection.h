#pragma once

#include "../Catalog/MathTypes.h"

namespace StarrySkies
{
    struct MotionVectorResult
    {
        bool IsValid = false;
        float X = 0.0F;
        float Y = 0.0F;
        float Z = 0.0F;
        float W = 0.0F;

        bool operator==(const MotionVectorResult&) const = default;
    };

    MotionVectorResult ComputeMotionVector(
        const ClipPosition& currentClip,
        const ClipPosition& previousClip) noexcept;
}
