#pragma once

#include "Application/Rendering/RenderFrame.h"

#include <cstddef>
#include <cstdint>

namespace RE::BSGraphics
{
    class RendererData;
    class RendererShadowState;
    class RenderTargetManager;
}

namespace StarrySkies
{
    class EngineFrameReader final
    {
    public:
        static constexpr std::size_t WorldTransformOffset = 0x70;
        static constexpr std::size_t PreviousWorldTransformOffset = 0xC0;
        static constexpr std::size_t PropertyColorFadeOffset = 0x70;
        static constexpr std::uint32_t SceneColorLogicalId = 1;
        static constexpr std::uint32_t MotionLogicalId = 32;
        static constexpr std::uint32_t DepthLogicalId = 1;
        static constexpr std::size_t InvalidSlotIndex = static_cast<std::size_t>(-1);

        [[nodiscard]] static EngineFrame Read(const StarRenderPassContext& context) noexcept;

        [[nodiscard]] static EngineFrame Read(
            const StarRenderPassContext& context,
            const RE::BSGraphics::RendererData* rendererData,
            const RE::BSGraphics::RenderTargetManager* renderTargetManager,
            const RE::BSGraphics::RendererShadowState* shadowState,
            bool aeTargetMap = false) noexcept;

        [[nodiscard]] static std::size_t ResolveTargetSlotIndex(
            const std::uint32_t* slotIds,
            std::size_t slotCount,
            std::uint32_t logicalId,
            std::size_t targetCount) noexcept;

        [[nodiscard]] static RenderTargetSnapshot ResolveTargets(
            const RE::BSGraphics::RendererData* rendererData,
            const RE::BSGraphics::RenderTargetManager* renderTargetManager,
            bool aeTargetMap = false) noexcept;
    };
}
