#include "Core/Catalog/MathTypes.h"
#include "Core/Rendering/SiderealSky.h"

#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <string>
#include <string_view>

namespace
{
    using namespace StarrySkies;

    static_assert(noexcept(MakeAxisAngleRotation(Vector3{}, 0.0)));
    static_assert(noexcept(ComputeSiderealSkyRotation(0.0)));
    static_assert(noexcept(EstimatePreviousGameDays(0.0, Matrix3{}, Matrix3{})));

    constexpr double kPi = std::numbers::pi_v<double>;
    constexpr double kTwoPi = 2.0 * kPi;
    constexpr double kSiderealDayLength = 0.997269566;
    constexpr double kDefaultEngineRotateDays = 1.0027;
    constexpr double kDefaultLatitudeDegrees = 42.34553;

    struct TestRunner
    {
        int Failures = 0;
        int Checks = 0;
        int CasesPassed = 0;

        void Check(bool condition, const std::string& label)
        {
            ++Checks;
            if (!condition)
            {
                ++Failures;
                std::cerr << "FAIL: " << label << '\n';
            }
        }

        void RunCase(const char* caseName, void (*body)(TestRunner&))
        {
            const int before = Failures;
            body(*this);
            if (Failures == before)
            {
                ++CasesPassed;
                std::cout << "PASS: " << caseName << '\n';
            }
        }
    };

    bool Near(double actual, double expected, double tolerance)
    {
        return std::isfinite(actual) && std::fabs(actual - expected) <= tolerance;
    }

    bool NearMatrix(const Matrix3& actual, const Matrix3& expected, double tolerance)
    {
        for (std::size_t i = 0; i < 3; ++i)
        {
            for (std::size_t j = 0; j < 3; ++j)
            {
                if (!Near(actual[i][j], expected[i][j], tolerance))
                {
                    return false;
                }
            }
        }
        return true;
    }

    bool IsIdentity(const Matrix3& m)
    {
        const Matrix3 identity{{
            {{1.0, 0.0, 0.0}},
            {{0.0, 1.0, 0.0}},
            {{0.0, 0.0, 1.0}}}};
        return NearMatrix(m, identity, 1e-12);
    }

    Matrix3 Transpose(const Matrix3& m)
    {
        Matrix3 result{};
        for (std::size_t i = 0; i < 3; ++i)
        {
            for (std::size_t j = 0; j < 3; ++j)
            {
                result[i][j] = m[j][i];
            }
        }
        return result;
    }

    std::array<double, 3> MultiplyVector(const Matrix3& m, double x, double y, double z)
    {
        return std::array<double, 3>{
            m[0][0] * x + m[0][1] * y + m[0][2] * z,
            m[1][0] * x + m[1][1] * y + m[1][2] * z,
            m[2][0] * x + m[2][1] * y + m[2][2] * z};
    }

    bool NearVec3(const std::array<double, 3>& actual, double x, double y, double z, double tolerance)
    {
        return Near(actual[0], x, tolerance)
            && Near(actual[1], y, tolerance)
            && Near(actual[2], z, tolerance);
    }

    Matrix3 MakeEngineRowsAtAngle(double angleRadians)
    {
        return Transpose(MakeAxisAngleRotation(Vector3{-0.09F, 0.35F, 1.0F}, angleRadians));
    }

    Matrix3 MakeEngineRowsForDays(double gameDays, double engineRotateDays)
    {
        return MakeEngineRowsAtAngle(kTwoPi * gameDays / engineRotateDays);
    }

    void TestIdentityAtTimeZero(TestRunner& t)
    {
        t.Check(IsIdentity(ComputeSiderealSkyRotation(0.0)), "sidereal rotation at day 0 is identity");
        t.Check(IsIdentity(ComputeSiderealSkyRotation(0.0, 0.0)), "sidereal rotation at day 0 is identity at equator");
        t.Check(IsIdentity(ComputeSiderealSkyRotation(0.0, 90.0)), "sidereal rotation at day 0 is identity at pole");
        t.Check(IsIdentity(MakeAxisAngleRotation(Vector3{0.0F, 0.0F, 1.0F}, 0.0)), "axis-angle zero angle is identity");
        t.Check(IsIdentity(MakeAxisAngleRotation(Vector3{0.3F, -0.4F, 0.5F}, 0.0)), "axis-angle zero angle for arbitrary axis is identity");
    }

