#pragma once

#include "Core/Catalog/MathTypes.h"

#include <array>

namespace StarrySkies
{
    using Matrix3 = std::array<std::array<double, 3>, 3>;

    Matrix3 MakeAxisAngleRotation(const Vector3& axis, double angleRadians) noexcept;

    Matrix3 ComputeSiderealSkyRotation(double daysPassed, double latitudeDegrees = 42.34553) noexcept;

    double ComputeGameDaysFromCalendar(int gameYear, unsigned int gameMonth, unsigned int gameDay, double gameHour) noexcept;

    double EstimatePreviousGameDays(
        double currentGameDays,
        const Matrix3& currentEngineRows,
        const Matrix3& previousEngineRows,
        double engineRotateDays = 1.0027) noexcept;
}
