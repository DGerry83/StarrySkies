#pragma once

#include "Application/Catalog/CatalogLoader.h"
#include "Application/Rendering/IRenderBackend.h"
#include "Application/Rendering/IRenderThread.h"
#include "Core/State/RendererState.h"

namespace StarrySkies
{
    // Coordinates one eligible star pass on the engine render thread.
    // C18 contract: uninstall/disable the star hook before calling Shutdown();
    // map Render().HasValue() (including valid-empty zero-draw) to Consumed and
    // any HasError() to RunOriginal once (non-eligible passes never call Render()).
    class RenderSession
    {
    public:
        RenderSession(IRenderBackend& backend, IRenderThread& renderThread) noexcept;
        ~RenderSession() = default;

        RenderSession(const RenderSession&) = delete;
        RenderSession& operator=(const RenderSession&) = delete;
        RenderSession(RenderSession&&) = delete;
        RenderSession& operator=(RenderSession&&) = delete;

        Result<Unit> PublishCatalogState(const CatalogLoadState& state);
        Result<Unit> PublishSettings(const RenderSettings& settings);
        Result<RenderMetrics> Render(const EngineFrame& frame);
        [[nodiscard]] RendererState GetState() const noexcept;
        [[nodiscard]] CatalogState GetCatalogStatus() const noexcept;
        DiagnosticsSnapshot ReadStatistics() const;
        Result<Unit> Shutdown();

    private:
        IRenderBackend* backend_;
        IRenderThread* renderThread_;
        CatalogLoadState catalogState_{};
        RenderSettings settings_{};
        RendererState state_{RendererState::Initializing};
        bool shutdown_{false};
    };
}
