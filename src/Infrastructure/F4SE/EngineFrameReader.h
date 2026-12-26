#pragma once

#include "Core/Catalog/MathTypes.h"
#include "Infrastructure/F4SE/StarRenderHook.h"

#include <array>
#include <cstddef>
#include <cstdint>

struct ID3D11RenderTargetView;
struct ID3D11DepthStencilView;

namespace RE::BSGraphics
{
    class RendererData;
    class RendererShadowState;
    class RenderTargetManager;
}

namespace StarrySkies
{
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
        ID3D11RenderTargetView* SceneColorRtv = nullptr;
        ID3D11RenderTargetView* MotionRtv = nullptr;
        ID3D11DepthStencilView* DepthDsv = nullptr;
        std::uint32_t Width = 0;
        std::uint32_t Height = 0;
        bool HasSceneColor = false;
        bool HasMotion = false;
        bool HasDepth = false;

        bool operator==(const RenderTargetSnapshot&) const noexcept = default;
    };

    struct EngineFrame
    {
        std::uint64_t Sequence = 0;
        SkyTransformSnapshot CurrentSkyTransform{};
        SkyTransformSnapshot PreviousSkyTransform{};
        Mat4 CameraProjection{};
        ViewportSnapshot Viewport{};
        RenderTargetSnapshot Targets{};
        bool HasTransforms = false;
        bool HasProjection = false;
        bool HasViewport = false;
        bool IsValid = false;

        bool operator==(const EngineFrame&) const noexcept = default;
    };

    class EngineFrameReader final
    {
    public:
        static constexpr std::size_t WorldTransformOffset = 0x70;
        static constexpr std::size_t PreviousWorldTransformOffset = 0xC0;
        static constexpr std::uint32_t SceneColorLogicalId = 1;
        static constexpr std::uint32_t MotionLogicalId = 32;
        static constexpr std::uint32_t DepthLogicalId = 1;
        static constexpr std::size_t InvalidSlotIndex = static_cast<std::size_t>(-1);

        [[nodiscard]] static EngineFrame Read(const StarRenderPassContext& context) noexcept;

        [[nodiscard]] static EngineFrame Read(
            const StarRenderPassContext& context,
            const RE::BSGraphics::RendererData* rendererData,
            const RE::BSGraphics::RenderTargetManager* renderTargetManager,
            const RE::BSGraphics::RendererShadowState* shadowState) noexcept;

        [[nodiscard]] static std::size_t ResolveTargetSlotIndex(
            const std::uint32_t* slotIds,
            std::size_t slotCount,
            std::uint32_t logicalId,
            std::size_t targetCount) noexcept;
    };
}
