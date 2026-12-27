#include "AlignmentCapture.h"

#include "Core/Catalog/CatalogRotation.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>
#include <vector>

namespace
{
    using nlohmann::json;
    using StarrySkies::Vector3;

    json VectorJson(const Vector3& value)
    {
        return json::array({ value.X, value.Y, value.Z });
    }

    json MatrixJson(const StarrySkies::Mat4& matrix)
    {
        json rows = json::array();
        for (std::size_t row = 0; row < 4; ++row)
        {
            rows.push_back(json::array({
                matrix.Values[row * 4], matrix.Values[row * 4 + 1],
                matrix.Values[row * 4 + 2], matrix.Values[row * 4 + 3] }));
        }
        return rows;
    }

    json SkyJson(const StarrySkies::SkyTransformSnapshot& sky)
    {
        return {
            { "rotationRows", sky.RotationRows },
            { "translation", sky.Translation },
            { "scale", sky.Scale }
        };
    }

    Vector3 RotateBySkyRows(const Vector3& direction, const StarrySkies::SkyTransformSnapshot& sky)
    {
        const auto& rows = sky.RotationRows;
        return {
            direction.X * rows[0][0] + direction.Y * rows[1][0] + direction.Z * rows[2][0],
            direction.X * rows[0][1] + direction.Y * rows[1][1] + direction.Z * rows[2][1],
            direction.X * rows[0][2] + direction.Y * rows[1][2] + direction.Z * rows[2][2]
        };
    }

    std::array<float, 4> ClipFromDirection(
        const Vector3& direction,
        const StarrySkies::Mat4& viewProjection)
    {
        const auto& m = viewProjection.Values;
        return {
            direction.X * m[0] + direction.Y * m[4] + direction.Z * m[8],
            direction.X * m[1] + direction.Y * m[5] + direction.Z * m[9],
            direction.X * m[2] + direction.Y * m[6] + direction.Z * m[10],
            direction.X * m[3] + direction.Y * m[7] + direction.Z * m[11]
        };
    }

    double Degrees(double radians)
    {
        return radians * 180.0 / std::numbers::pi_v<double>;
    }
}

