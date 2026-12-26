#include "MotionVectorProjection.h"

#include <cmath>

namespace StarrySkies
{
    MotionVectorResult ComputeMotionVector(
        const ClipPosition& currentClip,
        const ClipPosition& previousClip) noexcept
    {
        if (!std::isfinite(currentClip.X) || !std::isfinite(currentClip.Y)
            || !std::isfinite(currentClip.Z) || !std::isfinite(currentClip.W)
            || !std::isfinite(previousClip.X) || !std::isfinite(previousClip.Y)
            || !std::isfinite(previousClip.Z) || !std::isfinite(previousClip.W)
            || currentClip.W <= 0.0F || previousClip.W <= 0.0F)
        {
            return MotionVectorResult{};
        }

        const float currentNdcX = currentClip.X / currentClip.W;
        const float currentNdcY = currentClip.Y / currentClip.W;
        const float previousNdcX = previousClip.X / previousClip.W;
        const float previousNdcY = previousClip.Y / previousClip.W;
        const float motionX = (currentNdcX - previousNdcX) * -0.5F;
        const float motionY = (currentNdcY - previousNdcY) * 0.5F;

        if (!std::isfinite(currentNdcX) || !std::isfinite(currentNdcY)
            || !std::isfinite(previousNdcX) || !std::isfinite(previousNdcY)
            || !std::isfinite(motionX) || !std::isfinite(motionY))
        {
            return MotionVectorResult{};
        }

        return MotionVectorResult{true, motionX, motionY, 0.0F, 1.0F};
    }
}
