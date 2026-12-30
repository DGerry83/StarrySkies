#pragma once

#include "Infrastructure/F4SE/PostUpscaleFramePolicy.h"

#include <cstdint>

namespace RE::BSGraphics
{
    class RendererData;
    class RenderTargetManager;
    class State;
}

namespace StarrySkies
{
    struct PostUpscaleLiveState
    {
        std::uint32_t EngineFrameId = 0;
        std::uint32_t OutputWidth = 0;
        std::uint32_t OutputHeight = 0;
        float DynamicWidthRatio = 1.0F;
        float DynamicHeightRatio = 1.0F;

        bool operator==(const PostUpscaleLiveState&) const noexcept = default;
    };

    enum class PostUpscaleRefreshStatus : std::uint8_t
    {
        Success = 0,
        UnsupportedRuntime,
        StaleFrame,
        InvalidTargets,
        InvalidResolution
    };

    struct PostUpscaleRefreshResult
    {
        PostUpscaleRefreshStatus Status = PostUpscaleRefreshStatus::InvalidResolution;
        EngineFrame Frame{};
        PostUpscaleLiveState Live{};
        PostUpscaleTargetAllocations Allocations{};
        PostUpscaleResolutionSelection Selection{};

        [[nodiscard]] constexpr bool Succeeded() const noexcept
        {
            return Status == PostUpscaleRefreshStatus::Success;
        }
    };

    class PostUpscaleFrameReader final
    {
    public:
        [[nodiscard]] static std::uint32_t ReadEngineFrameCount(
            const RE::BSGraphics::State* state) noexcept;
        [[nodiscard]] static std::uint32_t ReadCurrentEngineFrameCount() noexcept;
        [[nodiscard]] static PostUpscaleLiveState ReadLiveState(
            const RE::BSGraphics::State* state,
            const RE::BSGraphics::RenderTargetManager* renderTargetManager) noexcept;
        [[nodiscard]] static PostUpscaleLiveState ReadCurrentLiveState() noexcept;

        [[nodiscard]] static PostUpscaleTargetAllocations DescribeTargets(
            const RenderTargetSnapshot& targets) noexcept;

        [[nodiscard]] static PostUpscaleRefreshResult Refresh(
            const EngineFrame& pendingFrame,
            std::uint32_t expectedEngineFrameId,
            const PostUpscaleLiveState& live,
            const RenderTargetSnapshot& targets,
            const PostUpscaleTargetAllocations& allocations) noexcept;
        [[nodiscard]] static PostUpscaleRefreshResult Refresh(
            const EngineFrame& pendingFrame,
            std::uint32_t expectedEngineFrameId,
            const PostUpscaleLiveState& live,
            const RE::BSGraphics::RendererData* rendererData,
            const RE::BSGraphics::RenderTargetManager* renderTargetManager,
            bool aeTargetMap = false) noexcept;
        [[nodiscard]] static PostUpscaleRefreshResult Refresh(
            const EngineFrame& pendingFrame,
            std::uint32_t expectedEngineFrameId) noexcept;
    };
}
