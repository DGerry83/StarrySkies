#pragma once

#include "Application/Persistence/Result.h"
#include "Application/Rendering/RenderFrame.h"
#include "Core/Catalog/Catalog.h"
#include "Core/Rendering/RenderSettings.h"

#include <cstdint>

namespace StarrySkies
{
    struct RenderMetrics
    {
        std::uint64_t FrameSequence = 0;
        std::uint32_t CatalogStarCount = 0;
        std::uint32_t DrawnInstanceCount = 0;
        std::uint32_t TargetWidth = 0;
        std::uint32_t TargetHeight = 0;
        bool DidDraw = false;
        bool UploadedCatalogThisCall = false;

        bool operator==(const RenderMetrics&) const = default;
    };

    struct DiagnosticsSnapshot
    {
        std::uint64_t FrameSequence = 0;
        float StarSplatGpuTimeMs = 0.0F;
        float HookCpuTimeMs = 0.0F;
        bool StarSplatGpuTimeValid = false;
        bool HookCpuTimeValid = false;
        std::uint32_t CatalogStarCount = 0;
        std::uint32_t VisibleStarCount = 0;
        bool VisibleStarCountValid = false;
        std::uint32_t TargetWidth = 0;
        std::uint32_t TargetHeight = 0;
        bool TargetDimensionsValid = false;
        bool CommunityShadersObserved = false;
        bool UpscalerObserved = false;
        bool DeviceLost = false;
        std::int64_t LastPlatformCode = 0;
        bool LastPlatformCodeValid = false;

        bool operator==(const DiagnosticsSnapshot&) const = default;
    };

    class IRenderBackend
    {
    public:
        virtual ~IRenderBackend() = default;

        virtual Result<Unit> UploadCatalog(const Catalog& catalog) = 0;
        virtual Result<Unit> Resize(const RenderTargetSnapshot& targetSnapshot) = 0;
        virtual Result<RenderMetrics> Render(
            const Catalog& catalog,
            const RenderSettings& settings,
            const EngineFrame& engineFrame) = 0;
        virtual DiagnosticsSnapshot ReadStatistics() const = 0;
        virtual Result<Unit> Shutdown() = 0;
    };
}
