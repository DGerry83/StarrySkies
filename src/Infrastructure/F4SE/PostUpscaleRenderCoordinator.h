#pragma once

#include "Infrastructure/F4SE/PostUpscaleFramePolicy.h"

#include <cstdint>

namespace StarrySkies
{
    enum class PostUpscaleScheduleDisposition : std::uint8_t
    {
        Immediate = 0,
        DeferredArmed,
        DeferredAlreadyPending
    };

    enum class PostUpscaleDeferredFailure : std::uint8_t
    {
        None = 0,
        WrongThread,
        RefreshFailed,
        RenderFailed
    };

    struct PostUpscaleScheduleInput
    {
        EngineFrame Frame{};
        std::uint32_t EngineFrameId = 0;
        std::uint32_t ThreadId = 0;
        std::uint32_t OutputWidth = 0;
        std::uint32_t OutputHeight = 0;
        float DynamicWidthRatio = 1.0F;
        float DynamicHeightRatio = 1.0F;
        bool SupportedOg = false;
        bool HookReady = false;
        bool CallbackReady = false;
        bool CommunityShadersObserved = false;
        bool ActiveCatalog = false;
    };

    struct PostUpscaleScheduleResult
    {
        PostUpscaleScheduleDisposition Disposition = PostUpscaleScheduleDisposition::Immediate;
        PendingPostUpscaleArmStatus ArmStatus = PendingPostUpscaleArmStatus::InvalidFrame;

        [[nodiscard]] constexpr bool ConsumesScheduledPass() const noexcept
        {
            return Disposition != PostUpscaleScheduleDisposition::Immediate;
        }
    };

    struct PostUpscaleCoordinatorSnapshot
    {
        bool DeferredEnabled = true;
        bool LatchedOff = false;
        bool Shutdown = false;
        PostUpscaleDeferredFailure Failure = PostUpscaleDeferredFailure::None;
        std::uint32_t PendingEngineFrameId = 0;
        std::uint32_t PendingThreadId = 0;
        std::uint32_t LastCallbackEngineFrameId = 0;
        std::uint64_t ImmediateScheduled = 0;
        std::uint64_t DeferredScheduled = 0;
        std::uint64_t DeferredAlreadyPending = 0;
        std::uint64_t DeferredConsumed = 0;
        std::uint64_t DeferredSucceeded = 0;
        std::uint64_t DeferredFailed = 0;
        std::uint64_t Stale = 0;
        std::uint64_t Cancelled = 0;
        std::uint64_t WrongThread = 0;
    };

    class PostUpscaleRenderCoordinator final
    {
    public:
        [[nodiscard]] PostUpscaleScheduleResult Schedule(
            const PostUpscaleScheduleInput& input) noexcept;
        [[nodiscard]] PendingPostUpscaleConsumeResult Consume(
            std::uint32_t currentEngineFrameId,
            std::uint32_t currentThreadId) noexcept;
        void CompleteSuccess() noexcept;
        void FailDeferred(PostUpscaleDeferredFailure reason) noexcept;
        void CancelPending() noexcept;
        void Shutdown() noexcept;

        [[nodiscard]] bool IsDeferredEnabled() const noexcept;
        [[nodiscard]] bool IsPending() const noexcept;
        [[nodiscard]] PostUpscaleCoordinatorSnapshot GetSnapshot() const noexcept;

    private:
        [[nodiscard]] PendingPostUpscaleConsumeResult ConsumePending(
            std::uint32_t currentEngineFrameId,
            std::uint32_t currentThreadId) noexcept;

        PostUpscalePendingFramePolicy Pending_{};
        PostUpscaleCoordinatorSnapshot Snapshot_{};
    };
}
