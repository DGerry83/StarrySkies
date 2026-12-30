#include <F4SE/Impl/PCH.hpp>

#include "Infrastructure/F4SE/EngineFrameReader.h"
#include "Infrastructure/F4SE/RuntimeSupport.h"
#include "Infrastructure/F4SE/StarRenderHook.h"

#include <F4SE/API.hpp>
#include <RE/B/BSGeometry.hpp>
#include <RE/B/BSGraphics_DepthStencilTarget.hpp>
#include <RE/B/BSGraphics_RenderTarget.hpp>
#include <RE/B/BSGraphics_RenderTargetData.hpp>
#include <RE/B/BSGraphics_RendererData.hpp>
#include <RE/B/BSGraphics_RendererShadowState.hpp>
#include <RE/B/BSGraphics_ViewData.hpp>
#include <RE/N/NiAVObject.hpp>
#include <RE/N/NiMatrix3.hpp>
#include <RE/N/NiTransform.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <type_traits>

namespace
{
    using RE::BSGraphics::DepthStencilTarget;
    using RE::BSGraphics::RenderTarget;
    using RE::BSGraphics::RenderTargetManager;
    using RE::BSGraphics::RendererData;
    using RE::BSGraphics::RendererShadowState;
    using RE::BSGraphics::ViewData;
    using StarrySkies::EngineFrame;
    using StarrySkies::EngineFrameReader;
    using StarrySkies::SkyTransformSnapshot;

    static_assert(offsetof(RE::NiAVObject, world) == 0x70);
    static_assert(offsetof(RE::NiAVObject, previousWorld) == 0xC0);
    static_assert(std::is_base_of_v<RE::NiAVObject, RE::BSGeometry>);
    static_assert(sizeof(RE::NiTransform) == 0x40);
    static_assert(offsetof(RE::NiTransform, rotation) == 0x00);
    static_assert(offsetof(RE::NiTransform, translation) == 0x30);
    static_assert(offsetof(RE::NiTransform, scale) == 0x3C);
    static_assert(sizeof(RE::NiMatrix3) == 0x30);
    static_assert(sizeof(RE::NiPoint4) == 0x10);
    static_assert(offsetof(RE::NiPoint4, x) == 0x00);
    static_assert(offsetof(RE::NiPoint4, y) == 0x04);
    static_assert(offsetof(RE::NiPoint4, z) == 0x08);
    static_assert(offsetof(RE::NiPoint4, w) == 0x0C);

    struct OgRendererContext
    {
        std::array<std::byte, 0x1B70> Prefix;
        RendererShadowState ShadowState;
    };

    static_assert(offsetof(OgRendererContext, ShadowState) == 0x1B70);
    static_assert(offsetof(OgRendererContext, ShadowState) + offsetof(RendererShadowState, cameraData) +
        offsetof(ViewData, projMat) == 0x22D0);
    static_assert(offsetof(RendererData, device) == 0x048);
    static_assert(offsetof(RendererData, context) == 0x050);
    static_assert(offsetof(RendererData, renderTargets) == 0xA58);
    static_assert(offsetof(RendererData, depthStencilTargets) == 0x1D48);

    static_assert(offsetof(RendererShadowState, viewport) == 0x90);
    static_assert(offsetof(RendererShadowState, cameraData) == 0x6D0);
    static_assert(offsetof(ViewData, projMat) == 0x90);
    static_assert(offsetof(ViewData, viewProjMat) - offsetof(ViewData, projMat) == 0x40);

    static_assert(offsetof(RenderTargetManager, renderTargetIDs) == 0xDC4);
    static_assert(offsetof(RenderTargetManager, depthStencilTargetIDs) == 0xF54);
    static_assert(offsetof(RenderTarget, rtView) == 0x10);
    static_assert(offsetof(DepthStencilTarget, dsView) == 0x08);
    static_assert(sizeof(RenderTarget) == 0x30);
    static_assert(sizeof(DepthStencilTarget) == 0x98);

