#include "Infrastructure/F4SE/PostUpscaleRenderCoordinator.h"
#include "Infrastructure/F4SE/StarRenderHook.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <malloc.h>
#include <new>

namespace
{
    std::size_t g_allocCount = 0;
    bool g_allocCounting = false;
}

void* operator new(std::size_t size)
{
    void* p = std::malloc(size == 0 ? 1 : size);
    if (p == nullptr) throw std::bad_alloc();
    if (g_allocCounting) ++g_allocCount;
    return p;
}
void* operator new[](std::size_t size)
{
    void* p = std::malloc(size == 0 ? 1 : size);
    if (p == nullptr) throw std::bad_alloc();
    if (g_allocCounting) ++g_allocCount;
    return p;
}
void* operator new(std::size_t size, std::align_val_t alignment)
{
    void* p = _aligned_malloc(size == 0 ? 1 : size, static_cast<std::size_t>(alignment));
    if (p == nullptr) throw std::bad_alloc();
    if (g_allocCounting) ++g_allocCount;
    return p;
}
void* operator new[](std::size_t size, std::align_val_t alignment)
{
    void* p = _aligned_malloc(size == 0 ? 1 : size, static_cast<std::size_t>(alignment));
    if (p == nullptr) throw std::bad_alloc();
    if (g_allocCounting) ++g_allocCount;
    return p;
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }
void operator delete(void* p, std::align_val_t) noexcept { _aligned_free(p); }
void operator delete[](void* p, std::align_val_t) noexcept { _aligned_free(p); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept { _aligned_free(p); }
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept { _aligned_free(p); }

namespace
{
    using namespace StarrySkies;

    int g_checks = 0;
    int g_failures = 0;
    int g_cases = 0;

    void Expect(bool condition, const char* detail)
    {
        ++g_checks;
        if (!condition)
        {
            ++g_failures;
            std::cout << "FAIL: " << detail << '\n';
        }
    }

    EngineFrame MakeFrame(std::uint32_t width = 1280, std::uint32_t height = 720) noexcept
    {
        EngineFrame frame{};
        frame.Sequence = 9001;
        frame.Targets.Width = width;
        frame.Targets.Height = height;
        frame.IsValid = true;
        frame.HasTransforms = true;
        frame.HasProjection = true;
        frame.HasViewport = true;
        return frame;
    }

    PostUpscaleScheduleInput MakeInput() noexcept
    {
        PostUpscaleScheduleInput input{};
        input.Frame = MakeFrame();
        input.EngineFrameId = 42;
        input.ThreadId = 77;
        input.OutputWidth = 2560;
        input.OutputHeight = 1440;
        input.DynamicWidthRatio = 0.5F;
        input.DynamicHeightRatio = 0.5F;
        input.SupportedOg = true;
        input.HookReady = true;
        input.CallbackReady = true;
        input.CommunityShadersObserved = true;
        input.ActiveCatalog = true;
        return input;
    }

    struct FakePipeline
    {
        PostUpscaleRenderCoordinator Coordinator{};
        std::uint32_t ImmediateDraws = 0;
        std::uint32_t DeferredAttempts = 0;
        std::uint32_t DeferredDraws = 0;
        bool ImmediateRenderSucceeds = true;

        StarDispatchDisposition Schedule(const PostUpscaleScheduleInput& input) noexcept
        {
            const auto scheduled = Coordinator.Schedule(input);
            if (scheduled.ConsumesScheduledPass())
            {
                return StarDispatchDisposition::Consumed;
            }
            if (ImmediateRenderSucceeds)
            {
                ++ImmediateDraws;
                return StarDispatchDisposition::Consumed;
            }
            return StarDispatchDisposition::RunOriginal;
        }

        PendingPostUpscaleConsumeStatus Callback(
            std::uint32_t frame,
            std::uint32_t thread,
            bool refreshSucceeds = true,
            bool renderSucceeds = true) noexcept
        {
            const auto consumed = Coordinator.Consume(frame, thread);
            if (!consumed.HasFrame())
            {
                return consumed.Status;
            }
            if (!refreshSucceeds)
            {
                Coordinator.FailDeferred(PostUpscaleDeferredFailure::RefreshFailed);
                return consumed.Status;
            }
            ++DeferredAttempts;
            if (!renderSucceeds)
            {
                Coordinator.FailDeferred(PostUpscaleDeferredFailure::RenderFailed);
                return consumed.Status;
            }
            ++DeferredDraws;
            Coordinator.CompleteSuccess();
            return consumed.Status;
        }
    };

    void TestImmediateGateMatrix()
    {
        ++g_cases;
        const auto ready = MakeInput();
        {
            FakePipeline pipeline;
            pipeline.ImmediateRenderSucceeds = false;
            Expect(pipeline.Schedule(ready) == StarDispatchDisposition::RunOriginal || pipeline.ImmediateDraws == 0,
                "test setup permits immediate fallback");
        }

#define STARRYSKIES_IMMEDIATE_CASE(name, mutation) \
        { \
            FakePipeline pipeline; \
            auto input = ready; \
            mutation; \
            const auto disposition = pipeline.Schedule(input); \
            Expect(disposition == StarDispatchDisposition::Consumed && pipeline.ImmediateDraws == 1 \
                    && pipeline.DeferredAttempts == 0 && !pipeline.Coordinator.IsPending(), name); \
        }
        STARRYSKIES_IMMEDIATE_CASE("unsupported runtime stays immediate", input.SupportedOg = false)
        STARRYSKIES_IMMEDIATE_CASE("missing hook stays immediate", input.HookReady = false)
        STARRYSKIES_IMMEDIATE_CASE("missing callback stays immediate", input.CallbackReady = false)
        STARRYSKIES_IMMEDIATE_CASE("CS not observed stays immediate", input.CommunityShadersObserved = false)
        STARRYSKIES_IMMEDIATE_CASE("no active catalog stays immediate", input.ActiveCatalog = false)
        STARRYSKIES_IMMEDIATE_CASE("invalid frame stays immediate", input.Frame.IsValid = false)
        STARRYSKIES_IMMEDIATE_CASE("zero engine frame stays immediate", input.EngineFrameId = 0)
        STARRYSKIES_IMMEDIATE_CASE("zero thread stays immediate", input.ThreadId = 0)
        STARRYSKIES_IMMEDIATE_CASE("zero output width stays immediate", input.OutputWidth = 0)
        STARRYSKIES_IMMEDIATE_CASE("zero output height stays immediate", input.OutputHeight = 0)
        STARRYSKIES_IMMEDIATE_CASE("unscaled frame stays immediate", input.DynamicWidthRatio = 1.0F; input.DynamicHeightRatio = 1.0F; input.Frame = MakeFrame(2560, 1440))
        STARRYSKIES_IMMEDIATE_CASE("unit-ratio square secondary view stays immediate", input.DynamicWidthRatio = 1.0F; input.DynamicHeightRatio = 1.0F; input.Frame = MakeFrame(1024, 1024))
        STARRYSKIES_IMMEDIATE_CASE("cached extent must match live ratios", input.DynamicWidthRatio = 0.75F)
        STARRYSKIES_IMMEDIATE_CASE("zero dynamic ratio stays immediate", input.DynamicWidthRatio = 0.0F)
        STARRYSKIES_IMMEDIATE_CASE("greater-than-one dynamic ratio stays immediate", input.DynamicHeightRatio = 1.01F)
        STARRYSKIES_IMMEDIATE_CASE("nonfinite dynamic ratio stays immediate", input.DynamicWidthRatio = std::numeric_limits<float>::quiet_NaN())
        STARRYSKIES_IMMEDIATE_CASE("render wider than output stays immediate", input.Frame = MakeFrame(2561, 1440))
        STARRYSKIES_IMMEDIATE_CASE("render taller than output stays immediate", input.Frame = MakeFrame(1280, 1441))
        STARRYSKIES_IMMEDIATE_CASE("zero render extent stays immediate", input.Frame = MakeFrame(0, 720))
#undef STARRYSKIES_IMMEDIATE_CASE

        FakePipeline fallback;
        fallback.ImmediateRenderSucceeds = false;
        auto input = ready;
        input.CommunityShadersObserved = false;
        Expect(fallback.Schedule(input) == StarDispatchDisposition::RunOriginal
                && fallback.ImmediateDraws == 0 && !fallback.Coordinator.IsPending(),
            "immediate render failure retains original-once fallback");
    }

    void TestExactlyOnceAndNoDoubleDraw()
    {
        ++g_cases;
        FakePipeline pipeline;
        const auto input = MakeInput();
        Expect(pipeline.Schedule(input) == StarDispatchDisposition::Consumed
                && pipeline.Coordinator.IsPending() && pipeline.ImmediateDraws == 0,
            "scaled ready frame arms and consumes scheduled pass");
        Expect(pipeline.Schedule(input) == StarDispatchDisposition::Consumed
                && pipeline.Coordinator.GetSnapshot().DeferredAlreadyPending == 1
                && pipeline.ImmediateDraws == 0 && pipeline.DeferredAttempts == 0,
            "same-frame reschedule cannot double draw or replace pending");
        Expect(pipeline.Callback(42, 77) == PendingPostUpscaleConsumeStatus::Ready
                && pipeline.DeferredAttempts == 1 && pipeline.DeferredDraws == 1,
            "first callback produces one deferred draw");
        Expect(pipeline.Callback(42, 77) == PendingPostUpscaleConsumeStatus::Empty
                && pipeline.DeferredAttempts == 1 && pipeline.ImmediateDraws == 0,
            "repeated callback is a no-op");
        const auto state = pipeline.Coordinator.GetSnapshot();
        Expect(state.DeferredScheduled == 1 && state.DeferredConsumed == 1
                && state.DeferredSucceeded == 1 && state.DeferredFailed == 0
                && state.ImmediateScheduled == 0 && state.DeferredEnabled,
            "exactly-once counters and unlatched success");
    }

    void TestStaleAndNeverCompletedFrames()
    {
        ++g_cases;
        {
            FakePipeline pipeline;
            auto input = MakeInput();
            pipeline.Schedule(input);
            Expect(pipeline.Callback(43, 77) == PendingPostUpscaleConsumeStatus::StaleFrame
                    && pipeline.DeferredAttempts == 0 && !pipeline.Coordinator.IsPending()
                    && pipeline.Coordinator.IsDeferredEnabled(),
                "stale callback clears without rendering or latching");
            input.EngineFrameId = 44;
            pipeline.Schedule(input);
            pipeline.Callback(44, 77);
            Expect(pipeline.DeferredDraws == 1 && pipeline.Coordinator.GetSnapshot().Stale == 1,
                "later current frame renders after stale rejection");
        }
        {
            FakePipeline pipeline;
            auto input = MakeInput();
            pipeline.Schedule(input);
            input.EngineFrameId = 43;
            input.Frame.Sequence = 9002;
            Expect(pipeline.Schedule(input) == StarDispatchDisposition::Consumed
                    && pipeline.Coordinator.GetSnapshot().Stale == 1
                    && pipeline.Coordinator.GetSnapshot().DeferredScheduled == 2,
                "new scheduling clears never-completed stale pending and arms current frame");
            pipeline.Callback(43, 77);
            Expect(pipeline.DeferredDraws == 1 && pipeline.Coordinator.GetSnapshot().PendingEngineFrameId == 0,
                "replacement frame completes once");
        }
        {
            FakePipeline pipeline;
            pipeline.Schedule(MakeInput());
            pipeline.Coordinator.CancelPending();
            Expect(pipeline.Callback(42, 77) == PendingPostUpscaleConsumeStatus::Empty
                    && pipeline.DeferredAttempts == 0 && pipeline.Coordinator.GetSnapshot().Cancelled == 1,
            "explicit transition cancellation clears pending");
        }
    }

    void TestPostSeamSecondaryPassStaysImmediate()
    {
        ++g_cases;
        FakePipeline pipeline;
        auto input = MakeInput();
        pipeline.Schedule(input);
        pipeline.Callback(42, 77);
        Expect(pipeline.DeferredDraws == 1 && pipeline.ImmediateDraws == 0,
            "world pass completes before secondary scheduling");

        auto secondary = input;
        secondary.Frame = MakeFrame();
        secondary.Frame.Sequence = 9100;
        Expect(pipeline.Schedule(secondary) == StarDispatchDisposition::Consumed
                && pipeline.ImmediateDraws == 1 && pipeline.DeferredAttempts == 1
                && !pipeline.Coordinator.IsPending()
                && pipeline.Coordinator.GetSnapshot().LastCallbackEngineFrameId == 42,
            "secondary pass after the same-frame callback remains immediate");
        pipeline.Callback(42, 77);
        Expect(pipeline.DeferredAttempts == 1 && pipeline.ImmediateDraws == 1,
            "secondary scheduling creates no deferred callback work");

        input.EngineFrameId = 43;
        pipeline.Schedule(input);
        pipeline.Callback(43, 77);
        Expect(pipeline.DeferredDraws == 2 && pipeline.ImmediateDraws == 1,
            "next pre-seam world frame can defer normally");

        FakePipeline emptyCallback;
        Expect(emptyCallback.Coordinator.Consume(42, 77).Status == PendingPostUpscaleConsumeStatus::Empty,
            "empty callback marks frame seam");
        emptyCallback.Schedule(MakeInput());
        Expect(emptyCallback.ImmediateDraws == 1 && emptyCallback.DeferredAttempts == 0,
            "post-seam scheduling is immediate even without prior pending work");
    }

    void TestFailureLatchAndImmediateRecovery()
    {
        ++g_cases;
        {
            FakePipeline pipeline;
            auto input = MakeInput();
            pipeline.Schedule(input);
            pipeline.Callback(42, 99);
            const auto failed = pipeline.Coordinator.GetSnapshot();
            Expect(failed.WrongThread == 1 && failed.Failure == PostUpscaleDeferredFailure::WrongThread
                    && failed.LatchedOff && !failed.DeferredEnabled && failed.PendingEngineFrameId == 0
                    && pipeline.DeferredAttempts == 0,
                "wrong thread clears and latches before backend render");
            input.EngineFrameId = 43;
            pipeline.Schedule(input);
            Expect(pipeline.ImmediateDraws == 1 && pipeline.DeferredAttempts == 0,
                "later frame recovers through immediate renderer after wrong thread");
        }
        {
            FakePipeline pipeline;
            auto input = MakeInput();
            pipeline.Schedule(input);
            pipeline.Callback(42, 77, false, true);
            Expect(pipeline.DeferredAttempts == 0 && pipeline.Coordinator.GetSnapshot().Failure
                    == PostUpscaleDeferredFailure::RefreshFailed,
                "refresh failure prevents backend render and latches refresh reason");
            input.EngineFrameId = 43;
            pipeline.Schedule(input);
            Expect(pipeline.ImmediateDraws == 1 && pipeline.DeferredAttempts == 0,
                "later frame immediate after refresh failure");
        }
        {
            FakePipeline pipeline;
            auto input = MakeInput();
            pipeline.Schedule(input);
            pipeline.Callback(42, 77, true, false);
            Expect(pipeline.DeferredAttempts == 1 && pipeline.DeferredDraws == 0
                    && pipeline.ImmediateDraws == 0 && pipeline.Coordinator.GetSnapshot().Failure
                    == PostUpscaleDeferredFailure::RenderFailed,
                "render failure has one attempt, no same-frame vanilla replay, and latch");
            input.EngineFrameId = 43;
            pipeline.Schedule(input);
            Expect(pipeline.ImmediateDraws == 1 && pipeline.DeferredAttempts == 1,
                "later frame immediate after render failure");
            pipeline.Callback(43, 77);
            Expect(pipeline.DeferredAttempts == 1 && pipeline.DeferredDraws == 0,
                "latched callback cannot produce deferred draw");
        }
    }

    void TestShutdownAndAllocationLoop()
    {
        ++g_cases;
        {
            FakePipeline pipeline;
            auto input = MakeInput();
            pipeline.Schedule(input);
            pipeline.Coordinator.Shutdown();
            const auto state = pipeline.Coordinator.GetSnapshot();
            Expect(state.Shutdown && !state.DeferredEnabled && state.Cancelled == 1
                    && state.PendingEngineFrameId == 0,
                "shutdown cancels pending and disables deferral");
            Expect(pipeline.Callback(42, 77) == PendingPostUpscaleConsumeStatus::Shutdown
                    && pipeline.DeferredAttempts == 0,
                "post-shutdown callback does not render");
            input.EngineFrameId = 43;
            pipeline.Schedule(input);
            Expect(pipeline.ImmediateDraws == 1, "post-shutdown scheduling remains immediate");
        }
        {
            FakePipeline pipeline;
            auto input = MakeInput();
            g_allocCount = 0;
            g_allocCounting = true;
            for (std::uint32_t frame = 1; frame <= 200; ++frame)
            {
                input.EngineFrameId = frame;
                if (pipeline.Schedule(input) != StarDispatchDisposition::Consumed
                    || pipeline.Callback(frame, 77) != PendingPostUpscaleConsumeStatus::Ready)
                {
                    g_allocCount += 10000;
                    break;
                }
            }
            g_allocCounting = false;
            Expect(g_allocCount == 0, "zero allocation over 200 integrated schedule/callback frames");
            Expect(pipeline.ImmediateDraws == 0 && pipeline.DeferredDraws == 200
                    && pipeline.Coordinator.GetSnapshot().DeferredSucceeded == 200,
                "integrated allocation loop draws each deferred frame once");
        }
    }
}

int main()
{
    TestImmediateGateMatrix();
    TestExactlyOnceAndNoDoubleDraw();
    TestStaleAndNeverCompletedFrames();
    TestPostSeamSecondaryPassStaysImmediate();
    TestFailureLatchAndImmediateRecovery();
    TestShutdownAndAllocationLoop();

    std::cout << "PostUpscaleRenderCoordinatorTests cases=" << g_cases
              << " checks=" << g_checks << " failures=" << g_failures << '\n';
    if (g_failures != 0)
    {
        std::cout << "PostUpscaleRenderCoordinatorTests FAILED\n";
        return 1;
    }
    std::cout << "PASS: PostUpscaleRenderCoordinatorTests\n";
    return 0;
}