    void TestNegativeAngle(TestRunner& t)
    {
        const Matrix3 negZ = MakeAxisAngleRotation(Vector3{0.0F, 0.0F, 1.0F}, -kPi / 2.0);
        const auto xMapped = MultiplyVector(negZ, 1.0, 0.0, 0.0);
        t.Check(NearVec3(xMapped, 0.0, -1.0, 0.0, 1e-12), "Rz(-pi/2) maps +X to -Y");

        const Matrix3 posZ = MakeAxisAngleRotation(Vector3{0.0F, 0.0F, 2.0F}, kPi / 2.0);
        const auto xPosMapped = MultiplyVector(posZ, 1.0, 0.0, 0.0);
        t.Check(NearVec3(xPosMapped, 0.0, 1.0, 0.0, 1e-6), "unnormalized axis Rz(+pi/2) maps +X to +Y");
        t.Check(NearMatrix(negZ, Transpose(posZ), 1e-12), "Rz(-theta) equals transpose of Rz(theta)");

        const double quarterDay = 0.25 * kSiderealDayLength;
        const Matrix3 quarter = ComputeSiderealSkyRotation(quarterDay, 0.0);
        const Matrix3 expectedQuarter = MakeAxisAngleRotation(Vector3{0.0F, 1.0F, 0.0F}, -kPi / 2.0);
        t.Check(NearMatrix(quarter, expectedQuarter, 1e-12), "positive quarter sidereal day rotates by -pi/2 around equatorial pole");
        const auto zMapped = MultiplyVector(quarter, 0.0, 0.0, 1.0);
        t.Check(NearVec3(zMapped, -1.0, 0.0, 0.0, 1e-12), "negative angle maps +Z to -X at equator");

        const Matrix3 negativeDays = ComputeSiderealSkyRotation(-quarterDay, 0.0);
        t.Check(NearMatrix(negativeDays, Transpose(quarter), 1e-12), "negative daysPassed gives inverse rotation");
    }

    void TestSiderealDayRepeat(TestRunner& t)
    {
        const Matrix3 base = ComputeSiderealSkyRotation(0.37);
        const Matrix3 oneLater = ComputeSiderealSkyRotation(0.37 + kSiderealDayLength);
        const Matrix3 tenLater = ComputeSiderealSkyRotation(0.37 + 10.0 * kSiderealDayLength);
        const Matrix3 oneEarlier = ComputeSiderealSkyRotation(0.37 - kSiderealDayLength);
        t.Check(NearMatrix(base, oneLater, 1e-12), "rotation repeats after one sidereal day");
        t.Check(NearMatrix(base, tenLater, 1e-12), "rotation repeats after ten sidereal days");
        t.Check(NearMatrix(base, oneEarlier, 1e-12), "rotation repeats after negative one sidereal day");

        const Matrix3 negativeBase = ComputeSiderealSkyRotation(-12.345);
        const Matrix3 negativeRepeat = ComputeSiderealSkyRotation(-12.345 + 7.0 * kSiderealDayLength);
        t.Check(NearMatrix(negativeBase, negativeRepeat, 1e-11), "negative daysPassed repeats modulo sidereal period");
    }

    void TestPoleAndLatitude(TestRunner& t)
    {
        const double latRad = kDefaultLatitudeDegrees * kPi / 180.0;
        const double poleX = 0.0;
        const double poleY = std::cos(latRad);
        const double poleZ = std::sin(latRad);

        for (const double days : {0.013, 0.25, 0.75, 123.456})
        {
            const Matrix3 m = ComputeSiderealSkyRotation(days);
            const auto rotatedPole = MultiplyVector(m, poleX, poleY, poleZ);
            t.Check(NearVec3(rotatedPole, poleX, poleY, poleZ, 1e-12), "north celestial pole vector is fixed by rotation");

            const Matrix3 reference = MakeAxisAngleRotation(
                Vector3{0.0F, static_cast<float>(poleY), static_cast<float>(poleZ)},
                -kTwoPi * days / kSiderealDayLength);
            t.Check(NearMatrix(m, reference, 1e-6), "sidereal matrix matches axis-angle formula around default pole");
        }

        const Matrix3 northHorizonPole = MakeAxisAngleRotation(Vector3{0.0F, 1.0F, 0.0F}, -0.4);
        t.Check(NearMatrix(ComputeSiderealSkyRotation(0.4 * kSiderealDayLength / kTwoPi, 0.0), northHorizonPole, 1e-12),
            "latitude 0 places celestial pole along +Y");

        const Matrix3 zenithPole = MakeAxisAngleRotation(Vector3{0.0F, 0.0F, 1.0F}, -0.4);
        t.Check(NearMatrix(ComputeSiderealSkyRotation(0.4 * kSiderealDayLength / kTwoPi, 90.0), zenithPole, 1e-12),
            "latitude 90 places celestial pole along +Z");

        const Matrix3 general = MakeAxisAngleRotation(Vector3{1.0F, 2.0F, 3.0F}, 0.77);
        t.Check(!IsIdentity(general), "nonzero angle around general axis is not identity");
        Matrix3 identityCheck{};
        for (std::size_t i = 0; i < 3; ++i)
        {
            for (std::size_t j = 0; j < 3; ++j)
            {
                identityCheck[i][j] = general[i][0] * general[j][0]
                    + general[i][1] * general[j][1]
                    + general[i][2] * general[j][2];
            }
        }
        t.Check(IsIdentity(identityCheck), "general axis rotation rows are orthonormal");
        const double det = general[0][0] * (general[1][1] * general[2][2] - general[1][2] * general[2][1])
            - general[0][1] * (general[1][0] * general[2][2] - general[1][2] * general[2][0])
            + general[0][2] * (general[1][0] * general[2][1] - general[1][1] * general[2][0]);
        t.Check(Near(det, 1.0, 1e-12), "right-handed axis rotation has determinant +1");
    }

