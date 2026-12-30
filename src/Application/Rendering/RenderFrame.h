#pragma once

#include "Core/Catalog/MathTypes.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace StarrySkies
{
    struct StarRenderPassContext
    {
        const void* Pass = nullptr;
        const void* Shader = nullptr;
        const void* Property = nullptr;
        const void* Geometry = nullptr;
        std::uint32_t Technique = 0;
        std::uint32_t SkyObjectType = 0;
        std::uint64_t FrameSequence = 0;
        const void* PropertyVtable = nullptr;
        const void* ShaderVtable = nullptr;
        bool IsSkyShaderProperty = false;

        bool operator==(const StarRenderPassContext&) const noexcept = default;
    };

    struct SkyTransformSnapshot
    {
        std::array<std::array<float, 4>, 3> RotationRows{};
        std::array<float, 3> Translation{};
        float Scale = 1.0F;

        bool operator==(const SkyTransformSnapshot&) const noexcept = default;
    };

    struct ViewportSnapshot
    {
        float TopLeftX = 0.0F;
        float TopLeftY = 0.0F;
        float Width = 0.0F;
        float Height = 0.0F;
        float MinDepth = 0.0F;
        float MaxDepth = 0.0F;

        bool operator==(const ViewportSnapshot&) const noexcept = default;
    };

    struct RenderTargetSnapshot
    {
        const void* SceneColorRtv = nullptr;
        const void* MotionRtv = nullptr;
        const void* DepthDsv = nullptr;
        std::uint32_t Width = 0;
        std::uint32_t Height = 0;
        bool HasSceneColor = false;
        bool HasMotion = false;
        bool HasDepth = false;

        bool operator==(const RenderTargetSnapshot&) const noexcept = default;
    };

    struct CloudTransmittanceSnapshot
    {
        const void* Srv = nullptr;
        float UvScaleX = 1.0F;
        float UvScaleY = 1.0F;
        bool IsValid = false;

        bool operator==(const CloudTransmittanceSnapshot&) const noexcept = default;
    };

    struct EngineFrame
    {
        std::uint64_t Sequence = 0;
        SkyTransformSnapshot CurrentSkyTransform{};
        SkyTransformSnapshot PreviousSkyTransform{};
        Mat4 CameraProjection{};
        Mat4 CurrentViewProjection{};
        Mat4 PreviousViewProjection{};
        Vector3 CameraForward{};
        Vector3 CameraRight{};
        Vector3 CameraUp{};
        ViewportSnapshot Viewport{};
        RenderTargetSnapshot Targets{};
        CloudTransmittanceSnapshot CloudTransmittance{};
        std::array<float, 4> SkyColorFade{ 0.0F, 0.0F, 0.0F, 0.0F };
        bool HasTransforms = false;
        bool HasProjection = false;
        bool HasViewport = false;
        bool IsValid = false;

        bool operator==(const EngineFrame&) const noexcept = default;
    };
}
