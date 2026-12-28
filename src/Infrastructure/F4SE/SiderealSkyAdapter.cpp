#include "SiderealSkyAdapter.h"

#include "Core/Rendering/SiderealSky.h"

namespace
{
    StarrySkies::Matrix3 ToMatrix3(const StarrySkies::SkyTransformSnapshot& transform) noexcept
    {
        StarrySkies::Matrix3 matrix{};
        for (std::size_t row = 0; row < 3; ++row)
        {
            for (std::size_t col = 0; col < 3; ++col)
            {
                matrix[row][col] = transform.RotationRows[row][col];
            }
        }
        return matrix;
    }

    void ApplyRotation(StarrySkies::SkyTransformSnapshot& transform, const StarrySkies::Matrix3& matrix) noexcept
    {
        for (std::size_t row = 0; row < 3; ++row)
        {
            for (std::size_t col = 0; col < 3; ++col)
            {
                transform.RotationRows[row][col] = static_cast<float>(matrix[row][col]);
            }
            transform.RotationRows[row][3] = 0.0F;
        }
    }
}

namespace StarrySkies
{
    void ApplySiderealSkyTransforms(EngineFrame& frame, double currentGameDays) noexcept
    {
        const auto previousGameDays = EstimatePreviousGameDays(
            currentGameDays,
            ToMatrix3(frame.CurrentSkyTransform),
            ToMatrix3(frame.PreviousSkyTransform));
        ApplyRotation(frame.CurrentSkyTransform, ComputeSiderealSkyRotation(currentGameDays));
        ApplyRotation(frame.PreviousSkyTransform, ComputeSiderealSkyRotation(previousGameDays));
    }
}
