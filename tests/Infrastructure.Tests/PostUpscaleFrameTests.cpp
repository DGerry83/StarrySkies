#include <F4SE/Impl/PCH.hpp>

#include "Infrastructure/F4SE/EngineFrameReader.h"
#include "Infrastructure/F4SE/PostUpscaleFrameReader.h"

#include <d3d11.h>
#include <RE/B/BSGraphics_DepthStencilTarget.hpp>
#include <RE/B/BSGraphics_RenderTarget.hpp>
#include <RE/B/BSGraphics_RenderTargetData.hpp>
#include <RE/B/BSGraphics_RendererData.hpp>
#include <RE/B/BSGraphics_State.hpp>
#include <RE/N/NiTexture.hpp>
#include <wrl/client.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <malloc.h>
#include <new>
#include <type_traits>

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
    using Microsoft::WRL::ComPtr;

    static_assert(std::is_trivially_copyable_v<PendingPostUpscaleFrame>);
    static_assert(std::is_trivially_copyable_v<PostUpscaleResolutionInput>);
    static_assert(std::is_trivially_copyable_v<PostUpscaleRefreshResult>);
    static_assert(sizeof(PendingPostUpscaleFrame) < 1100);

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

    const void* Address(std::uintptr_t value) noexcept
    {
        return reinterpret_cast<const void*>(value);
    }

    EngineFrame MakeFrame(std::uint32_t width = 1280, std::uint32_t height = 720) noexcept
    {
        EngineFrame frame{};
        frame.Sequence = 987654;
        frame.HasTransforms = true;
        frame.HasProjection = true;
        frame.HasViewport = true;
        frame.IsValid = true;
        frame.Targets.Width = width;
        frame.Targets.Height = height;
        frame.Targets.SceneColorRtv = Address(0x1000);
        frame.Targets.MotionRtv = Address(0x2000);
        frame.Targets.DepthDsv = Address(0x3000);
        frame.Targets.HasSceneColor = true;
        frame.Targets.HasMotion = true;
        frame.Targets.HasDepth = true;
        frame.Viewport = ViewportSnapshot{ 3.0F, 4.0F, static_cast<float>(width), static_cast<float>(height), 0.1F, 0.9F };
        frame.CurrentSkyTransform.Translation = { 10.0F, 20.0F, 30.0F };
        frame.PreviousSkyTransform.Translation = { 40.0F, 50.0F, 60.0F };
        frame.CurrentViewProjection.Values.fill(1.25F);
        frame.PreviousViewProjection.Values.fill(2.5F);
        frame.CameraProjection.Values.fill(3.75F);
        frame.SkyColorFade = { 1.0F, 0.8F, 0.6F, 0.4F };
        return frame;
    }

    PostUpscaleTargetAllocations MakeAllocations(std::uint32_t width = 2560, std::uint32_t height = 1440) noexcept
    {
        PostUpscaleTargetAllocations allocations{};
        allocations.SceneColor = PostUpscaleTargetAllocation{ width, height, PostUpscaleResolutionPolicy::SceneColorFormat, true };
        allocations.Motion = PostUpscaleTargetAllocation{ width, height, PostUpscaleResolutionPolicy::MotionFormat, true };
        allocations.Depth = PostUpscaleTargetAllocation{ width, height, 55, true };
        return allocations;
    }

    PostUpscaleResolutionInput MakeInput() noexcept
    {
        PostUpscaleResolutionInput input{};
        input.CachedFrame = MakeFrame();
        input.OutputWidth = 2560;
        input.OutputHeight = 1440;
        input.DynamicWidthRatio = 1.0F;
        input.DynamicHeightRatio = 1.0F;
        input.Allocations = MakeAllocations();
        return input;
    }

    RenderTargetSnapshot MakeTargets() noexcept
    {
        RenderTargetSnapshot targets{};
        targets.SceneColorRtv = Address(0xA000);
        targets.MotionRtv = Address(0xB000);
        targets.DepthDsv = Address(0xC000);
        targets.HasSceneColor = true;
        targets.HasMotion = true;
        targets.HasDepth = true;
        return targets;
    }

    PostUpscaleLiveState MakeLive() noexcept
    {
        return PostUpscaleLiveState{ 42, 2560, 1440, 1.0F, 1.0F };
    }

    void TestPendingExactlyOnceAndLifetime()
    {
        ++g_cases;
        PostUpscalePendingFramePolicy policy;
        EngineFrame source = MakeFrame();
        source.Sequence = 123456789;
        Expect(policy.Arm(source, 42, 77) == PendingPostUpscaleArmStatus::Armed, "valid pending arm");
        Expect(policy.IsArmed() && policy.GetEngineFrameId() == 42 && policy.GetThreadId() == 77,
            "pending stores engine frame and thread separately");
        Expect(policy.GetEngineFrameId() != source.Sequence, "engine frame ID is not hook sequence");
        Expect(policy.Arm(source, 42, 77) == PendingPostUpscaleArmStatus::AlreadyArmed, "double arm rejected");
        source.Sequence = 1;
        source.CurrentSkyTransform.Translation = { -1.0F, -2.0F, -3.0F };

        const auto ready = policy.Consume(42, 77);
        Expect(ready.HasFrame() && ready.ExpectedEngineFrameId == 42 && ready.ThreadId == 77, "ready consume");
        Expect(ready.Frame.Sequence == 123456789
                && ready.Frame.CurrentSkyTransform.Translation[0] == 10.0F,
            "pending is a value copy independent of source mutation");
        Expect(!policy.IsArmed(), "ready consume clears before caller rendering");
        Expect(policy.Consume(42, 77).Status == PendingPostUpscaleConsumeStatus::Empty, "repeated consume is empty no-op");

        Expect(policy.Arm(MakeFrame(), 43, 77) == PendingPostUpscaleArmStatus::Armed, "rearm for stale test");
        Expect(policy.Consume(44, 77).Status == PendingPostUpscaleConsumeStatus::StaleFrame, "stale engine frame rejected");
        Expect(!policy.IsArmed() && policy.GetEngineFrameId() == 0, "stale rejection clears pending");
        Expect(policy.Arm(MakeFrame(), 44, 77) == PendingPostUpscaleArmStatus::Armed, "rearm for zero frame test");
        Expect(policy.Consume(0, 77).Status == PendingPostUpscaleConsumeStatus::StaleFrame, "zero current frame rejected");

        Expect(policy.Arm(MakeFrame(), 45, 77) == PendingPostUpscaleArmStatus::Armed, "rearm for wrong thread");
        Expect(policy.Consume(45, 78).Status == PendingPostUpscaleConsumeStatus::WrongThread, "wrong thread rejected");
        Expect(!policy.IsArmed(), "wrong thread clears pending");
        Expect(policy.Arm(MakeFrame(), 46, 77) == PendingPostUpscaleArmStatus::Armed, "rearm for zero thread");
        Expect(policy.Consume(46, 0).Status == PendingPostUpscaleConsumeStatus::WrongThread, "zero thread rejected");

        Expect(policy.Arm(MakeFrame(), 47, 77) == PendingPostUpscaleArmStatus::Armed, "rearm for fallback clear");
        policy.Clear();
        Expect(!policy.IsArmed() && policy.Consume(47, 77).Status == PendingPostUpscaleConsumeStatus::Empty,
            "fallback clear cancels pending");

        EngineFrame invalid = MakeFrame();
        invalid.IsValid = false;
        Expect(policy.Arm(invalid, 48, 77) == PendingPostUpscaleArmStatus::InvalidFrame, "invalid frame cannot arm");
        Expect(policy.Arm(MakeFrame(), 0, 77) == PendingPostUpscaleArmStatus::InvalidFrame, "zero engine ID cannot arm");
        Expect(policy.Arm(MakeFrame(), 48, 0) == PendingPostUpscaleArmStatus::InvalidFrame, "zero thread cannot arm");

        Expect(policy.Arm(MakeFrame(), 49, 77) == PendingPostUpscaleArmStatus::Armed, "arm before shutdown");
        policy.Shutdown();
        Expect(policy.IsShutdown() && !policy.IsArmed(), "shutdown clears pending");
        Expect(policy.Arm(MakeFrame(), 50, 77) == PendingPostUpscaleArmStatus::Shutdown, "post-shutdown arm rejected");
        Expect(policy.Consume(49, 77).Status == PendingPostUpscaleConsumeStatus::Shutdown, "post-shutdown consume rejected");
        policy.Clear();
        Expect(policy.IsShutdown(), "clear does not reopen terminal shutdown");
    }

    void TestPendingAllocationLoop()
    {
        ++g_cases;
        PostUpscalePendingFramePolicy policy;
        const EngineFrame frame = MakeFrame();
        g_allocCount = 0;
        g_allocCounting = true;
        for (std::uint32_t i = 1; i <= 200; ++i)
        {
            if (policy.Arm(frame, i, 77) != PendingPostUpscaleArmStatus::Armed)
            {
                g_allocCount += 10000;
                break;
            }
            const auto consumed = policy.Consume(i, 77);
            if (!consumed.HasFrame() || consumed.Frame.Sequence != frame.Sequence || policy.IsArmed())
            {
                g_allocCount += 10000;
                break;
            }
        }
        g_allocCounting = false;
        Expect(g_allocCount == 0, "zero allocation across 200 arm/consume iterations");
        Expect(!policy.IsArmed(), "allocation loop leaves no pending frame");
    }

    void TestOutputAndFallbackResolution()
    {
        ++g_cases;
        const auto input = MakeInput();
        const auto output = PostUpscaleResolutionPolicy::Select(input);
        Expect(output.Succeeded() && output.Mode == PostUpscaleResolutionMode::OutputSize, "unit ratios select output size");
        Expect(output.Width == 2560 && output.Height == 1440, "output dimensions selected");
        Expect(output.Viewport.TopLeftX == 0.0F && output.Viewport.TopLeftY == 0.0F
                && output.Viewport.Width == 2560.0F && output.Viewport.Height == 1440.0F
                && output.Viewport.MinDepth == 0.1F && output.Viewport.MaxDepth == 0.9F,
            "full output viewport preserves cached depth range");

        EngineFrame refreshed = input.CachedFrame;
        const auto targets = MakeTargets();
        Expect(PostUpscaleResolutionPolicy::Apply(refreshed, output, targets), "output selection applies to valid frame");
        Expect(refreshed.Targets.SceneColorRtv == targets.SceneColorRtv
                && refreshed.Targets.MotionRtv == targets.MotionRtv && refreshed.Targets.DepthDsv == targets.DepthDsv,
            "refreshed borrowed views replace cached views");
        Expect(refreshed.Targets.Width == 2560 && refreshed.Targets.Height == 1440 && refreshed.IsValid,
            "refreshed output target dimensions valid");
        Expect(refreshed.Sequence == input.CachedFrame.Sequence
                && refreshed.CurrentViewProjection.Values == input.CachedFrame.CurrentViewProjection.Values
                && refreshed.PreviousViewProjection.Values == input.CachedFrame.PreviousViewProjection.Values
                && refreshed.CurrentSkyTransform.Translation == input.CachedFrame.CurrentSkyTransform.Translation,
            "refresh preserves sequence/matrices/transforms");

        auto scaled = input;
        scaled.DynamicWidthRatio = 0.5F;
        scaled.DynamicHeightRatio = 0.5F;
        const auto fallback = PostUpscaleResolutionPolicy::Select(scaled);
        Expect(fallback.Succeeded() && fallback.Mode == PostUpscaleResolutionMode::RenderSizeFallback,
            "scaled ratios select render-size fallback");
        Expect(fallback.Width == 1280 && fallback.Height == 720 && fallback.Viewport == scaled.CachedFrame.Viewport,
            "fallback preserves cached dimensions and viewport");

        scaled.DynamicWidthRatio = 0.5F;
        scaled.DynamicHeightRatio = 1.0F;
        scaled.CachedFrame = MakeFrame(1280, 1440);
        const auto oneAxis = PostUpscaleResolutionPolicy::Select(scaled);
        Expect(oneAxis.Succeeded() && oneAxis.Mode == PostUpscaleResolutionMode::RenderSizeFallback
                && oneAxis.Width == 1280 && oneAxis.Height == 1440,
            "single scaled axis uses fallback");

        auto truncation = input;
        truncation.OutputWidth = 2559;
        truncation.OutputHeight = 1439;
        truncation.DynamicWidthRatio = 0.5F;
        truncation.DynamicHeightRatio = 0.5F;
        truncation.CachedFrame = MakeFrame(1279, 719);
        truncation.Allocations = MakeAllocations(2559, 1439);
        const auto truncated = PostUpscaleResolutionPolicy::Select(truncation);
        Expect(truncated.Succeeded() && truncated.Width == 1279 && truncated.Height == 719,
            "scaled extent uses float-product truncation");

        auto badApply = refreshed;
        auto missing = targets;
        missing.HasMotion = false;
        const auto before = badApply;
        Expect(!PostUpscaleResolutionPolicy::Apply(badApply, output, missing), "apply rejects missing refreshed view");
        Expect(badApply == before, "failed apply leaves frame unchanged");
    }

    void TestResolutionFailureMatrix()
    {
        ++g_cases;
        for (const float ratio : std::array<float, 7>{ 0.0F, -0.5F, 1.01F,
                 std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                 -std::numeric_limits<float>::infinity(), std::numeric_limits<float>::denorm_min() })
        {
            auto input = MakeInput();
            input.DynamicWidthRatio = ratio;
            Expect(PostUpscaleResolutionPolicy::Select(input).Status == PostUpscaleResolutionStatus::InvalidRatio,
                "invalid width ratio rejected");
            input = MakeInput();
            input.DynamicHeightRatio = ratio;
            Expect(PostUpscaleResolutionPolicy::Select(input).Status == PostUpscaleResolutionStatus::InvalidRatio,
                "invalid height ratio rejected");
        }

        auto input = MakeInput();
        input.OutputWidth = 0;
        Expect(PostUpscaleResolutionPolicy::Select(input).Status == PostUpscaleResolutionStatus::InvalidOutputExtent,
            "zero output width rejected");
        input = MakeInput();
        input.OutputHeight = 0;
        Expect(PostUpscaleResolutionPolicy::Select(input).Status == PostUpscaleResolutionStatus::InvalidOutputExtent,
            "zero output height rejected");

        input = MakeInput();
        input.CachedFrame.IsValid = false;
        Expect(PostUpscaleResolutionPolicy::Select(input).Status == PostUpscaleResolutionStatus::InvalidCachedFrame,
            "invalid cached frame rejected");
        input = MakeInput();
        input.CachedFrame.HasViewport = false;
        Expect(PostUpscaleResolutionPolicy::Select(input).Status == PostUpscaleResolutionStatus::InvalidCachedFrame,
            "missing cached viewport rejected");
        input = MakeInput();
        input.CachedFrame.Viewport.Width = 1279.0F;
        Expect(PostUpscaleResolutionPolicy::Select(input).Status == PostUpscaleResolutionStatus::InvalidCachedFrame,
            "cached viewport/dimension mismatch rejected");
        input = MakeInput();
        input.CachedFrame.Viewport.MinDepth = std::numeric_limits<float>::quiet_NaN();
        Expect(PostUpscaleResolutionPolicy::Select(input).Status == PostUpscaleResolutionStatus::InvalidCachedFrame,
            "nonfinite cached viewport rejected");
        input = MakeInput();
        input.CachedFrame.Targets.Width = 0;
        Expect(PostUpscaleResolutionPolicy::Select(input).Status == PostUpscaleResolutionStatus::InvalidCachedFrame,
            "zero cached dimensions rejected");

        input = MakeInput();
        input.Allocations.SceneColor.Format = 28;
        Expect(PostUpscaleResolutionPolicy::Select(input).Status == PostUpscaleResolutionStatus::InvalidTargets,
            "wrong scene format rejected");
        input = MakeInput();
        input.Allocations.Motion.Format = 28;
        Expect(PostUpscaleResolutionPolicy::Select(input).Status == PostUpscaleResolutionStatus::InvalidTargets,
            "wrong motion format rejected");
        input = MakeInput();
        input.Allocations.Depth.Valid = false;
        Expect(PostUpscaleResolutionPolicy::Select(input).Status == PostUpscaleResolutionStatus::InvalidTargets,
            "missing depth rejected");
        input = MakeInput();
        input.Allocations.Motion.Width = 0;
        Expect(PostUpscaleResolutionPolicy::Select(input).Status == PostUpscaleResolutionStatus::InvalidTargets,
            "zero motion extent rejected");

        input = MakeInput();
        input.Allocations.SceneColor.Width = 1920;
        Expect(PostUpscaleResolutionPolicy::Select(input).Status == PostUpscaleResolutionStatus::ExtentMismatch,
            "scene/output extent mismatch rejected");
        input = MakeInput();
        input.Allocations.Motion.Height = 1080;
        Expect(PostUpscaleResolutionPolicy::Select(input).Status == PostUpscaleResolutionStatus::ExtentMismatch,
            "motion/output extent mismatch rejected");
        input = MakeInput();
        input.Allocations.Depth.Width = 1920;
        Expect(PostUpscaleResolutionPolicy::Select(input).Status == PostUpscaleResolutionStatus::ExtentMismatch,
            "depth/output extent mismatch rejected");
        input = MakeInput();
        input.DynamicWidthRatio = 0.5F;
        input.DynamicHeightRatio = 0.5F;
        input.CachedFrame = MakeFrame(1920, 1080);
        Expect(PostUpscaleResolutionPolicy::Select(input).Status == PostUpscaleResolutionStatus::ExtentMismatch,
            "cached extent not matching live ratios rejected");
    }

    void TestLiveStateAndInjectedRefresh()
    {
        ++g_cases;
        RE::BSGraphics::State graphics{};
        RE::BSGraphics::RenderTargetManager manager{};
        graphics.frameCount = 1234;
        graphics.screenWidth = 2560;
        graphics.screenHeight = 1440;
        manager.dynamicWidthRatio = 0.75F;
        manager.dynamicHeightRatio = 0.5F;
        Expect(PostUpscaleFrameReader::ReadEngineFrameCount(&graphics) == 1234, "engine frame count read");
        Expect(PostUpscaleFrameReader::ReadEngineFrameCount(nullptr) == 0, "null graphics frame count fails closed");
        const auto live = PostUpscaleFrameReader::ReadLiveState(&graphics, &manager);
        Expect(live.EngineFrameId == 1234 && live.OutputWidth == 2560 && live.OutputHeight == 1440
                && live.DynamicWidthRatio == 0.75F && live.DynamicHeightRatio == 0.5F,
            "live output and dynamic ratios read");
        const auto missingManager = PostUpscaleFrameReader::ReadLiveState(&graphics, nullptr);
        Expect(!std::isfinite(missingManager.DynamicWidthRatio) && !std::isfinite(missingManager.DynamicHeightRatio),
            "missing target manager produces invalid ratios");

        const EngineFrame pending = MakeFrame();
        const auto targets = MakeTargets();
        const auto allocations = MakeAllocations();
        auto current = MakeLive();
        auto refreshed = PostUpscaleFrameReader::Refresh(pending, 42, current, targets, allocations);
        Expect(refreshed.Succeeded() && refreshed.Frame.IsValid
                && refreshed.Selection.Mode == PostUpscaleResolutionMode::OutputSize,
            "injected current-frame output refresh succeeds");
        Expect(refreshed.Frame.Sequence == pending.Sequence
                && refreshed.Frame.CurrentViewProjection.Values == pending.CurrentViewProjection.Values,
            "injected refresh preserves pending value data");
        const auto stale = PostUpscaleFrameReader::Refresh(pending, 41, current, targets, allocations);
        Expect(stale.Status == PostUpscaleRefreshStatus::StaleFrame && !stale.Frame.IsValid,
            "refresh rejects stale expected frame");
        current.EngineFrameId = 0;
        Expect(PostUpscaleFrameReader::Refresh(pending, 42, current, targets, allocations).Status
                == PostUpscaleRefreshStatus::StaleFrame,
            "refresh rejects zero current frame");
        current = MakeLive();
        auto badTargets = targets;
        badTargets.HasDepth = false;
        Expect(PostUpscaleFrameReader::Refresh(pending, 42, current, badTargets, allocations).Status
                == PostUpscaleRefreshStatus::InvalidTargets,
            "refresh rejects missing borrowed depth view");
        auto badAllocations = allocations;
        badAllocations.SceneColor.Valid = false;
        Expect(PostUpscaleFrameReader::Refresh(pending, 42, current, targets, badAllocations).Status
                == PostUpscaleRefreshStatus::InvalidResolution,
            "refresh rejects invalid allocation descriptions");
    }

    void TestLogicalTargetSnapshot()
    {
        ++g_cases;
        RE::BSGraphics::RendererData renderer{};
        RE::BSGraphics::RenderTargetManager manager{};
        renderer.renderTargets[7].rtView = reinterpret_cast<REX::W32::ID3D11RenderTargetView*>(static_cast<std::uintptr_t>(0x1111));
        renderer.renderTargets[40].rtView = reinterpret_cast<REX::W32::ID3D11RenderTargetView*>(static_cast<std::uintptr_t>(0x2222));
        renderer.depthStencilTargets[5].dsView[0] = reinterpret_cast<REX::W32::ID3D11DepthStencilView*>(static_cast<std::uintptr_t>(0x3333));
        manager.renderTargetIDs[EngineFrameReader::SceneColorLogicalId] = 7;
        manager.renderTargetIDs[EngineFrameReader::MotionLogicalId] = 40;
        manager.depthStencilTargetIDs[EngineFrameReader::DepthLogicalId] = 5;
        const auto targets = EngineFrameReader::ResolveTargets(&renderer, &manager);
        Expect(targets.HasSceneColor && targets.HasMotion && targets.HasDepth, "logical target snapshot resolves all views");
        Expect(targets.SceneColorRtv == Address(0x1111) && targets.MotionRtv == Address(0x2222)
                && targets.DepthDsv == Address(0x3333),
            "logical target snapshot uses mapped physical slots");
        Expect(targets.Width == 0 && targets.Height == 0, "borrowed view resolver does not invent dimensions");
        Expect(!EngineFrameReader::ResolveTargets(nullptr, &manager).HasSceneColor
                && !EngineFrameReader::ResolveTargets(&renderer, nullptr).HasDepth,
            "null engine pointers return empty target snapshot");
    }

    ULONG RefCount(IUnknown* value)
    {
        value->AddRef();
        return value->Release();
    }

    struct WarpTargets
    {
        ComPtr<ID3D11Texture2D> SceneTexture;
        ComPtr<ID3D11Texture2D> MotionTexture;
        ComPtr<ID3D11Texture2D> DepthTexture;
        ComPtr<ID3D11RenderTargetView> Scene;
        ComPtr<ID3D11RenderTargetView> Motion;
        ComPtr<ID3D11DepthStencilView> Depth;

        bool CreateTexture(
            ID3D11Device* device,
            std::uint32_t width,
            std::uint32_t height,
            DXGI_FORMAT format,
            UINT bind,
            ComPtr<ID3D11Texture2D>& texture)
        {
            D3D11_TEXTURE2D_DESC description{};
            description.Width = width;
            description.Height = height;
            description.MipLevels = 1;
            description.ArraySize = 1;
            description.Format = format;
            description.SampleDesc.Count = 1;
            description.Usage = D3D11_USAGE_DEFAULT;
            description.BindFlags = bind;
            return SUCCEEDED(device->CreateTexture2D(&description, nullptr, texture.GetAddressOf()));
        }

        bool Init(ID3D11Device* device, std::uint32_t width, std::uint32_t height)
        {
            if (!CreateTexture(device, width, height, DXGI_FORMAT_R11G11B10_FLOAT, D3D11_BIND_RENDER_TARGET, SceneTexture)
                || !CreateTexture(device, width, height, DXGI_FORMAT_R16G16_FLOAT, D3D11_BIND_RENDER_TARGET, MotionTexture)
                || !CreateTexture(device, width, height, DXGI_FORMAT_R24G8_TYPELESS, D3D11_BIND_DEPTH_STENCIL, DepthTexture)
                || FAILED(device->CreateRenderTargetView(SceneTexture.Get(), nullptr, Scene.GetAddressOf()))
                || FAILED(device->CreateRenderTargetView(MotionTexture.Get(), nullptr, Motion.GetAddressOf())))
            {
                return false;
            }
            D3D11_DEPTH_STENCIL_VIEW_DESC depthDescription{};
            depthDescription.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
            depthDescription.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
            return SUCCEEDED(device->CreateDepthStencilView(DepthTexture.Get(), &depthDescription, Depth.GetAddressOf()));
        }

        [[nodiscard]] RenderTargetSnapshot Snapshot() const noexcept
        {
            RenderTargetSnapshot targets{};
            targets.SceneColorRtv = Scene.Get();
            targets.MotionRtv = Motion.Get();
            targets.DepthDsv = Depth.Get();
            targets.HasSceneColor = true;
            targets.HasMotion = true;
            targets.HasDepth = true;
            return targets;
        }
    };

    void TestRealWarpDescriptionsAndEndToEndRefresh()
    {
        ++g_cases;
        ComPtr<ID3D11Device> device;
        ComPtr<ID3D11DeviceContext> context;
        if (FAILED(D3D11CreateDevice(
                nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
                device.GetAddressOf(), nullptr, context.GetAddressOf())))
        {
            Expect(false, "WARP device creation");
            return;
        }
        constexpr std::uint32_t width = 64;
        constexpr std::uint32_t height = 32;
        WarpTargets views;
        Expect(views.Init(device.Get(), width, height), "real WARP scene/motion/depth targets created");
        const auto snapshot = views.Snapshot();
        const auto sceneRefs = RefCount(views.SceneTexture.Get());
        const auto motionRefs = RefCount(views.MotionTexture.Get());
        const auto depthRefs = RefCount(views.DepthTexture.Get());
        const auto sceneViewRefs = RefCount(views.Scene.Get());
        const auto motionViewRefs = RefCount(views.Motion.Get());
        const auto depthViewRefs = RefCount(views.Depth.Get());

        const auto descriptions = PostUpscaleFrameReader::DescribeTargets(snapshot);
        Expect(descriptions.SceneColor.Valid && descriptions.SceneColor.Width == width
                && descriptions.SceneColor.Height == height
                && descriptions.SceneColor.Format == DXGI_FORMAT_R11G11B10_FLOAT,
            "real scene allocation description");
        Expect(descriptions.Motion.Valid && descriptions.Motion.Width == width
                && descriptions.Motion.Height == height && descriptions.Motion.Format == DXGI_FORMAT_R16G16_FLOAT,
            "real motion allocation description");
        Expect(descriptions.Depth.Valid && descriptions.Depth.Width == width
                && descriptions.Depth.Height == height && descriptions.Depth.Format == DXGI_FORMAT_R24G8_TYPELESS,
            "real depth allocation description");
        Expect(RefCount(views.SceneTexture.Get()) == sceneRefs && RefCount(views.MotionTexture.Get()) == motionRefs
                && RefCount(views.DepthTexture.Get()) == depthRefs,
            "description lookup balances texture references");
        Expect(RefCount(views.Scene.Get()) == sceneViewRefs && RefCount(views.Motion.Get()) == motionViewRefs
                && RefCount(views.Depth.Get()) == depthViewRefs,
            "description lookup balances view references");

        const auto empty = PostUpscaleFrameReader::DescribeTargets(RenderTargetSnapshot{});
        Expect(!empty.SceneColor.Valid && !empty.Motion.Valid && !empty.Depth.Valid,
            "missing views produce invalid descriptions");

        RE::BSGraphics::RendererData renderer{};
        RE::BSGraphics::RenderTargetManager manager{};
        manager.renderTargetIDs[EngineFrameReader::SceneColorLogicalId] = 7;
        manager.renderTargetIDs[EngineFrameReader::MotionLogicalId] = 40;
        manager.depthStencilTargetIDs[EngineFrameReader::DepthLogicalId] = 5;
        renderer.renderTargets[7].rtView = reinterpret_cast<REX::W32::ID3D11RenderTargetView*>(views.Scene.Get());
        renderer.renderTargets[40].rtView = reinterpret_cast<REX::W32::ID3D11RenderTargetView*>(views.Motion.Get());
        renderer.depthStencilTargets[5].dsView[0] = reinterpret_cast<REX::W32::ID3D11DepthStencilView*>(views.Depth.Get());
        PostUpscaleLiveState live{ 77, width, height, 1.0F, 1.0F };
        const EngineFrame cached = MakeFrame(width / 2, height / 2);
        const auto output = PostUpscaleFrameReader::Refresh(cached, 77, live, &renderer, &manager);
        Expect(output.Succeeded() && output.Selection.Mode == PostUpscaleResolutionMode::OutputSize
                && output.Frame.Targets.Width == width && output.Frame.Targets.Height == height,
            "end-to-end WARP logical resolve/description/output refresh");
        Expect(output.Frame.Targets.SceneColorRtv == views.Scene.Get()
                && output.Frame.Targets.MotionRtv == views.Motion.Get()
                && output.Frame.Targets.DepthDsv == views.Depth.Get()
                && output.Frame.Sequence == cached.Sequence,
            "end-to-end refresh uses actual borrowed views and preserves sequence");

        live.DynamicWidthRatio = 0.5F;
        live.DynamicHeightRatio = 0.5F;
        const auto fallback = PostUpscaleFrameReader::Refresh(cached, 77, live, &renderer, &manager);
        Expect(fallback.Succeeded() && fallback.Selection.Mode == PostUpscaleResolutionMode::RenderSizeFallback
                && fallback.Frame.Targets.Width == width / 2 && fallback.Frame.Targets.Height == height / 2
                && fallback.Frame.Viewport == cached.Viewport,
            "end-to-end WARP scaled fallback refresh");
        Expect(RefCount(views.SceneTexture.Get()) == sceneRefs && RefCount(views.MotionTexture.Get()) == motionRefs
                && RefCount(views.DepthTexture.Get()) == depthRefs,
            "end-to-end refresh leaves texture refcounts balanced");

        renderer.renderTargets[7].rtView = nullptr;
        Expect(PostUpscaleFrameReader::Refresh(cached, 77, live, &renderer, &manager).Status
                == PostUpscaleRefreshStatus::InvalidResolution,
            "missing re-resolved real scene view fails closed");
        context->Flush();
    }
}

int main()
{
    TestPendingExactlyOnceAndLifetime();
    TestPendingAllocationLoop();
    TestOutputAndFallbackResolution();
    TestResolutionFailureMatrix();
    TestLiveStateAndInjectedRefresh();
    TestLogicalTargetSnapshot();
    TestRealWarpDescriptionsAndEndToEndRefresh();

    std::cout << "PostUpscaleFrameTests cases=" << g_cases
              << " checks=" << g_checks << " failures=" << g_failures << '\n';
    if (g_failures != 0)
    {
        std::cout << "PostUpscaleFrameTests FAILED\n";
        return 1;
    }
    std::cout << "PASS: PostUpscaleFrameTests\n";
    return 0;
}
