#include <F4SE/Impl/PCH.hpp>

#include "Infrastructure/F4SE/PostUpscaleFrameReader.h"

#include "Infrastructure/F4SE/EngineFrameReader.h"
#include "Infrastructure/F4SE/RuntimeSupport.h"

#include <d3d11.h>
#include <F4SE/API.hpp>
#include <RE/B/BSGraphics_RenderTargetData.hpp>
#include <RE/B/BSGraphics_RendererData.hpp>
#include <RE/B/BSGraphics_State.hpp>

#include <limits>

namespace
{
    using StarrySkies::PostUpscaleTargetAllocation;

    static_assert(StarrySkies::PostUpscaleResolutionPolicy::SceneColorFormat == DXGI_FORMAT_R11G11B10_FLOAT);
    static_assert(StarrySkies::PostUpscaleResolutionPolicy::MotionFormat == DXGI_FORMAT_R16G16_FLOAT);

    void DescribeView(const void* viewAddress, PostUpscaleTargetAllocation& allocation) noexcept
    {
        allocation = {};
        if (viewAddress == nullptr)
        {
            return;
        }
        auto* const view = reinterpret_cast<ID3D11View*>(const_cast<void*>(viewAddress));
        ID3D11Resource* resource = nullptr;
        view->GetResource(&resource);
        if (resource == nullptr)
        {
            return;
        }
        ID3D11Texture2D* texture = nullptr;
        const HRESULT queried = resource->QueryInterface(IID_PPV_ARGS(&texture));
        resource->Release();
        if (FAILED(queried))
        {
            if (texture != nullptr)
            {
                texture->Release();
            }
            return;
        }
        if (texture == nullptr)
        {
            return;
        }
        D3D11_TEXTURE2D_DESC description{};
        texture->GetDesc(&description);
        texture->Release();
        allocation.Width = description.Width;
        allocation.Height = description.Height;
        allocation.Format = static_cast<std::uint32_t>(description.Format);
        allocation.Valid = description.Width != 0 && description.Height != 0
            && description.MipLevels != 0 && description.ArraySize != 0;
    }
}

namespace StarrySkies
{
    std::uint32_t PostUpscaleFrameReader::ReadEngineFrameCount(
        const RE::BSGraphics::State* state) noexcept
    {
        return state != nullptr ? state->frameCount : 0;
    }

    std::uint32_t PostUpscaleFrameReader::ReadCurrentEngineFrameCount() noexcept
    {
        return ReadEngineFrameCount(&RE::BSGraphics::State::GetSingleton());
    }

    PostUpscaleLiveState PostUpscaleFrameReader::ReadLiveState(
        const RE::BSGraphics::State* state,
        const RE::BSGraphics::RenderTargetManager* renderTargetManager) noexcept
    {
        PostUpscaleLiveState live{};
        if (state != nullptr)
        {
            live.EngineFrameId = state->frameCount;
            live.OutputWidth = state->screenWidth;
            live.OutputHeight = state->screenHeight;
        }
        if (renderTargetManager != nullptr)
        {
            live.DynamicWidthRatio = static_cast<float>(renderTargetManager->dynamicWidthRatio);
            live.DynamicHeightRatio = static_cast<float>(renderTargetManager->dynamicHeightRatio);
        }
        else
        {
            live.DynamicWidthRatio = std::numeric_limits<float>::quiet_NaN();
            live.DynamicHeightRatio = std::numeric_limits<float>::quiet_NaN();
        }
        return live;
    }

    PostUpscaleLiveState PostUpscaleFrameReader::ReadCurrentLiveState() noexcept
    {
        return ReadLiveState(
            &RE::BSGraphics::State::GetSingleton(),
            &RE::BSGraphics::RenderTargetManager::GetSingleton());
    }

    PostUpscaleTargetAllocations PostUpscaleFrameReader::DescribeTargets(
        const RenderTargetSnapshot& targets) noexcept
    {
        PostUpscaleTargetAllocations allocations{};
        if (targets.HasSceneColor)
        {
            DescribeView(targets.SceneColorRtv, allocations.SceneColor);
        }
        if (targets.HasMotion)
        {
            DescribeView(targets.MotionRtv, allocations.Motion);
        }
        if (targets.HasDepth)
        {
            DescribeView(targets.DepthDsv, allocations.Depth);
        }
        return allocations;
    }

    PostUpscaleRefreshResult PostUpscaleFrameReader::Refresh(
        const EngineFrame& pendingFrame,
        std::uint32_t expectedEngineFrameId,
        const PostUpscaleLiveState& live,
        const RenderTargetSnapshot& targets,
        const PostUpscaleTargetAllocations& allocations) noexcept
    {
        PostUpscaleRefreshResult result{};
        result.Live = live;
        result.Allocations = allocations;
        if (expectedEngineFrameId == 0 || live.EngineFrameId == 0
            || live.EngineFrameId != expectedEngineFrameId)
        {
            result.Status = PostUpscaleRefreshStatus::StaleFrame;
            return result;
        }

        PostUpscaleResolutionInput input{};
        input.CachedFrame = pendingFrame;
        input.OutputWidth = live.OutputWidth;
        input.OutputHeight = live.OutputHeight;
        input.DynamicWidthRatio = live.DynamicWidthRatio;
        input.DynamicHeightRatio = live.DynamicHeightRatio;
        input.Allocations = allocations;
        result.Selection = PostUpscaleResolutionPolicy::Select(input);
        if (!result.Selection.Succeeded())
        {
            result.Status = PostUpscaleRefreshStatus::InvalidResolution;
            return result;
        }
        result.Frame = pendingFrame;
        if (!PostUpscaleResolutionPolicy::Apply(result.Frame, result.Selection, targets))
        {
            result.Status = PostUpscaleRefreshStatus::InvalidTargets;
            return result;
        }
        result.Status = PostUpscaleRefreshStatus::Success;
        return result;
    }

    PostUpscaleRefreshResult PostUpscaleFrameReader::Refresh(
        const EngineFrame& pendingFrame,
        std::uint32_t expectedEngineFrameId,
        const PostUpscaleLiveState& live,
        const RE::BSGraphics::RendererData* rendererData,
        const RE::BSGraphics::RenderTargetManager* renderTargetManager,
        bool aeTargetMap) noexcept
    {
        const RenderTargetSnapshot targets = EngineFrameReader::ResolveTargets(
            rendererData,
            renderTargetManager,
            aeTargetMap);
        const PostUpscaleTargetAllocations allocations = DescribeTargets(targets);
        return Refresh(pendingFrame, expectedEngineFrameId, live, targets, allocations);
    }

    PostUpscaleRefreshResult PostUpscaleFrameReader::Refresh(
        const EngineFrame& pendingFrame,
        std::uint32_t expectedEngineFrameId) noexcept
    {
        const auto support = RuntimeSupport::Evaluate(F4SE::GetRuntimeVersion());
        if (support.Family != RuntimeFamily::OG)
        {
            PostUpscaleRefreshResult result{};
            result.Status = PostUpscaleRefreshStatus::UnsupportedRuntime;
            return result;
        }
        const auto* const rendererData = RE::BSGraphics::RendererData::GetSingleton();
        const auto* const renderTargetManager = &RE::BSGraphics::RenderTargetManager::GetSingleton();
        const PostUpscaleLiveState live = ReadLiveState(
            &RE::BSGraphics::State::GetSingleton(),
            renderTargetManager);
        return Refresh(
            pendingFrame,
            expectedEngineFrameId,
            live,
            rendererData,
            renderTargetManager,
            false);
    }
}
