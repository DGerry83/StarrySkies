#include "SiderealSky.h"

#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>

namespace
{
    using StarrySkies::Matrix3;

    constexpr double kPi = std::numbers::pi_v<double>;
    constexpr double kTwoPi = 2.0 * kPi;
    constexpr double kSiderealDayLength = 0.997269566;
    constexpr double kDegreesToRadians = kPi / 180.0;

    Matrix3 MakeIdentityMatrix()
    {
        return Matrix3{{
            {{1.0, 0.0, 0.0}},
            {{0.0, 1.0, 0.0}},
            {{0.0, 0.0, 1.0}}}};
    }

    Matrix3 MakeNormalizedAxisAngleRotation(double x, double y, double z, double angleRadians)
    {
        const double lengthSquared = x * x + y * y + z * z;
        if (!(lengthSquared > 0.0) || !std::isfinite(lengthSquared) || !std::isfinite(angleRadians))
        {
            return MakeIdentityMatrix();
        }

        const double invLength = 1.0 / std::sqrt(lengthSquared);
        const double kx = x * invLength;
        const double ky = y * invLength;
        const double kz = z * invLength;

        const double cosAngle = std::cos(angleRadians);
        const double sinAngle = std::sin(angleRadians);
        const double oneMinusCos = 1.0 - cosAngle;

        return Matrix3{{
            {{
                cosAngle + kx * kx * oneMinusCos,
                kx * ky * oneMinusCos - kz * sinAngle,
                kx * kz * oneMinusCos + ky * sinAngle}},
            {{
                ky * kx * oneMinusCos + kz * sinAngle,
                cosAngle + ky * ky * oneMinusCos,
                ky * kz * oneMinusCos - kx * sinAngle}},
            {{
                kz * kx * oneMinusCos - ky * sinAngle,
                kz * ky * oneMinusCos + kx * sinAngle,
                cosAngle + kz * kz * oneMinusCos}}}};
    }
}

namespace StarrySkies
{
    Matrix3 MakeAxisAngleRotation(const Vector3& axis, double angleRadians) noexcept
    {
        return MakeNormalizedAxisAngleRotation(axis.X, axis.Y, axis.Z, angleRadians);
    }

    Matrix3 ComputeSiderealSkyRotation(double daysPassed, double latitudeDegrees) noexcept
    {
        if (!std::isfinite(daysPassed) || !std::isfinite(latitudeDegrees))
        {
            return MakeIdentityMatrix();
        }

        const double wrappedDays = std::fmod(daysPassed, kSiderealDayLength);
        const double angle = std::remainder(-kTwoPi * wrappedDays / kSiderealDayLength, kTwoPi);
        const double latitudeRadians = latitudeDegrees * kDegreesToRadians;
        const double cosLat = std::cos(latitudeRadians);
        const double sinLat = std::sin(latitudeRadians);
        return MakeNormalizedAxisAngleRotation(0.0, cosLat, sinLat, angle);
    }

    constexpr long long DaysFromCivil(int year, unsigned int month, unsigned int day) noexcept
    {
        const long long adjustedYear = static_cast<long long>(year) - (month <= 2 ? 1 : 0);
        const long long era = (adjustedYear >= 0 ? adjustedYear : adjustedYear - 399) / 400;
        const long long yearOfEra = adjustedYear - era * 400;
        const long long dayOfYear = (153 * static_cast<long long>(static_cast<int>(month) + (month > 2 ? -3 : 9)) + 2) / 5
            + static_cast<long long>(day) - 1;
        const long long dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
        return era * 146097 + dayOfEra - 719468;
    }

    double ComputeGameDaysFromCalendar(int gameYear, unsigned int gameMonth, unsigned int gameDay, double gameHour) noexcept
    {
        if (gameMonth < 1 || gameMonth > 12 || gameDay < 1 || gameDay > 31 || !std::isfinite(gameHour))
        {
            return std::numeric_limits<double>::quiet_NaN();
        }
        constexpr long long epochDays = DaysFromCivil(287, 10, 23);
        const long long elapsedDays = DaysFromCivil(gameYear, gameMonth, gameDay) - epochDays;
        return static_cast<double>(elapsedDays) + gameHour / 24.0;
    }

    double EstimatePreviousGameDays(
        double currentGameDays,
        const Matrix3& currentEngineRows,
        const Matrix3& previousEngineRows,
        double engineRotateDays) noexcept
    {
        if (!std::isfinite(currentGameDays) || !std::isfinite(engineRotateDays) || engineRotateDays <= 0.0)
        {
            return currentGameDays;
        }

        for (std::size_t i = 0; i < 3; ++i)
        {
            for (std::size_t j = 0; j < 3; ++j)
            {
                if (!std::isfinite(currentEngineRows[i][j]) || !std::isfinite(previousEngineRows[i][j]))
                {
                    return currentGameDays;
                }
            }
        }

        Matrix3 relative{};
        for (std::size_t i = 0; i < 3; ++i)
        {
            for (std::size_t j = 0; j < 3; ++j)
            {
                relative[i][j] = currentEngineRows[0][i] * previousEngineRows[0][j]
                    + currentEngineRows[1][i] * previousEngineRows[1][j]
                    + currentEngineRows[2][i] * previousEngineRows[2][j];
            }
        }

        const double veeX = relative[2][1] - relative[1][2];
        const double veeY = relative[0][2] - relative[2][0];
        const double veeZ = relative[1][0] - relative[0][1];

        constexpr double rawAxisX = -0.09;
        constexpr double rawAxisY = 0.35;
        constexpr double rawAxisZ = 1.0;
        const double axisLength = std::sqrt(
            rawAxisX * rawAxisX + rawAxisY * rawAxisY + rawAxisZ * rawAxisZ);
        const double axisX = rawAxisX / axisLength;
        const double axisY = rawAxisY / axisLength;
        const double axisZ = rawAxisZ / axisLength;

        const double sinComponent = 0.5 * (axisX * veeX + axisY * veeY + axisZ * veeZ);
        const double cosComponent = 0.5 * (relative[0][0] + relative[1][1] + relative[2][2] - 1.0);

        const double deltaAngle = std::atan2(sinComponent, cosComponent);
        const double elapsedEngineDays = deltaAngle * engineRotateDays / kTwoPi;
        constexpr double kCalendarDaysPerEngineDay = 0.5;
        const double previousGameDays = currentGameDays - elapsedEngineDays * kCalendarDaysPerEngineDay;
        return std::isfinite(previousGameDays) ? previousGameDays : currentGameDays;
    }
}