    void TestPreviousTimePositiveDelta(TestRunner& t)
    {
        const double currentDays = 50.4;
        const double elapsedDays = 0.0123;
        const Matrix3 currentRows = MakeEngineRowsForDays(currentDays, kDefaultEngineRotateDays);
        const Matrix3 previousRows = MakeEngineRowsForDays(currentDays - elapsedDays, kDefaultEngineRotateDays);

        const double estimated = EstimatePreviousGameDays(currentDays, currentRows, previousRows);
        t.Check(Near(estimated, currentDays - elapsedDays * 0.5, 1e-12), "positive elapsed engine days returns earlier calendar day at half the delta");
        t.Check(estimated < currentDays, "estimated previous game day precedes current game day");

        const double siderealDays = 0.997269566;
        const double estCustom = EstimatePreviousGameDays(
            currentDays,
            MakeEngineRowsForDays(currentDays, siderealDays),
            MakeEngineRowsForDays(currentDays - elapsedDays, siderealDays),
            siderealDays);
        t.Check(Near(estCustom, currentDays - elapsedDays * 0.5, 1e-12), "custom engineRotateDays scales elapsed calendar days correctly");

        const Matrix3 sameRows = MakeEngineRowsForDays(currentDays, kDefaultEngineRotateDays);
        t.Check(Near(EstimatePreviousGameDays(currentDays, sameRows, sameRows), currentDays, 1e-12),
            "identical current and previous rows give zero elapsed days");
    }

    void TestNegativeWrappedDelta(TestRunner& t)
    {
        const double currentDays = 200.75;
        const double negativeAngle = -0.6;
        const double angleCurr = 1.1;
        const Matrix3 currentRows = MakeEngineRowsAtAngle(angleCurr);
        const Matrix3 previousRows = MakeEngineRowsAtAngle(angleCurr - negativeAngle);

        const double expectedElapsed = negativeAngle * kDefaultEngineRotateDays / kTwoPi;
        const double estimated = EstimatePreviousGameDays(currentDays, currentRows, previousRows);
        t.Check(Near(estimated, currentDays - expectedElapsed * 0.5, 1e-12), "negative delta angle yields negative elapsed calendar days at half the delta");
        t.Check(estimated > currentDays, "negative elapsed days moves estimated previous time forward");

        const double wrapOffset = 0.05;
        const Matrix3 wrappedCurr = MakeEngineRowsAtAngle(kTwoPi - wrapOffset);
        const Matrix3 wrappedPrev = MakeEngineRowsAtAngle(0.0);
        const double wrappedElapsed = -wrapOffset * kDefaultEngineRotateDays / kTwoPi;
        const double estimatedWrapped = EstimatePreviousGameDays(currentDays, wrappedCurr, wrappedPrev);
        t.Check(Near(estimatedWrapped, currentDays - wrappedElapsed * 0.5, 1e-12),
            "relative angle near 2pi wraps naturally to small negative delta via atan2");
    }

