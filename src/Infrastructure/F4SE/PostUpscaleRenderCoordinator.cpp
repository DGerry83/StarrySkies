#include "Infrastructure/F4SE/PostUpscaleRenderCoordinator.h"

#include <limits>

namespace
{
    void IncrementSaturating(std::uint64_t& value) noexcept
    {
        if (value != std::numeric_limits<std::uint64_t>::max())
        {
            ++value;
        }
    }
}

namespace StarrySkies
{
    PostUpscaleScheduleResult PostUpscaleRenderCoordinator::Schedule(
        const PostUpscaleScheduleInput& input) noexcept
    {
        if (Pending_.IsArmed() && Pending_.GetEngineFrameId() != input.EngineFrameId)
        {
            (void)ConsumePending(input.EngineFrameId, input.ThreadId);
        }
        if (Pending_.IsArmed() && input.EngineFrameId != 0
            && Pending_.GetEngineFrameId() == input.EngineFrameId)
        {
            IncrementSaturating(Snapshot_.DeferredAlreadyPending);
            return { PostUpscaleScheduleDisposition::DeferredAlreadyPending, PendingPostUpscaleArmStatus::AlreadyArmed };
        }

        const auto width = input.Frame.Targets.Width;
        const auto height = input.Frame.Targets.Height;
        const bool scaled = width != 0 && height != 0
            && input.OutputWidth != 0 && input.OutputHeight != 0
            && width <= input.OutputWidth && height <= input.OutputHeight
            && (width < input.OutputWidth || height < input.OutputHeight);
        const bool canDefer = IsDeferredEnabled()
            && input.SupportedOg && input.HookReady && input.CallbackReady
            && input.CommunityShadersObserved && input.ActiveCatalog
            && input.Frame.IsValid && input.EngineFrameId != 0 && input.ThreadId != 0
            && Snapshot_.LastCallbackEngineFrameId != input.EngineFrameId
            && scaled;
        if (!canDefer)
        {
            IncrementSaturating(Snapshot_.ImmediateScheduled);
            return { PostUpscaleScheduleDisposition::Immediate, PendingPostUpscaleArmStatus::InvalidFrame };
        }

        const auto armed = Pending_.Arm(input.Frame, input.EngineFrameId, input.ThreadId);
        if (armed == PendingPostUpscaleArmStatus::Armed)
        {
            IncrementSaturating(Snapshot_.DeferredScheduled);
            return { PostUpscaleScheduleDisposition::DeferredArmed, armed };
        }
        if (armed == PendingPostUpscaleArmStatus::AlreadyArmed)
        {
            IncrementSaturating(Snapshot_.DeferredAlreadyPending);
            return { PostUpscaleScheduleDisposition::DeferredAlreadyPending, armed };
        }
        IncrementSaturating(Snapshot_.ImmediateScheduled);
        return { PostUpscaleScheduleDisposition::Immediate, armed };
    }

    PendingPostUpscaleConsumeResult PostUpscaleRenderCoordinator::Consume(
        std::uint32_t currentEngineFrameId,
        std::uint32_t currentThreadId) noexcept
    {
        Snapshot_.LastCallbackEngineFrameId = currentEngineFrameId;
        return ConsumePending(currentEngineFrameId, currentThreadId);
    }

    PendingPostUpscaleConsumeResult PostUpscaleRenderCoordinator::ConsumePending(
        std::uint32_t currentEngineFrameId,
        std::uint32_t currentThreadId) noexcept
    {
        auto consumed = Pending_.Consume(currentEngineFrameId, currentThreadId);
        switch (consumed.Status)
        {
        case PendingPostUpscaleConsumeStatus::Ready:
            IncrementSaturating(Snapshot_.DeferredConsumed);
            break;
        case PendingPostUpscaleConsumeStatus::StaleFrame:
            IncrementSaturating(Snapshot_.Stale);
            break;
        case PendingPostUpscaleConsumeStatus::WrongThread:
            IncrementSaturating(Snapshot_.WrongThread);
            FailDeferred(PostUpscaleDeferredFailure::WrongThread);
            break;
        default:
            break;
        }
        return consumed;
    }

    void PostUpscaleRenderCoordinator::CompleteSuccess() noexcept
    {
        IncrementSaturating(Snapshot_.DeferredSucceeded);
    }

    void PostUpscaleRenderCoordinator::FailDeferred(PostUpscaleDeferredFailure reason) noexcept
    {
        Pending_.Clear();
        if (Snapshot_.Failure == PostUpscaleDeferredFailure::None && reason != PostUpscaleDeferredFailure::None)
        {
            Snapshot_.Failure = reason;
        }
        Snapshot_.LatchedOff = true;
        Snapshot_.DeferredEnabled = false;
        IncrementSaturating(Snapshot_.DeferredFailed);
    }

    void PostUpscaleRenderCoordinator::CancelPending() noexcept
    {
        if (Pending_.IsArmed())
        {
            Pending_.Clear();
            IncrementSaturating(Snapshot_.Cancelled);
        }
    }

    void PostUpscaleRenderCoordinator::Shutdown() noexcept
    {
        if (Pending_.IsArmed())
        {
            IncrementSaturating(Snapshot_.Cancelled);
        }
        Pending_.Shutdown();
        Snapshot_.PendingEngineFrameId = 0;
        Snapshot_.PendingThreadId = 0;
        Snapshot_.Shutdown = true;
        Snapshot_.DeferredEnabled = false;
    }

    bool PostUpscaleRenderCoordinator::IsDeferredEnabled() const noexcept
    {
        return Snapshot_.DeferredEnabled && !Snapshot_.LatchedOff && !Pending_.IsShutdown();
    }

    bool PostUpscaleRenderCoordinator::IsPending() const noexcept
    {
        return Pending_.IsArmed();
    }

    PostUpscaleCoordinatorSnapshot PostUpscaleRenderCoordinator::GetSnapshot() const noexcept
    {
        auto snapshot = Snapshot_;
        snapshot.DeferredEnabled = IsDeferredEnabled();
        snapshot.PendingEngineFrameId = Pending_.GetEngineFrameId();
        snapshot.PendingThreadId = Pending_.GetThreadId();
        return snapshot;
    }
}
