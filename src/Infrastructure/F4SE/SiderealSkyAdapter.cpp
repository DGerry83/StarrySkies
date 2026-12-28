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

    StarrySkies::Matrix3 Transpose(const StarrySkies::Matrix3& matrix) noexcept
    {
        StarrySkies::Matrix3 result{};
        for (std::size_t row = 0; row < 3; ++row)
        {
            for (std::size_t col = 0; col < 3; ++col)
            {
                result[row][col] = matrix[col][row];
            }
        }
        return result;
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
        ApplyRotation(frame.CurrentSkyTransform, Transpose(ComputeSiderealSkyRotation(currentGameDays)));
        ApplyRotation(frame.PreviousSkyTransform, Transpose(ComputeSiderealSkyRotation(previousGameDays)));
    }
}
