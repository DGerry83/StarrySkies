#include "Infrastructure/F4SE/PostUpscaleFramePolicy.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
    using StarrySkies::PostUpscaleResolutionSelection;
    using StarrySkies::PostUpscaleResolutionStatus;
    using StarrySkies::ViewportSnapshot;

    bool ViewportValid(const ViewportSnapshot& viewport) noexcept
    {
        return std::isfinite(viewport.TopLeftX) && std::isfinite(viewport.TopLeftY)
            && std::isfinite(viewport.Width) && std::isfinite(viewport.Height)
            && std::isfinite(viewport.MinDepth) && std::isfinite(viewport.MaxDepth)
            && viewport.Width > 0.0F && viewport.Height > 0.0F
            && viewport.MinDepth >= 0.0F && viewport.MinDepth <= 1.0F
            && viewport.MaxDepth >= 0.0F && viewport.MaxDepth <= 1.0F
            && viewport.MinDepth <= viewport.MaxDepth;
    }

    PostUpscaleResolutionSelection Failure(PostUpscaleResolutionStatus status) noexcept
    {
        PostUpscaleResolutionSelection result{};
        result.Status = status;
        return result;
    }

    bool RatioValid(float ratio) noexcept
    {
        return std::isfinite(ratio) && ratio > 0.0F && ratio <= 1.0F;
    }

}

namespace StarrySkies
{
    PendingPostUpscaleArmStatus PostUpscalePendingFramePolicy::Arm(
        const EngineFrame& frame,
        std::uint32_t engineFrameId,
        std::uint32_t threadId) noexcept
    {
        if (Shutdown_)
        {
            return PendingPostUpscaleArmStatus::Shutdown;
        }
        if (Pending_.Armed)
        {
            return PendingPostUpscaleArmStatus::AlreadyArmed;
        }
        if (!frame.IsValid || engineFrameId == 0 || threadId == 0)
        {
            return PendingPostUpscaleArmStatus::InvalidFrame;
        }
        Pending_.Frame = frame;
        Pending_.EngineFrameId = engineFrameId;
        Pending_.ThreadId = threadId;
        Pending_.Armed = true;
        return PendingPostUpscaleArmStatus::Armed;
    }

    PendingPostUpscaleConsumeResult PostUpscalePendingFramePolicy::Consume(
        std::uint32_t currentEngineFrameId,
        std::uint32_t currentThreadId) noexcept
    {
        PendingPostUpscaleConsumeResult result{};
        if (Shutdown_)
        {
            result.Status = PendingPostUpscaleConsumeStatus::Shutdown;
            return result;
        }
        if (!Pending_.Armed)
        {
            result.Status = PendingPostUpscaleConsumeStatus::Empty;
            return result;
        }

        const PendingPostUpscaleFrame pending = Pending_;
        Pending_ = {};
        result.ExpectedEngineFrameId = pending.EngineFrameId;
        result.ThreadId = pending.ThreadId;
        if (currentEngineFrameId == 0 || currentEngineFrameId != pending.EngineFrameId)
        {
            result.Status = PendingPostUpscaleConsumeStatus::StaleFrame;
            return result;
        }
        if (currentThreadId == 0 || currentThreadId != pending.ThreadId)
        {
            result.Status = PendingPostUpscaleConsumeStatus::WrongThread;
            return result;
        }
        result.Status = PendingPostUpscaleConsumeStatus::Ready;
        result.Frame = pending.Frame;
        return result;
    }

    void PostUpscalePendingFramePolicy::Clear() noexcept
    {
        Pending_ = {};
    }

    void PostUpscalePendingFramePolicy::Shutdown() noexcept
    {
        Pending_ = {};
        Shutdown_ = true;
    }

    bool PostUpscalePendingFramePolicy::IsArmed() const noexcept
    {
        return Pending_.Armed;
    }

    bool PostUpscalePendingFramePolicy::IsShutdown() const noexcept
    {
        return Shutdown_;
    }

    std::uint32_t PostUpscalePendingFramePolicy::GetEngineFrameId() const noexcept
    {
        return Pending_.EngineFrameId;
    }

    std::uint32_t PostUpscalePendingFramePolicy::GetThreadId() const noexcept
    {
        return Pending_.ThreadId;
    }

    bool PostUpscaleResolutionPolicy::TryScaleExtent(
        std::uint32_t output,
        float ratio,
        std::uint32_t& extent) noexcept
    {
        extent = 0;
        const float product = static_cast<float>(output) * ratio;
        if (!std::isfinite(product) || product <= 0.0F || product >= 4294967296.0F)
        {
            return false;
        }
        extent = (std::min)(output, static_cast<std::uint32_t>(product));
        return extent != 0;
    }

