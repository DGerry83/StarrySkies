#include "Infrastructure/Diagnostics/AlignmentCapture.h"

#include <nlohmann/json.hpp>

#include <iostream>
#include <string>

namespace
{
    using namespace StarrySkies;

    class TestWriter final : public IAtomicFileWriter
    {
    public:
        Result<SaveReceipt> WriteAtomic(
            const std::filesystem::path& path,
            std::span<const std::byte> bytes,
            bool) override
        {
            OutputPath = path;
            Text.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
            if (Fail)
            {
                Error error{};
                error.Code = ErrorCode::WriteFailed;
                error.Message = "Injected write failure";
                return Result<SaveReceipt>::Failure(error);
            }
            return Result<SaveReceipt>::Success(SaveReceipt{ path, bytes.size(), true });
        }

        std::filesystem::path OutputPath;
        std::string Text;
        bool Fail = false;
    };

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

    EngineFrame MakeFrame()
    {
        EngineFrame frame{};
        frame.Sequence = 1234;
        frame.Targets.Width = 1920;
        frame.Targets.Height = 1080;
        frame.Viewport.Width = 1920.0F;
        frame.Viewport.Height = 1080.0F;
        frame.Viewport.MaxDepth = 1.0F;
        frame.CameraForward = Vector3{ 0.0F, 1.0F, 0.0F };
        frame.CameraRight = Vector3{ 1.0F, 0.0F, 0.0F };
        frame.CameraUp = Vector3{ 0.0F, 0.0F, 1.0F };
        frame.CameraProjection.Values = {
            1.0F, 0.0F, 0.0F, 0.0F,
            0.0F, 1.0F, 0.0F, 0.0F,
            0.0F, 0.0F, 1.0F, 1.0F,
            0.0F, 0.0F, 0.0F, 1.0F
        };
        frame.CurrentViewProjection = frame.CameraProjection;
        frame.PreviousViewProjection = frame.CameraProjection;
        frame.CurrentSkyTransform.RotationRows = {
            std::array<float, 4>{ 1.0F, 0.0F, 0.0F, 0.0F },
            std::array<float, 4>{ 0.0F, 1.0F, 0.0F, 0.0F },
            std::array<float, 4>{ 0.0F, 0.0F, 1.0F, 0.0F }
        };
        frame.PreviousSkyTransform = frame.CurrentSkyTransform;
        return frame;
    }

    Catalog MakeCatalog()
    {
        Catalog catalog{};
        catalog.Metadata.DisplayName = "Test Sky";
        catalog.Metadata.HeroCount = 3;
        catalog.SourcePath = "RealSky.bin";
        catalog.Stars.push_back(StarRecord{
            SourceRecordId{ CatalogOrigin::Hyg, 42 }, Vector3{ 0.0F, 0.0F, 1.0F }, -1.0F, {}, 0.0F, 0.0F, 0, true });
        catalog.Stars.push_back(StarRecord{
            SourceRecordId{ CatalogOrigin::Hyg, 43 }, Vector3{ 1.0F, 0.0F, 0.0F }, 1.0F, {}, 0.0F, 0.0F, 0, true });
        catalog.Stars.push_back(StarRecord{
            SourceRecordId{ CatalogOrigin::Hyg, 44 }, Vector3{ 0.0F, 0.0F, -1.0F }, -2.0F, {}, 0.0F, 0.0F, 0, true });
        return catalog;
    }

    AlignmentRuntimeContext MakeContext()
    {
        return AlignmentRuntimeContext{ 2287, 10, 23, 21.5F, 100.25F, Vector3{ 10.0F, 20.0F, 30.0F } };
    }

    void TestDocumentContents()
    {
        TestWriter writer;
        const auto path = std::filesystem::path("alignment-reference.json");
        const auto result = WriteAlignmentCapture(MakeFrame(), MakeCatalog(), MakeContext(), path, writer);
        Expect(result.HasValue() && result.Value() == path, "capture returns output path");
        const auto document = nlohmann::json::parse(writer.Text);
        Expect(document.at("schemaVersion") == 1, "schema version written");
        Expect(document.at("frameSequence") == 1234, "frame sequence written");
        Expect(document.at("gameTime").at("year") == 2287
            && document.at("gameTime").at("month") == 10
            && document.at("gameTime").at("day") == 23
            && std::fabs(document.at("gameTime").at("hour").get<float>() - 21.5F) < 1e-5F,
            "game timestamp written");
        Expect(document.at("stellariumReference").at("latitude") == 42.34553
            && document.at("stellariumReference").at("longitude") == -71.09817,
            "Fenway reference location written");
        Expect(std::fabs(document.at("camera").at("verticalFovDegrees").get<double>() - 90.0) < 1e-6
            && std::fabs(document.at("camera").at("horizontalFovDegrees").get<double>() - 90.0) < 1e-6,
            "projection converted to 90 degree FOV");
        Expect(document.at("camera").at("forward").size() == 3
            && document.at("camera").at("currentViewProjection").size() == 4
            && document.at("sky").at("current").at("rotationRows").size() == 3,
            "camera basis, matrix, and sky rows written");
        Expect(document.at("stars").size() == 1, "only on-screen hero star is exported");
        const auto& star = document.at("stars")[0];
        Expect(star.at("sourceId") == 42, "source star identity written");
        Expect(std::fabs(star.at("pixel")[0].get<float>() - 960.0F) < 1e-4F
            && std::fabs(star.at("pixel")[1].get<float>() - 540.0F) < 1e-4F,
            "projected pixel coordinates match shader math");
        Expect(star.at("catalogDirection") == nlohmann::json::array({ 0.0F, 0.0F, 1.0F }),
            "catalog direction preserved");
    }

    void TestWriterFailure()
    {
        TestWriter writer;
        writer.Fail = true;
        const auto result = WriteAlignmentCapture(
            MakeFrame(), MakeCatalog(), MakeContext(), "alignment-reference.json", writer);
        Expect(result.HasError() && result.Error().Code == ErrorCode::WriteFailed,
            "writer failure propagates without a success path");
    }
}

int main()
{
    TestDocumentContents();
    TestWriterFailure();
    std::cout << "AlignmentCapture checks=" << g_checks << " failures=" << g_failures << '\n';
    return g_failures == 0 ? 0 : 1;
}
