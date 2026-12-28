#include "Core/Rendering/SiderealSky.h"
#include "Infrastructure/F4SE/SiderealSkyAdapter.h"

#include <cmath>
#include <cstddef>
#include <iostream>

namespace
{
    int g_checks = 0;
    int g_failures = 0;

    void Expect(bool condition, const char* detail)
    {
        ++g_checks;
        if (!condition)
        {
            ++g_failures;
            std::cout << "FAIL: " << detail << '\n';
        }
    }

    void SetRotation(StarrySkies::SkyTransformSnapshot& target, const StarrySkies::Matrix3& source)
    {
        for (std::size_t row = 0; row < 3; ++row)
        {
            for (std::size_t col = 0; col < 3; ++col)
            {
                target.RotationRows[row][col] = static_cast<float>(source[row][col]);
            }
        }
    }

    StarrySkies::Matrix3 Transpose(const StarrySkies::Matrix3& source)
    {
        StarrySkies::Matrix3 result{};
        for (std::size_t row = 0; row < 3; ++row)
        {
            for (std::size_t col = 0; col < 3; ++col)
            {
                result[row][col] = source[col][row];
            }
        }
        return result;
    }

    void ExpectRotation(const StarrySkies::SkyTransformSnapshot& actual, const StarrySkies::Matrix3& expected, const char* detail)
    {
        double maxError = 0.0;
        for (std::size_t row = 0; row < 3; ++row)
        {
            for (std::size_t col = 0; col < 3; ++col)
            {
                maxError = std::max(maxError, std::abs(static_cast<double>(actual.RotationRows[row][col]) - expected[row][col]));
            }
        }
        Expect(maxError < 1e-6, detail);
    }
}

int main()
{
    const StarrySkies::Vector3 vanillaAxis{-0.09F, 0.35F, 1.0F};
    StarrySkies::EngineFrame frame{};
    SetRotation(frame.CurrentSkyTransform, Transpose(StarrySkies::MakeAxisAngleRotation(vanillaAxis, 1.0)));
    SetRotation(frame.PreviousSkyTransform, Transpose(StarrySkies::MakeAxisAngleRotation(vanillaAxis, 0.9)));
    frame.CurrentSkyTransform.Translation = {10.0F, 20.0F, 30.0F};
    frame.PreviousSkyTransform.Translation = {9.0F, 19.0F, 29.0F};
    frame.CurrentSkyTransform.Scale = 2.0F;
    frame.PreviousSkyTransform.Scale = 1.5F;

    constexpr double currentDays = 198.1078643798828;
    StarrySkies::ApplySiderealSkyTransforms(frame, currentDays);
    const double elapsedDays = 0.5 * 0.1 * 1.0027 / (2.0 * std::acos(-1.0));
    ExpectRotation(frame.CurrentSkyTransform, Transpose(StarrySkies::ComputeSiderealSkyRotation(currentDays)), "current engine rows transpose the absolute sidereal world rotation");
    ExpectRotation(frame.PreviousSkyTransform, Transpose(StarrySkies::ComputeSiderealSkyRotation(currentDays - elapsedDays)), "previous engine rows preserve the engine frame delta");
    Expect(frame.CurrentSkyTransform.Translation == std::array<float, 3>{10.0F, 20.0F, 30.0F}, "current translation is preserved");
    Expect(frame.PreviousSkyTransform.Translation == std::array<float, 3>{9.0F, 19.0F, 29.0F}, "previous translation is preserved");
    Expect(frame.CurrentSkyTransform.Scale == 2.0F && frame.PreviousSkyTransform.Scale == 1.5F, "transform scales are preserved");

    std::cout << "SiderealSkyAdapterTests checks=" << g_checks << " failures=" << g_failures << '\n';
    return g_failures == 0 ? 0 : 1;
}