namespace StarrySkies
{
    Result<std::filesystem::path> WriteAlignmentCapture(
        const EngineFrame& frame,
        const Catalog& catalog,
        const AlignmentRuntimeContext& context,
        const std::filesystem::path& outputPath,
        IAtomicFileWriter& writer)
    {
        Vector3 forward = frame.CameraForward;
        const float forwardLength = forward.Length();
        if (forwardLength > 0.0F)
        {
            forward = forward / forwardLength;
        }
        const double yaw = Degrees(std::atan2(forward.X, forward.Y));
        const double pitch = Degrees(std::asin(std::clamp(forward.Z, -1.0F, 1.0F)));
        const double roll = Degrees(std::atan2(frame.CameraRight.Z, frame.CameraUp.Z));

        json document{
            { "schemaVersion", 1 },
            { "captureType", "StarrySkiesAlignmentReference" },
            { "frameSequence", frame.Sequence },
            { "gameTime", {
                { "year", context.GameYear },
                { "month", context.GameMonth },
                { "day", context.GameDay },
                { "hour", context.GameHour },
                { "daysPassed", context.GameDaysPassed }
            } },
            { "playerPosition", VectorJson(context.PlayerPosition) },
            { "stellariumReference", {
                { "name", "Fenway Gate D" },
                { "latitude", 42.34553 },
                { "longitude", -71.09817 },
                { "altitudeMeters", 20.0 }
            } },
            { "camera", {
                { "forward", VectorJson(frame.CameraForward) },
                { "right", VectorJson(frame.CameraRight) },
                { "up", VectorJson(frame.CameraUp) },
                { "yawDegrees", yaw },
                { "pitchDegrees", pitch },
                { "rollDegrees", roll },
                { "projection", MatrixJson(frame.CameraProjection) },
                { "currentViewProjection", MatrixJson(frame.CurrentViewProjection) },
                { "previousViewProjection", MatrixJson(frame.PreviousViewProjection) },
                { "viewport", {
                    { "topLeftX", frame.Viewport.TopLeftX },
                    { "topLeftY", frame.Viewport.TopLeftY },
                    { "width", frame.Viewport.Width },
                    { "height", frame.Viewport.Height },
                    { "minDepth", frame.Viewport.MinDepth },
                    { "maxDepth", frame.Viewport.MaxDepth }
                } }
            } },
            { "sky", {
                { "current", SkyJson(frame.CurrentSkyTransform) },
                { "previous", SkyJson(frame.PreviousSkyTransform) }
            } },
            { "catalog", {
                { "displayName", catalog.Metadata.DisplayName },
                { "sourcePath", catalog.SourcePath.string() },
                { "rotation", {
                    { "x", catalog.Metadata.Rotation.X },
                    { "y", catalog.Metadata.Rotation.Y },
                    { "z", catalog.Metadata.Rotation.Z }
                } },
                { "starCount", catalog.Stars.size() }
            } }
        };

        const float verticalScale = frame.CameraProjection.Values[5];
        const float horizontalScale = frame.CameraProjection.Values[0];
        if (std::isfinite(verticalScale) && verticalScale != 0.0F)
        {
            document["camera"]["verticalFovDegrees"] = 2.0 * Degrees(std::atan(1.0 / std::fabs(verticalScale)));
        }
        if (std::isfinite(horizontalScale) && horizontalScale != 0.0F)
        {
            document["camera"]["horizontalFovDegrees"] = 2.0 * Degrees(std::atan(1.0 / std::fabs(horizontalScale)));
        }

        std::vector<const StarRecord*> candidates;
        candidates.reserve(catalog.Metadata.HeroCount);
        for (const auto& star : catalog.Stars)
        {
            if (star.Hero)
            {
                candidates.push_back(&star);
            }
        }
        std::ranges::sort(candidates, [](const StarRecord* left, const StarRecord* right)
        {
            return left->ApparentMagnitude < right->ApparentMagnitude;
        });

        json stars = json::array();
        for (const StarRecord* star : candidates)
        {
            if (stars.size() >= 32)
            {
                break;
            }
            const Vector3 rotated = RotateCatalogDirection(star->Direction, catalog.Metadata.Rotation);
            const Vector3 skyDirection = RotateBySkyRows(rotated, frame.CurrentSkyTransform);
            const auto clip = ClipFromDirection(skyDirection, frame.CurrentViewProjection);
            if (clip[3] <= 0.0F)
            {
                continue;
            }
            const float ndcX = clip[0] / clip[3];
            const float ndcY = clip[1] / clip[3];
            const float pixelX = (ndcX * 0.5F + 0.5F) * frame.Targets.Width;
            const float pixelY = (0.5F - ndcY * 0.5F) * frame.Targets.Height;
            if (pixelX < 0.0F || pixelX > frame.Targets.Width
                || pixelY < 0.0F || pixelY > frame.Targets.Height)
            {
                continue;
            }
            stars.push_back({
                { "origin", static_cast<std::uint32_t>(star->Id.Origin) },
                { "sourceId", star->Id.Value },
                { "apparentMagnitude", star->ApparentMagnitude },
                { "catalogDirection", VectorJson(star->Direction) },
                { "rotatedDirection", VectorJson(rotated) },
                { "skyDirection", VectorJson(skyDirection) },
                { "clip", clip },
                { "ndc", { ndcX, ndcY } },
                { "pixel", { pixelX, pixelY } }
            });
        }
        document["stars"] = std::move(stars);

        const std::string text = document.dump(2);
        const auto receipt = writer.WriteAtomic(
            outputPath,
            std::span<const std::byte>(reinterpret_cast<const std::byte*>(text.data()), text.size()),
            true);
        if (receipt.HasError())
        {
            return Result<std::filesystem::path>::Failure(receipt.Error());
        }
        return Result<std::filesystem::path>::Success(outputPath);
    }
}