    void TestInvalidInput(TestRunner& t)
    {
        const double nan = std::numeric_limits<double>::quiet_NaN();
        const double inf = std::numeric_limits<double>::infinity();

        t.Check(IsIdentity(ComputeSiderealSkyRotation(nan)), "NaN daysPassed returns identity");
        t.Check(IsIdentity(ComputeSiderealSkyRotation(inf)), "Inf daysPassed returns identity");
        t.Check(IsIdentity(ComputeSiderealSkyRotation(1.0, nan)), "NaN latitude returns identity");
        t.Check(IsIdentity(ComputeSiderealSkyRotation(1.0, inf)), "Inf latitude returns identity");
        t.Check(IsIdentity(MakeAxisAngleRotation(Vector3{0.0F, 0.0F, 0.0F}, 1.0)), "zero axis returns identity");
        t.Check(IsIdentity(MakeAxisAngleRotation(Vector3{static_cast<float>(nan), 0.0F, 1.0F}, 1.0)), "NaN axis returns identity");
        t.Check(IsIdentity(MakeAxisAngleRotation(Vector3{0.0F, 0.0F, 1.0F}, inf)), "nonfinite angle returns identity");

        const Matrix3 identityRows{{
            {{1.0, 0.0, 0.0}},
            {{0.0, 1.0, 0.0}},
            {{0.0, 0.0, 1.0}}}};
        const double currentDays = 42.5;
        t.Check(EstimatePreviousGameDays(currentDays, identityRows, identityRows, 0.0) == currentDays,
            "zero engineRotateDays returns currentGameDays");
        t.Check(EstimatePreviousGameDays(currentDays, identityRows, identityRows, -1.0) == currentDays,
            "negative engineRotateDays returns currentGameDays");
        t.Check(EstimatePreviousGameDays(currentDays, identityRows, identityRows, nan) == currentDays,
            "NaN engineRotateDays returns currentGameDays");
        t.Check(EstimatePreviousGameDays(currentDays, identityRows, identityRows, inf) == currentDays,
            "Inf engineRotateDays returns currentGameDays");

        Matrix3 badCurrent = identityRows;
        badCurrent[1][2] = nan;
        t.Check(EstimatePreviousGameDays(currentDays, badCurrent, identityRows) == currentDays,
            "NaN current matrix entry returns currentGameDays");

        Matrix3 badPrevious = identityRows;
        badPrevious[2][0] = inf;
        t.Check(EstimatePreviousGameDays(currentDays, identityRows, badPrevious) == currentDays,
            "Inf previous matrix entry returns currentGameDays");

        t.Check(std::isnan(EstimatePreviousGameDays(nan, identityRows, identityRows)),
            "NaN currentGameDays returns currentGameDays unchanged");
    }

    void TestCalendarDays(TestRunner& t)
    {
        t.Check(Near(ComputeGameDaysFromCalendar(287, 10, 23, 0.0), 0.0, 0.0), "game epoch is day zero");
        t.Check(Near(ComputeGameDaysFromCalendar(287, 10, 23, 2.1119701862335205), 0.087998757759730026, 1e-12),
            "calendar hour contributes fractional day");
        t.Check(Near(ComputeGameDaysFromCalendar(287, 10, 30, 0.0), 7.0, 0.0), "console day 30 advances seven days");
        t.Check(Near(ComputeGameDaysFromCalendar(288, 5, 9, 2.588913917541504), 199.1078714132309, 1e-12),
            "Gregorian calendar matches the validated May 9 reference in leap year 288");
        t.Check(Near(ComputeGameDaysFromCalendar(288, 1, 1, 0.0), 70.0, 0.0), "year transition counts elapsed days to Jan 1");
        t.Check(Near(ComputeGameDaysFromCalendar(288, 2, 28, 0.0), 128.0, 0.0), "leap-year Feb 28 is day 128");
        t.Check(Near(ComputeGameDaysFromCalendar(288, 2, 29, 0.0), 129.0, 0.0), "leap-year Feb 29 is day 129");
        t.Check(Near(ComputeGameDaysFromCalendar(288, 3, 1, 0.0), 130.0, 0.0), "leap-year Mar 1 follows Feb 29 on day 130");
        t.Check(std::isnan(ComputeGameDaysFromCalendar(287, 0, 1, 0.0)), "invalid month rejected");
        t.Check(std::isnan(ComputeGameDaysFromCalendar(287, 1, 0, 0.0)), "invalid day rejected");
        t.Check(std::isnan(ComputeGameDaysFromCalendar(287, 1, 1, std::numeric_limits<double>::quiet_NaN())), "invalid hour rejected");
    }
}

int main(int argc, char** argv)
{
    if (argc > 1 && std::string_view(argv[1]) == "--verify-failure-exit")
    {
        TestRunner runner;
        runner.Check(false, "intentional failure-path verification");
        std::cerr << "SiderealSkyTests: FAIL (" << runner.Failures << " failures)\n";
        return 1;
    }

    TestRunner runner;
    runner.RunCase("IdentityAtTimeZero", TestIdentityAtTimeZero);
    runner.RunCase("NegativeAngle", TestNegativeAngle);
    runner.RunCase("SiderealDayRepeat", TestSiderealDayRepeat);
    runner.RunCase("PoleAndLatitude", TestPoleAndLatitude);
    runner.RunCase("PreviousTimePositiveDelta", TestPreviousTimePositiveDelta);
    runner.RunCase("NegativeWrappedDelta", TestNegativeWrappedDelta);
    runner.RunCase("InvalidInput", TestInvalidInput);
    runner.RunCase("CalendarDays", TestCalendarDays);

    if (runner.Failures != 0)
    {
        std::cerr << "SiderealSkyTests: FAIL (" << runner.Failures << " of " << runner.Checks << " checks failed)\n";
        return 1;
    }

    std::cout << "SiderealSkyTests: PASS (" << runner.CasesPassed << " cases, " << runner.Checks << " checks, 0 failures)\n";
    return 0;
}
