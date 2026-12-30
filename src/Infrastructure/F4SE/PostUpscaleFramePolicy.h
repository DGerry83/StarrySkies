#pragma once

#include "Application/Rendering/RenderFrame.h"

#include <cstdint>

namespace StarrySkies
{
    enum class PendingPostUpscaleArmStatus : std::uint8_t
    {
        Armed = 0,
        AlreadyArmed,
        InvalidFrame,
        Shutdown
    };

    enum class PendingPostUpscaleConsumeStatus : std::uint8_t
    {
        Ready = 0,
        Empty,
        StaleFrame,
        WrongThread,
        Shutdown
    };

    struct PendingPostUpscaleFrame
    {
        EngineFrame Frame{};
        std::uint32_t EngineFrameId = 0;
        std::uint32_t ThreadId = 0;
        bool Armed = false;

        bool operator==(const PendingPostUpscaleFrame&) const noexcept = default;
    };

    struct PendingPostUpscaleConsumeResult
    {
        PendingPostUpscaleConsumeStatus Status = PendingPostUpscaleConsumeStatus::Empty;
        EngineFrame Frame{};
        std::uint32_t ExpectedEngineFrameId = 0;
        std::uint32_t ThreadId = 0;

        [[nodiscard]] constexpr bool HasFrame() const noexcept
        {
            return Status == PendingPostUpscaleConsumeStatus::Ready;
        }
    };

    class PostUpscalePendingFramePolicy final
    {
    public:
        [[nodiscard]] PendingPostUpscaleArmStatus Arm(
            const EngineFrame& frame,
            std::uint32_t engineFrameId,
            std::uint32_t threadId) noexcept;
        [[nodiscard]] PendingPostUpscaleConsumeResult Consume(
            std::uint32_t currentEngineFrameId,
            std::uint32_t currentThreadId) noexcept;
        void Clear() noexcept;
        void Shutdown() noexcept;

        [[nodiscard]] bool IsArmed() const noexcept;
        [[nodiscard]] bool IsShutdown() const noexcept;
        [[nodiscard]] std::uint32_t GetEngineFrameId() const noexcept;
        [[nodiscard]] std::uint32_t GetThreadId() const noexcept;

    private:
        PendingPostUpscaleFrame Pending_{};
        bool Shutdown_ = false;
    };

    enum class PostUpscaleResolutionMode : std::uint8_t
    {
        None = 0,
        OutputSize,
        RenderSizeFallback
    };

    enum class PostUpscaleResolutionStatus : std::uint8_t
    {
        Success = 0,
        InvalidCachedFrame,
        InvalidOutputExtent,
        InvalidRatio,
        InvalidTargets,
        ExtentMismatch
    };

    struct PostUpscaleTargetAllocation
    {
        std::uint32_t Width = 0;
        std::uint32_t Height = 0;
        std::uint32_t Format = 0;
        bool Valid = false;

        bool operator==(const PostUpscaleTargetAllocation&) const noexcept = default;
    };

    struct PostUpscaleTargetAllocations
    {
        PostUpscaleTargetAllocation SceneColor{};
        PostUpscaleTargetAllocation Motion{};
        PostUpscaleTargetAllocation Depth{};

        bool operator==(const PostUpscaleTargetAllocations&) const noexcept = default;
    };

    struct PostUpscaleResolutionInput
    {
        EngineFrame CachedFrame{};
        std::uint32_t OutputWidth = 0;
        std::uint32_t OutputHeight = 0;
        float DynamicWidthRatio = 1.0F;
        float DynamicHeightRatio = 1.0F;
        PostUpscaleTargetAllocations Allocations{};
    };

    struct PostUpscaleResolutionSelection
    {
        PostUpscaleResolutionMode Mode = PostUpscaleResolutionMode::None;
        PostUpscaleResolutionStatus Status = PostUpscaleResolutionStatus::InvalidCachedFrame;
        std::uint32_t Width = 0;
        std::uint32_t Height = 0;
        ViewportSnapshot Viewport{};

        [[nodiscard]] constexpr bool Succeeded() const noexcept
        {
            return Status == PostUpscaleResolutionStatus::Success
                && Mode != PostUpscaleResolutionMode::None;
        }
    };

    class PostUpscaleResolutionPolicy final
    {
    public:
        static constexpr std::uint32_t SceneColorFormat = 26;
        static constexpr std::uint32_t MotionFormat = 34;

        [[nodiscard]] static PostUpscaleResolutionSelection Select(
            const PostUpscaleResolutionInput& input) noexcept;
        [[nodiscard]] static bool TryScaleExtent(
            std::uint32_t output,
            float ratio,
            std::uint32_t& extent) noexcept;
        [[nodiscard]] static bool Apply(
            EngineFrame& frame,
            const PostUpscaleResolutionSelection& selection,
            const RenderTargetSnapshot& targets) noexcept;
    };
}