    const RendererShadowState* GetOgShadowState() noexcept
    {
        static const auto context = REL::Relocation<OgRendererContext**>{
            F4SE::CreateVariantId(33539, 2704428, 2704428)
        };
        const OgRendererContext* const value = *context;
        return value != nullptr ? &value->ShadowState : nullptr;
    }

    void CopyRawTransform(const void* geometry, std::size_t offset, SkyTransformSnapshot& out) noexcept
    {
        std::array<float, 16> raw{};
        std::memcpy(raw.data(), static_cast<const std::byte*>(geometry) + offset, sizeof(raw));
        for (std::size_t row = 0; row < 3; ++row)
        {
            for (std::size_t col = 0; col < 4; ++col)
            {
                out.RotationRows[row][col] = raw[row * 4 + col];
            }
        }
        out.Translation = { raw[12], raw[13], raw[14] };
        out.Scale = raw[15];
    }
}

namespace StarrySkies
{

EngineFrame EngineFrameReader::Read(const StarRenderPassContext& context) noexcept
{
    if (!StarRenderHook::IsEligiblePass(context))
    {
        EngineFrame frame{};
        frame.Sequence = context.FrameSequence;
        return frame;
    }

    const RendererData* const rendererData = RendererData::GetSingleton();
    const RenderTargetManager* const renderTargetManager = &RenderTargetManager::GetSingleton();
    return Read(context, rendererData, renderTargetManager, GetOgShadowState(),
        StarrySkies::RuntimeSupport::Evaluate(F4SE::GetRuntimeVersion()).Family == StarrySkies::RuntimeFamily::AE);
}

EngineFrame EngineFrameReader::Read(
    const StarRenderPassContext& context,
    const RendererData* rendererData,
    const RenderTargetManager* renderTargetManager,
    const RendererShadowState* shadowState,
    bool aeTargetMap) noexcept
{
    EngineFrame frame{};
    frame.Sequence = context.FrameSequence;
    if (!StarRenderHook::IsEligiblePass(context))
    {
        return frame;
    }

    CopyRawTransform(context.Geometry, WorldTransformOffset, frame.CurrentSkyTransform);
    CopyRawTransform(context.Geometry, PreviousWorldTransformOffset, frame.PreviousSkyTransform);
    frame.HasTransforms = true;
    std::memcpy(
        frame.SkyColorFade.data(),
        static_cast<const std::byte*>(context.Property) + PropertyColorFadeOffset,
        frame.SkyColorFade.size() * sizeof(float));

    if (shadowState != nullptr)
    {
        for (std::size_t row = 0; row < 4; ++row)
        {
            std::memcpy(frame.CameraProjection.Values.data() + row * 4, &shadowState->cameraData.projMat[row], 16);
            std::memcpy(frame.CurrentViewProjection.Values.data() + row * 4,
                &shadowState->cameraData.viewProjUnjittered[row], 16);
            std::memcpy(frame.PreviousViewProjection.Values.data() + row * 4,
                &shadowState->cameraData.previousViewProjUnjittered[row], 16);
        }
        std::memcpy(&frame.CameraForward, &shadowState->cameraData.viewDir, sizeof(frame.CameraForward));
        std::memcpy(&frame.CameraRight, &shadowState->cameraData.viewRight, sizeof(frame.CameraRight));
        std::memcpy(&frame.CameraUp, &shadowState->cameraData.viewUp, sizeof(frame.CameraUp));
        frame.HasProjection = true;

        const auto& viewport = shadowState->viewport;
        frame.Viewport = ViewportSnapshot{
            viewport.topLeftX,
            viewport.topLeftY,
            viewport.width,
            viewport.height,
            viewport.minDepth,
            viewport.maxDepth
        };
        constexpr float kMaxUint32Exclusive = 4294967296.0F;
        const bool validWidth = std::isfinite(viewport.width) && viewport.width > 0.0F
            && viewport.width < kMaxUint32Exclusive;
        const bool validHeight = std::isfinite(viewport.height) && viewport.height > 0.0F
            && viewport.height < kMaxUint32Exclusive;
        const bool validDepth = std::isfinite(viewport.minDepth) && std::isfinite(viewport.maxDepth);
        frame.HasViewport = validWidth && validHeight && validDepth;
        if (frame.HasViewport)
        {
            frame.Targets.Width = static_cast<std::uint32_t>(viewport.width);
            frame.Targets.Height = static_cast<std::uint32_t>(viewport.height);
        }
    }

    if (rendererData != nullptr && renderTargetManager != nullptr)
    {
        const std::uint32_t width = frame.Targets.Width;
        const std::uint32_t height = frame.Targets.Height;
        frame.Targets = ResolveTargets(rendererData, renderTargetManager, aeTargetMap);
        frame.Targets.Width = width;
        frame.Targets.Height = height;
    }

    frame.IsValid = frame.HasTransforms
        && frame.HasProjection
        && frame.HasViewport
        && frame.Targets.HasSceneColor
        && frame.Targets.HasMotion
        && frame.Targets.HasDepth
        && std::ranges::all_of(frame.SkyColorFade, [](float value) { return std::isfinite(value); });
    return frame;
}

RenderTargetSnapshot EngineFrameReader::ResolveTargets(
    const RendererData* rendererData,
    const RenderTargetManager* renderTargetManager,
    bool aeTargetMap) noexcept
{
    RenderTargetSnapshot targets{};
    if (rendererData == nullptr || renderTargetManager == nullptr)
    {
        return targets;
    }

    constexpr std::size_t aeRenderTargetIdsOffset = 0xDF4;
    constexpr std::size_t aeDepthStencilTargetIdsOffset = 0xF88;
    const auto* managerBytes = reinterpret_cast<const std::byte*>(renderTargetManager);
    const auto* renderTargetIds = aeTargetMap
        ? reinterpret_cast<const std::uint32_t*>(managerBytes + aeRenderTargetIdsOffset)
        : renderTargetManager->renderTargetIDs.data();
    const auto* depthStencilTargetIds = aeTargetMap
        ? reinterpret_cast<const std::uint32_t*>(managerBytes + aeDepthStencilTargetIdsOffset)
        : renderTargetManager->depthStencilTargetIDs.data();
    const std::size_t sceneSlot = ResolveTargetSlotIndex(
        renderTargetIds,
        renderTargetManager->renderTargetIDs.size(),
        SceneColorLogicalId,
        rendererData->renderTargets.size());
    if (sceneSlot != InvalidSlotIndex && rendererData->renderTargets[sceneSlot].rtView != nullptr)
    {
        targets.SceneColorRtv = rendererData->renderTargets[sceneSlot].rtView;
        targets.HasSceneColor = true;
    }

    const std::size_t motionSlot = ResolveTargetSlotIndex(
        renderTargetIds,
        renderTargetManager->renderTargetIDs.size(),
        MotionLogicalId,
        rendererData->renderTargets.size());
    if (motionSlot != InvalidSlotIndex && rendererData->renderTargets[motionSlot].rtView != nullptr)
    {
        targets.MotionRtv = rendererData->renderTargets[motionSlot].rtView;
        targets.HasMotion = true;
    }

    const std::size_t depthSlot = ResolveTargetSlotIndex(
        depthStencilTargetIds,
        renderTargetManager->depthStencilTargetIDs.size(),
        DepthLogicalId,
        rendererData->depthStencilTargets.size());
    if (depthSlot != InvalidSlotIndex && rendererData->depthStencilTargets[depthSlot].dsView[0] != nullptr)
    {
        targets.DepthDsv = rendererData->depthStencilTargets[depthSlot].dsView[0];
        targets.HasDepth = true;
    }
    return targets;
}

std::size_t EngineFrameReader::ResolveTargetSlotIndex(
    const std::uint32_t* slotIds,
    std::size_t slotCount,
    std::uint32_t logicalId,
    std::size_t targetCount) noexcept
{
    if (slotIds == nullptr || logicalId >= slotCount)
    {
        return InvalidSlotIndex;
    }
    const auto physicalSlot = static_cast<std::size_t>(slotIds[logicalId]);
    if (physicalSlot >= targetCount)
    {
        return InvalidSlotIndex;
    }
    return physicalSlot;
}

}