    PostUpscaleResolutionSelection PostUpscaleResolutionPolicy::Select(
        const PostUpscaleResolutionInput& input) noexcept
    {
        const auto& cached = input.CachedFrame;
        if (!cached.IsValid || !cached.HasViewport || !ViewportValid(cached.Viewport)
            || cached.Targets.Width == 0 || cached.Targets.Height == 0
            || cached.Viewport.Width != static_cast<float>(cached.Targets.Width)
            || cached.Viewport.Height != static_cast<float>(cached.Targets.Height))
        {
            return Failure(PostUpscaleResolutionStatus::InvalidCachedFrame);
        }
        if (input.OutputWidth == 0 || input.OutputHeight == 0)
        {
            return Failure(PostUpscaleResolutionStatus::InvalidOutputExtent);
        }
        if (!RatioValid(input.DynamicWidthRatio) || !RatioValid(input.DynamicHeightRatio))
        {
            return Failure(PostUpscaleResolutionStatus::InvalidRatio);
        }

        const auto& scene = input.Allocations.SceneColor;
        const auto& motion = input.Allocations.Motion;
        const auto& depth = input.Allocations.Depth;
        if (!scene.Valid || !motion.Valid || !depth.Valid
            || scene.Format != SceneColorFormat || motion.Format != MotionFormat
            || scene.Width == 0 || scene.Height == 0
            || motion.Width == 0 || motion.Height == 0
            || depth.Width == 0 || depth.Height == 0)
        {
            return Failure(PostUpscaleResolutionStatus::InvalidTargets);
        }
        if (scene.Width != input.OutputWidth || scene.Height != input.OutputHeight
            || motion.Width != input.OutputWidth || motion.Height != input.OutputHeight
            || depth.Width != input.OutputWidth || depth.Height != input.OutputHeight)
        {
            return Failure(PostUpscaleResolutionStatus::ExtentMismatch);
        }

        const bool outputSize = input.DynamicWidthRatio == 1.0F && input.DynamicHeightRatio == 1.0F;
        PostUpscaleResolutionSelection result{};
        result.Status = PostUpscaleResolutionStatus::Success;
        if (outputSize)
        {
            result.Mode = PostUpscaleResolutionMode::OutputSize;
            result.Width = input.OutputWidth;
            result.Height = input.OutputHeight;
            result.Viewport = ViewportSnapshot{
                0.0F,
                0.0F,
                static_cast<float>(input.OutputWidth),
                static_cast<float>(input.OutputHeight),
                cached.Viewport.MinDepth,
                cached.Viewport.MaxDepth
            };
            return result;
        }

        std::uint32_t expectedWidth = 0;
        std::uint32_t expectedHeight = 0;
        if (!TryScaleExtent(input.OutputWidth, input.DynamicWidthRatio, expectedWidth)
            || !TryScaleExtent(input.OutputHeight, input.DynamicHeightRatio, expectedHeight))
        {
            return Failure(PostUpscaleResolutionStatus::InvalidRatio);
        }
        if (cached.Targets.Width != expectedWidth || cached.Targets.Height != expectedHeight)
        {
            return Failure(PostUpscaleResolutionStatus::ExtentMismatch);
        }
        result.Mode = PostUpscaleResolutionMode::RenderSizeFallback;
        result.Width = expectedWidth;
        result.Height = expectedHeight;
        result.Viewport = cached.Viewport;
        return result;
    }

    bool PostUpscaleResolutionPolicy::Apply(
        EngineFrame& frame,
        const PostUpscaleResolutionSelection& selection,
        const RenderTargetSnapshot& targets) noexcept
    {
        if (!frame.IsValid || !frame.HasTransforms || !frame.HasProjection || !selection.Succeeded()
            || !ViewportValid(selection.Viewport) || selection.Width == 0 || selection.Height == 0
            || !targets.HasSceneColor || !targets.HasMotion || !targets.HasDepth
            || targets.SceneColorRtv == nullptr || targets.MotionRtv == nullptr || targets.DepthDsv == nullptr
            || !std::ranges::all_of(frame.SkyColorFade, [](float value) { return std::isfinite(value); }))
        {
            return false;
        }
        frame.Targets = targets;
        frame.Targets.Width = selection.Width;
        frame.Targets.Height = selection.Height;
        frame.Viewport = selection.Viewport;
        frame.HasViewport = true;
        frame.IsValid = true;
        return true;
    }
}
