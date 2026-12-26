#include "../../src/Core/Catalog/CatalogRotation.h"
#include "../../src/Core/Catalog/MathTypes.h"

#include <cmath>
#include <iostream>
#include <string>
#include <string_view>

namespace
{
    using namespace StarrySkies;

    static_assert(noexcept(RotateCatalogDirection(Vector3{}, EulerDegrees{})));

    constexpr float kAxisTolerance = 1e-6F;
    constexpr float kCombinedTolerance = 1e-5F;
    constexpr float k360IdentityTolerance = 1e-5F;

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

    bool Near(float actual, float expected, float tolerance)
    {
        return std::fabs(actual - expected) <= tolerance;
    }

    bool NearVector(const Vector3& actual, const Vector3& expected, float tolerance)
    {
        return Near(actual.X, expected.X, tolerance)
            && Near(actual.Y, expected.Y, tolerance)
            && Near(actual.Z, expected.Z, tolerance);
    }

    void TestIdentity(TestRunner& t)
    {
        const EulerDegrees identity{0.0F, 0.0F, 0.0F};
        const Vector3 vectors[] = {
            Vector3{1.0F, 0.0F, 0.0F},
            Vector3{0.0F, 1.0F, 0.0F},
            Vector3{0.0F, 0.0F, 1.0F},
            Vector3{-1.0F, 0.0F, 0.0F},
            Vector3{0.36F, -0.48F, 0.8F}};
        for (const Vector3& v : vectors)
        {
            const Vector3 result = RotateCatalogDirection(v, identity);
            t.Check(result == v, "identity rotation returns input unchanged");
        }
    }

    void TestAxisX90(TestRunner& t)
    {
        const EulerDegrees rotation{90.0F, 0.0F, 0.0F};
        t.Check(NearVector(RotateCatalogDirection(Vector3{0.0F, 1.0F, 0.0F}, rotation), Vector3{0.0F, 0.0F, 1.0F}, kAxisTolerance), "Rx(90) maps +Y to +Z");
        t.Check(NearVector(RotateCatalogDirection(Vector3{0.0F, 0.0F, 1.0F}, rotation), Vector3{0.0F, -1.0F, 0.0F}, kAxisTolerance), "Rx(90) maps +Z to -Y");
        t.Check(RotateCatalogDirection(Vector3{1.0F, 0.0F, 0.0F}, rotation) == Vector3{1.0F, 0.0F, 0.0F}, "Rx(90) leaves +X unchanged");
    }

    void TestAxisY90(TestRunner& t)
    {
        const EulerDegrees rotation{0.0F, 90.0F, 0.0F};
        t.Check(NearVector(RotateCatalogDirection(Vector3{1.0F, 0.0F, 0.0F}, rotation), Vector3{0.0F, 0.0F, -1.0F}, kAxisTolerance), "Ry(90) maps +X to -Z");
        t.Check(NearVector(RotateCatalogDirection(Vector3{0.0F, 0.0F, 1.0F}, rotation), Vector3{1.0F, 0.0F, 0.0F}, kAxisTolerance), "Ry(90) maps +Z to +X");
        t.Check(RotateCatalogDirection(Vector3{0.0F, 1.0F, 0.0F}, rotation) == Vector3{0.0F, 1.0F, 0.0F}, "Ry(90) leaves +Y unchanged");
    }

    void TestAxisZ90(TestRunner& t)
    {
        const EulerDegrees rotation{0.0F, 0.0F, 90.0F};
        t.Check(NearVector(RotateCatalogDirection(Vector3{1.0F, 0.0F, 0.0F}, rotation), Vector3{0.0F, 1.0F, 0.0F}, kAxisTolerance), "Rz(90) maps +X to +Y");
        t.Check(NearVector(RotateCatalogDirection(Vector3{0.0F, 1.0F, 0.0F}, rotation), Vector3{-1.0F, 0.0F, 0.0F}, kAxisTolerance), "Rz(90) maps +Y to -X");
        t.Check(RotateCatalogDirection(Vector3{0.0F, 0.0F, 1.0F}, rotation) == Vector3{0.0F, 0.0F, 1.0F}, "Rz(90) leaves +Z unchanged");
    }

    void TestCombinedRotation(TestRunner& t)
    {
        const Vector3 expected1{0.9937855427F, 0.0899026641F, 0.0656338798F};
        const Vector3 result1 = RotateCatalogDirection(Vector3{0.36F, -0.48F, 0.8F}, EulerDegrees{30.0F, 45.0F, 60.0F});
        t.Check(NearVector(result1, expected1, kCombinedTolerance), "combined (30,45,60) matches independent matrix product Rz*Ry*Rx");

        const Vector3 expected2{0.8644583398F, 0.0157073144F, -0.5024590123F};
        const Vector3 result2 = RotateCatalogDirection(Vector3{0.8F, 0.36F, -0.48F}, EulerDegrees{290.0F, 0.0F, 23.33F});
        t.Check(NearVector(result2, expected2, kCombinedTolerance), "RealSky rotation (290,0,23.33) matches independent matrix product");
    }

