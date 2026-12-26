#include "../../src/Core/Catalog/MathTypes.h"
#include "../../src/Core/Rendering/MotionVectorProjection.h"
#include "../../src/Core/Rendering/RenderSettings.h"
#include "../../src/Core/Rendering/StarProjection.h"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <string>

namespace
{
    using namespace StarrySkies;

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
        return std::isfinite(actual) && std::fabs(actual - expected) <= tolerance;
    }

    CameraBasis MakeIdentityBasis(float fovY = 1.0F)
    {
        return CameraBasis{Vector3{1.0F, 0.0F, 0.0F}, Vector3{0.0F, 1.0F, 0.0F}, Vector3{0.0F, 0.0F, 1.0F}, fovY};
    }

    bool IsInvisible(const ProjectionResult& result)
    {
        return !result.IsVisible;
    }

    bool IsZeroInvalid(const MotionVectorResult& result)
    {
        return !result.IsValid && result.X == 0.0F && result.Y == 0.0F
            && result.Z == 0.0F && result.W == 0.0F;
    }

    void TestCenterProjection(TestRunner& t)
    {
        const CameraBasis basis = MakeIdentityBasis(1.0F);
        const ProjectionTarget target{1000, 500};
        const ProjectionResult r = ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, basis, target, StarSizeMode::Legacy, 1.0F, 0.5F);
        t.Check(r.IsVisible, "center star visible");
        t.Check(Near(r.CenterX, 500.0F, 1e-4F) && Near(r.CenterY, 250.0F, 1e-4F), "center pixel coords exact midpoint");
        t.Check(Near(r.SigmaPixels, 0.5F, 1e-6F), "center legacy sigma 0.5 px");
        t.Check(Near(r.HalfExtentPixels, 3.5F * 0.5F, 1e-6F), "half extent is 3.5 sigma");
        t.Check(Near(r.ViewZ, 1.0F, 1e-6F), "center viewZ recorded");

        const ProjectionResult offAxis = ProjectStar(Vector3{0.2F, 0.1F, 1.0F}, basis, target, StarSizeMode::Legacy, 1.0F, 2.0F);
        const float tanHalf = std::tan(1.0F * 0.5F);
        const float aspect = 1000.0F / 500.0F;
        const float ndcX = 0.2F / (tanHalf * aspect);
        const float ndcY = 0.1F / tanHalf;
        const float expectedX = (ndcX * 0.5F + 0.5F) * 1000.0F;
        const float expectedY = (0.5F - ndcY * 0.5F) * 500.0F;
        t.Check(offAxis.IsVisible, "off-axis star visible");
        t.Check(Near(offAxis.CenterX, expectedX, 1e-3F) && Near(offAxis.CenterY, expectedY, 1e-3F), "off-axis top-left pixel formula");
        t.Check(offAxis.CenterX > 500.0F && offAxis.CenterY < 250.0F, "positive viewX right, positive viewY upward (smaller pixel Y)");
        t.Check(Near(offAxis.SigmaPixels, 2.0F, 1e-6F) && Near(offAxis.HalfExtentPixels, 7.0F, 1e-6F), "off-axis legacy sigma and 3.5 sigma half extent");
    }

    void TestBehindCameraRejection(TestRunner& t)
    {
        const CameraBasis basis = MakeIdentityBasis(1.0F);
        const ProjectionTarget target{1920, 1080};
        t.Check(IsInvisible(ProjectStar(Vector3{0.0F, 0.0F, 0.001F}, basis, target, StarSizeMode::Legacy, 1.0F, 0.5F)), "viewZ == 0.001 rejected");
        t.Check(IsInvisible(ProjectStar(Vector3{0.0F, 0.0F, 0.0005F}, basis, target, StarSizeMode::Legacy, 1.0F, 0.5F)), "viewZ < 0.001 rejected");
        t.Check(IsInvisible(ProjectStar(Vector3{0.2F, 0.0F, -1.0F}, basis, target, StarSizeMode::Legacy, 1.0F, 0.5F)), "negative viewZ rejected");

        const float justAbove = std::nextafter(0.001F, 1.0F);
        t.Check(ProjectStar(Vector3{0.0F, 0.0F, justAbove}, basis, target, StarSizeMode::Legacy, 1.0F, 0.5F).IsVisible, "viewZ just above 0.001 accepted");

        const float nan = std::numeric_limits<float>::quiet_NaN();
        const float inf = std::numeric_limits<float>::infinity();
        t.Check(IsInvisible(ProjectStar(Vector3{nan, 0.0F, 1.0F}, basis, target, StarSizeMode::Legacy, 1.0F, 0.5F)), "NaN direction rejected");
        t.Check(IsInvisible(ProjectStar(Vector3{0.0F, inf, 1.0F}, basis, target, StarSizeMode::Legacy, 1.0F, 0.5F)), "Inf direction rejected");
    }

    void TestAngularSigma(TestRunner& t)
    {
        const CameraBasis basis = MakeIdentityBasis(0.5F);
        const ProjectionTarget target{1920, 1080};
        const float tanHalf = std::tan(0.5F * 0.5F);
        const float pi = 3.14159265F;

        const ProjectionResult r1 = ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, basis, target, StarSizeMode::Angular, 1.0F, 3.5F);
        const float expected1 = 1.0F * (pi / 10800.0F) * 1080.0F / (2.0F * tanHalf);
        t.Check(r1.IsVisible && expected1 > 0.5F && expected1 < 100.0F, "angular reference sigma is inside unclamped range");
        t.Check(Near(r1.SigmaPixels, expected1, 1e-5F), "angular sigma matches arcmin height FOV formula");
        t.Check(Near(r1.HalfExtentPixels, 3.5F * expected1, 1e-4F), "angular half extent = 3.5 sigma");

        const ProjectionResult r2 = ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, basis, target, StarSizeMode::Angular, 2.0F, 3.5F);
        const float expected2 = 2.0F * (pi / 10800.0F) * 1080.0F / (2.0F * tanHalf);
        t.Check(Near(r2.SigmaPixels, expected2, 1e-5F), "2 arcmin angular sigma formula");
        t.Check(Near(r2.SigmaPixels, 2.0F * r1.SigmaPixels, 1e-5F), "angular sigma linear in arcmin");

        const ProjectionTarget tinyTarget{32, 32};
        const ProjectionResult clampMin = ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, basis, tinyTarget, StarSizeMode::Angular, 1.0F, 3.5F);
        t.Check(clampMin.IsVisible && Near(clampMin.SigmaPixels, 0.5F, 1e-6F), "angular sigma clamped to min 0.5 px");
        t.Check(Near(clampMin.HalfExtentPixels, 1.75F, 1e-6F), "min-clamped sigma half extent 1.75 px");

        const ProjectionResult clampMax = ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, basis, target, StarSizeMode::Angular, 5000.0F, 3.5F);
        t.Check(clampMax.IsVisible && Near(clampMax.SigmaPixels, 100.0F, 1e-5F), "angular sigma clamped to max 100 px");
        t.Check(Near(clampMax.HalfExtentPixels, 350.0F, 1e-4F), "max-clamped sigma half extent 350 px");

        const float nan = std::numeric_limits<float>::quiet_NaN();
        const float inf = std::numeric_limits<float>::infinity();
        const ProjectionResult nanSigma = ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, basis, target, StarSizeMode::Angular, nan, 3.5F);
        const ProjectionResult infSigma = ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, basis, target, StarSizeMode::Angular, inf, 3.5F);
        t.Check(nanSigma.IsVisible && Near(nanSigma.SigmaPixels, 0.5F, 1e-6F), "NaN angular sigma falls back to 0.5 px");
        t.Check(infSigma.IsVisible && Near(infSigma.SigmaPixels, 0.5F, 1e-6F), "Inf angular sigma falls back to 0.5 px");
    }

    void TestLegacySigmaAndCulling(TestRunner& t)
    {
        const ProjectionTarget target{1000, 500};
        const ProjectionResult legacyA = ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, MakeIdentityBasis(0.3F), target, StarSizeMode::Legacy, 1.5F, 2.5F);
        const ProjectionResult legacyB = ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, MakeIdentityBasis(1.2F), ProjectionTarget{2000, 800}, StarSizeMode::Legacy, 1.5F, 2.5F);
        t.Check(legacyA.IsVisible && Near(legacyA.SigmaPixels, 2.5F, 1e-6F) && Near(legacyA.HalfExtentPixels, 8.75F, 1e-6F), "legacy sigma fixed 2.5 px");
        t.Check(Near(legacyB.SigmaPixels, 2.5F, 1e-6F), "legacy sigma independent of FOV and resolution");

        const CameraBasis basis = MakeIdentityBasis(1.0F);
        t.Check(Near(ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, basis, target, StarSizeMode::Legacy, 1.0F, 0.1F).SigmaPixels, 0.5F, 1e-6F), "legacy sigma clamp min 0.5");
        t.Check(Near(ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, basis, target, StarSizeMode::Legacy, 1.0F, 200.0F).SigmaPixels, 100.0F, 1e-6F), "legacy sigma clamp max 100");
        t.Check(Near(ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, basis, target, StarSizeMode::Legacy, 1.0F, std::numeric_limits<float>::quiet_NaN()).SigmaPixels, 0.5F, 1e-6F), "legacy NaN sigma fallback 0.5");

        // sigma = 1.0 -> halfExtent = 3.5 px margin around 1000x500 target.
        const float tanHalf = std::tan(0.5F);
        const float aspect = 1000.0F / 500.0F;
        auto directionForPixel = [&](float px, float py) {
            const float ndcX = (px / 1000.0F) * 2.0F - 1.0F;
            const float ndcY = (0.5F - py / 500.0F) * 2.0F;
            return Vector3{ndcX * tanHalf * aspect, ndcY * tanHalf, 1.0F};
        };
        t.Check(ProjectStar(directionForPixel(1003.0F, 250.0F), basis, target, StarSizeMode::Legacy, 1.0F, 1.0F).IsVisible, "inside right quad margin visible");
        t.Check(IsInvisible(ProjectStar(directionForPixel(1004.0F, 250.0F), basis, target, StarSizeMode::Legacy, 1.0F, 1.0F)), "outside right quad margin culled");
        t.Check(ProjectStar(directionForPixel(-3.0F, 250.0F), basis, target, StarSizeMode::Legacy, 1.0F, 1.0F).IsVisible, "inside left quad margin visible");
        t.Check(IsInvisible(ProjectStar(directionForPixel(-4.0F, 250.0F), basis, target, StarSizeMode::Legacy, 1.0F, 1.0F)), "outside left quad margin culled");
        t.Check(ProjectStar(directionForPixel(500.0F, 503.0F), basis, target, StarSizeMode::Legacy, 1.0F, 1.0F).IsVisible, "inside bottom quad margin visible");
        t.Check(IsInvisible(ProjectStar(directionForPixel(500.0F, 504.0F), basis, target, StarSizeMode::Legacy, 1.0F, 1.0F)), "outside bottom quad margin culled");

        t.Check(IsInvisible(ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, basis, ProjectionTarget{0, 500}, StarSizeMode::Legacy, 1.0F, 1.0F)), "zero width target invisible");
        t.Check(IsInvisible(ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, basis, ProjectionTarget{1000, 0}, StarSizeMode::Legacy, 1.0F, 1.0F)), "zero height target invisible");

        const float nan = std::numeric_limits<float>::quiet_NaN();
        const float inf = std::numeric_limits<float>::infinity();
        t.Check(IsInvisible(ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, MakeIdentityBasis(0.0F), target, StarSizeMode::Legacy, 1.0F, 1.0F)), "zero FOV invisible");
        t.Check(IsInvisible(ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, MakeIdentityBasis(-0.5F), target, StarSizeMode::Legacy, 1.0F, 1.0F)), "negative FOV invisible");
        t.Check(IsInvisible(ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, MakeIdentityBasis(nan), target, StarSizeMode::Legacy, 1.0F, 1.0F)), "NaN FOV invisible");
        t.Check(IsInvisible(ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, MakeIdentityBasis(inf), target, StarSizeMode::Legacy, 1.0F, 1.0F)), "Inf FOV invisible");

        CameraBasis badBasis = basis;
        badBasis.Right = Vector3{nan, 0.0F, 0.0F};
        t.Check(IsInvisible(ProjectStar(Vector3{0.0F, 0.0F, 1.0F}, badBasis, target, StarSizeMode::Legacy, 1.0F, 1.0F)), "non-finite basis rejected");
    }

    void TestMatrixTransform(TestRunner& t)
    {
        Mat4 identity{};
        identity[0] = 1.0F;
        identity[5] = 1.0F;
        identity[10] = 1.0F;
        identity[15] = 1.0F;
        const ClipPosition idOut = TransformPoint(Vector3{3.0F, -4.0F, 5.0F}, identity);
        t.Check(idOut == ClipPosition{3.0F, -4.0F, 5.0F, 1.0F}, "identity Mat4 TransformPoint exact");

        Mat4 affine{};
        affine[0] = 2.0F; affine[3] = 1.0F;
        affine[5] = 3.0F; affine[7] = 2.0F;
        affine[10] = 4.0F; affine[11] = 3.0F;
        affine[15] = 1.0F;
        const ClipPosition affOut = TransformPoint(Vector3{1.0F, 2.0F, 3.0F}, affine);
        t.Check(affOut == ClipPosition{3.0F, 8.0F, 15.0F, 1.0F}, "row-major affine TransformPoint exact");

        Mat4 prevProj{};
        prevProj[0] = 2.0F; prevProj[5] = 4.0F;
        prevProj[10] = 1.0F; prevProj[14] = 1.0F;
        Mat4 currProj = prevProj;
        currProj[3] = 0.8F;
        currProj[7] = 0.4F;

        const Vector3 worldOffset{1.0F, 0.5F, 4.0F};
        const ClipPosition currClip = TransformPoint(worldOffset, currProj);
        const ClipPosition prevClip = TransformPoint(worldOffset, prevProj);
        t.Check(Near(currClip.X, 2.8F, 1e-6F) && Near(currClip.W, 4.0F, 1e-6F), "current clip from projection matrix");
        t.Check(Near(prevClip.X, 2.0F, 1e-6F) && Near(prevClip.W, 4.0F, 1e-6F), "previous clip from projection matrix");

        const MotionVectorResult mv = ComputeMotionVector(currClip, prevClip);
        t.Check(mv.IsValid, "matrix-driven motion valid");
        t.Check(Near(mv.X, -0.1F, 1e-5F) && Near(mv.Y, 0.05F, 1e-5F), "matrix-driven current-minus-previous NDC motion");
        t.Check(mv.Z == 0.0F && mv.W == 1.0F, "motion ZW = (0,1)");
    }

    void TestZeroAndSignedMotion(TestRunner& t)
    {
        const MotionVectorResult zero = ComputeMotionVector(ClipPosition{1.5F, -2.25F, 3.0F, 4.0F}, ClipPosition{1.5F, -2.25F, 3.0F, 4.0F});
        t.Check(zero.IsValid && zero.X == 0.0F && zero.Y == 0.0F && zero.Z == 0.0F && zero.W == 1.0F, "zero motion returns valid (0,0,0,1)");

        const MotionVectorResult scaledSame = ComputeMotionVector(ClipPosition{4.0F, 2.0F, 0.0F, 2.0F}, ClipPosition{1.0F, 0.5F, 0.0F, 0.5F});
        t.Check(scaledSame.IsValid && scaledSame.X == 0.0F && scaledSame.Y == 0.0F, "division by W before subtracting (same NDC, different clip XY/W)");

        const MotionVectorResult persp = ComputeMotionVector(ClipPosition{4.0F, 0.0F, 0.0F, 2.0F}, ClipPosition{1.0F, 0.0F, 0.0F, 1.0F});
        t.Check(persp.IsValid && Near(persp.X, -0.5F, 1e-6F) && Near(persp.Y, 0.0F, 1e-6F), "W=2 current NDC=2 vs previous NDC=1 gives motionX -0.5");

        const MotionVectorResult mixed = ComputeMotionVector(ClipPosition{0.4F, -0.2F, 0.5F, 2.0F}, ClipPosition{-0.2F, 0.4F, 0.3F, 1.0F});
        t.Check(mixed.IsValid && Near(mixed.X, -0.2F, 1e-6F) && Near(mixed.Y, -0.25F, 1e-6F), "mixed NDC delta scaled by (-0.5,+0.5)");

        const MotionVectorResult rightNdc = ComputeMotionVector(ClipPosition{0.5F, 0.0F, 0.0F, 1.0F}, ClipPosition{0.0F, 0.0F, 0.0F, 1.0F});
        t.Check(rightNdc.IsValid && rightNdc.X < 0.0F && rightNdc.Y == 0.0F, "increasing current NDC X gives negative motion X");
        const MotionVectorResult leftNdc = ComputeMotionVector(ClipPosition{-0.5F, 0.0F, 0.0F, 1.0F}, ClipPosition{0.0F, 0.0F, 0.0F, 1.0F});
        t.Check(leftNdc.IsValid && leftNdc.X > 0.0F && leftNdc.Y == 0.0F, "decreasing current NDC X gives positive motion X");
        const MotionVectorResult upNdc = ComputeMotionVector(ClipPosition{0.0F, 0.5F, 0.0F, 1.0F}, ClipPosition{0.0F, 0.0F, 0.0F, 1.0F});
        t.Check(upNdc.IsValid && upNdc.X == 0.0F && upNdc.Y > 0.0F, "increasing current NDC Y gives positive motion Y");
        const MotionVectorResult downNdc = ComputeMotionVector(ClipPosition{0.0F, -0.5F, 0.0F, 1.0F}, ClipPosition{0.0F, 0.0F, 0.0F, 1.0F});
        t.Check(downNdc.IsValid && downNdc.X == 0.0F && downNdc.Y < 0.0F, "decreasing current NDC Y gives negative motion Y");
    }

    void TestInvalidMotionInputs(TestRunner& t)
    {
        const ClipPosition good{0.4F, 0.2F, 0.5F, 2.0F};
        t.Check(IsZeroInvalid(ComputeMotionVector(ClipPosition{0.4F, 0.2F, 0.5F, 0.0F}, good)), "current W == 0 invalid zero vector");
        t.Check(IsZeroInvalid(ComputeMotionVector(ClipPosition{0.4F, 0.2F, 0.5F, -1.0F}, good)), "current W < 0 invalid zero vector");
        t.Check(IsZeroInvalid(ComputeMotionVector(good, ClipPosition{0.4F, 0.2F, 0.5F, 0.0F})), "previous W == 0 invalid zero vector");
        t.Check(IsZeroInvalid(ComputeMotionVector(good, ClipPosition{0.4F, 0.2F, 0.5F, -0.25F})), "previous W < 0 invalid zero vector");

        const float nan = std::numeric_limits<float>::quiet_NaN();
        const float inf = std::numeric_limits<float>::infinity();
        t.Check(IsZeroInvalid(ComputeMotionVector(ClipPosition{nan, 0.0F, 0.0F, 1.0F}, good)), "current NaN X invalid");
        t.Check(IsZeroInvalid(ComputeMotionVector(ClipPosition{0.0F, nan, 0.0F, 1.0F}, good)), "current NaN Y invalid");
        t.Check(IsZeroInvalid(ComputeMotionVector(ClipPosition{0.0F, 0.0F, inf, 1.0F}, good)), "current Inf Z invalid");
        t.Check(IsZeroInvalid(ComputeMotionVector(good, ClipPosition{inf, 0.0F, 0.0F, 1.0F})), "previous Inf X invalid");
        t.Check(IsZeroInvalid(ComputeMotionVector(good, ClipPosition{0.0F, 0.0F, 0.0F, nan})), "previous NaN W invalid");
    }
}

int main()
{
    TestRunner runner;
    runner.RunCase("CenterProjection", TestCenterProjection);
    runner.RunCase("BehindCameraRejection", TestBehindCameraRejection);
    runner.RunCase("AngularSigma", TestAngularSigma);
    runner.RunCase("LegacySigmaAndCulling", TestLegacySigmaAndCulling);
    runner.RunCase("MatrixTransform", TestMatrixTransform);
    runner.RunCase("ZeroAndSignedMotion", TestZeroAndSignedMotion);
    runner.RunCase("InvalidMotionInputs", TestInvalidMotionInputs);

    std::cout << "Summary: checks=" << runner.Checks
        << " failures=" << runner.Failures
        << " casesPassed=" << runner.CasesPassed << "/7\n";
    if (runner.Failures == 0)
    {
        std::cout << "PASS: ProjectionTests\n";
        return 0;
    }
    return 1;
}
