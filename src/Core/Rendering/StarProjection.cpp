#include "StarProjection.h"

#include <algorithm>
#include <cmath>

namespace StarrySkies
{
    namespace
    {
        constexpr float kPi = 3.14159265F;
        constexpr float kArcminPerRadian = 10800.0F;
        constexpr float kMinSigmaPixels = 0.5F;
        constexpr float kMaxSigmaPixels = 100.0F;
        constexpr float kQuadHalfExtentSigmas = 3.5F;
        constexpr float kBehindCameraLimitZ = 0.001F;
    }

    ProjectionResult ProjectStar(
        const Vector3& rotatedDirection,
        const CameraBasis& cameraBasis,
        const ProjectionTarget& target,
        StarSizeMode sizeMode,
        float angularSigma,
        float legacyPixelSigma) noexcept
    {
        const float width = static_cast<float>(target.Width);
        const float height = static_cast<float>(target.Height);

        if (target.Width == 0 || target.Height == 0
            || !cameraBasis.Right.IsFinite()
            || !cameraBasis.Up.IsFinite()
            || !cameraBasis.Forward.IsFinite()
            || !std::isfinite(cameraBasis.VerticalFovRadians)
            || cameraBasis.VerticalFovRadians <= 0.0F
            || !rotatedDirection.IsFinite())
        {
            return ProjectionResult{};
        }

        const float viewX = rotatedDirection.Dot(cameraBasis.Right);
        const float viewY = rotatedDirection.Dot(cameraBasis.Up);
        const float viewZ = rotatedDirection.Dot(cameraBasis.Forward);
        if (!std::isfinite(viewX) || !std::isfinite(viewY) || !std::isfinite(viewZ)
            || viewZ <= kBehindCameraLimitZ)
        {
            return ProjectionResult{};
        }

        const float tanHalfFovY = std::tan(cameraBasis.VerticalFovRadians * 0.5F);
        if (!std::isfinite(tanHalfFovY) || tanHalfFovY <= 0.0F)
        {
            return ProjectionResult{};
        }

        const float aspect = width / height;
        if (!std::isfinite(aspect) || aspect <= 0.0F)
        {
            return ProjectionResult{};
        }

        const float rawSigma = (sizeMode == StarSizeMode::Angular)
            ? (angularSigma * (kPi / kArcminPerRadian) * height / (2.0F * tanHalfFovY))
            : legacyPixelSigma;
        const float sigma = std::isfinite(rawSigma)
            ? std::clamp(rawSigma, kMinSigmaPixels, kMaxSigmaPixels)
            : kMinSigmaPixels;
        const float halfExtentPx = kQuadHalfExtentSigmas * sigma;

        const float ndcX = viewX / (viewZ * tanHalfFovY * aspect);
        const float ndcY = viewY / (viewZ * tanHalfFovY);
        const float centerX = (ndcX * 0.5F + 0.5F) * width;
        const float centerY = (0.5F - ndcY * 0.5F) * height;
        if (!std::isfinite(centerX) || !std::isfinite(centerY)
            || centerX < -halfExtentPx || centerX > width + halfExtentPx
            || centerY < -halfExtentPx || centerY > height + halfExtentPx)
        {
            return ProjectionResult{};
        }

        return ProjectionResult{true, centerX, centerY, sigma, halfExtentPx, viewZ};
    }
}