    void TestOperationOrder(TestRunner& t)
    {
        const Vector3 resultXY = RotateCatalogDirection(Vector3{1.0F, 0.0F, 0.0F}, EulerDegrees{90.0F, 90.0F, 0.0F});
        t.Check(NearVector(resultXY, Vector3{0.0F, 0.0F, -1.0F}, kAxisTolerance), "X-then-Y applies Rx before Ry (v' = Rz*Ry*Rx*v)");

        const Vector3 resultYZ = RotateCatalogDirection(Vector3{1.0F, 0.0F, 0.0F}, EulerDegrees{0.0F, 90.0F, 90.0F});
        t.Check(NearVector(resultYZ, Vector3{0.0F, 0.0F, -1.0F}, kAxisTolerance), "Y-then-Z applies Ry before Rz");
    }

    void TestZeroVector(TestRunner& t)
    {
        t.Check(RotateCatalogDirection(Vector3{0.0F, 0.0F, 0.0F}, EulerDegrees{123.0F, 45.0F, 67.0F}) == Vector3{0.0F, 0.0F, 0.0F}, "zero vector stays zero for (123,45,67)");
        t.Check(RotateCatalogDirection(Vector3{0.0F, 0.0F, 0.0F}, EulerDegrees{90.0F, 90.0F, 90.0F}) == Vector3{0.0F, 0.0F, 0.0F}, "zero vector stays zero for (90,90,90)");
        t.Check(RotateCatalogDirection(Vector3{0.0F, 0.0F, 0.0F}, EulerDegrees{360.0F, 360.0F, 360.0F}) == Vector3{0.0F, 0.0F, 0.0F}, "zero vector stays zero for (360,360,360)");
    }

    void Test360Behavior(TestRunner& t)
    {
        const Vector3 directions[] = {
            Vector3{1.0F, 0.0F, 0.0F},
            Vector3{0.0F, 1.0F, 0.0F},
            Vector3{0.0F, 0.0F, 1.0F},
            Vector3{0.36F, -0.48F, 0.8F}};
        for (const Vector3& v : directions)
        {
            t.Check(NearVector(RotateCatalogDirection(v, EulerDegrees{360.0F, 0.0F, 0.0F}), v, k360IdentityTolerance), "360 X rotation equals identity within 1e-5");
            t.Check(NearVector(RotateCatalogDirection(v, EulerDegrees{0.0F, 360.0F, 0.0F}), v, k360IdentityTolerance), "360 Y rotation equals identity within 1e-5");
            t.Check(NearVector(RotateCatalogDirection(v, EulerDegrees{0.0F, 0.0F, 360.0F}), v, k360IdentityTolerance), "360 Z rotation equals identity within 1e-5");
            t.Check(NearVector(RotateCatalogDirection(v, EulerDegrees{360.0F, 360.0F, 360.0F}), v, k360IdentityTolerance), "360 combined rotation equals identity within 1e-5");
            t.Check(NearVector(RotateCatalogDirection(v, EulerDegrees{360.0F, 360.0F, 360.0F}), RotateCatalogDirection(v, EulerDegrees{0.0F, 0.0F, 0.0F}), k360IdentityTolerance), "360 rotation equals 0-degree identity result within 1e-5");
        }
    }

    void TestLengthPreservationAndDeterminism(TestRunner& t)
    {
        const Vector3 input{0.36F, -0.48F, 0.8F};
        const EulerDegrees rotation{137.0F, 219.0F, 41.0F};
        const Vector3 first = RotateCatalogDirection(input, rotation);
        t.Check(Near(first.Length(), 1.0F, 1e-5F), "unit direction length preserved after rotation");
        for (int i = 0; i < 100; ++i)
        {
            t.Check(RotateCatalogDirection(input, rotation) == first, "repeated rotation calls are deterministic");
        }
    }
}

int main(int argc, char** argv)
{
    if (argc > 1 && std::string_view(argv[1]) == "--verify-failure-exit")
    {
        TestRunner runner;
        runner.Check(false, "intentional failure-path verification");
        std::cerr << "CatalogRotationTests: FAIL (" << runner.Failures << " failures)\n";
        return 1;
    }

    TestRunner runner;
    runner.RunCase("Identity", TestIdentity);
    runner.RunCase("AxisX90", TestAxisX90);
    runner.RunCase("AxisY90", TestAxisY90);
    runner.RunCase("AxisZ90", TestAxisZ90);
    runner.RunCase("CombinedRotation", TestCombinedRotation);
    runner.RunCase("OperationOrder", TestOperationOrder);
    runner.RunCase("ZeroVector", TestZeroVector);
    runner.RunCase("Behavior360", Test360Behavior);
    runner.RunCase("LengthPreservationAndDeterminism", TestLengthPreservationAndDeterminism);

    if (runner.Failures != 0)
    {
        std::cerr << "CatalogRotationTests: FAIL (" << runner.Failures << " of " << runner.Checks << " checks failed)\n";
        return 1;
    }

    std::cout << "CatalogRotationTests: PASS (" << runner.CasesPassed << " cases, " << runner.Checks << " checks, 0 failures)\n";
    return 0;
}
