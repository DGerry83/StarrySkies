#include "RenderSession.h"

#include "Core/Rendering/RenderSettingsValidator.h"

#include <utility>

namespace
{
    StarrySkies::Error MakeInvalidArgumentError(const char* message, const char* field)
    {
        StarrySkies::Error error;
        error.Code = StarrySkies::ErrorCode::InvalidArgument;
        error.Message = message;
        error.Field = field;
        return error;
    }
}

namespace StarrySkies
{
    RenderSession::RenderSession(IRenderBackend& backend, IRenderThread& renderThread) noexcept
        : backend_(&backend)
        , renderThread_(&renderThread)
    {
    }

    Result<Unit> RenderSession::PublishCatalogState(const CatalogLoadState& state)
    {
        const CatalogLoadState* const source = &state;
        return renderThread_->Invoke([this, source]() -> Result<Unit>
        {
            catalogState_ = *source;
            return Result<Unit>::Success(Unit{});
        });
    }

    Result<Unit> RenderSession::PublishSettings(const RenderSettings& settings)
    {
        const RenderSettings* const source = &settings;
        return renderThread_->Invoke([this, source]() -> Result<Unit>
        {
            settings_ = *source;
            return Result<Unit>::Success(Unit{});
        });
    }

    Result<RenderMetrics> RenderSession::Render(const EngineFrame& frame)
    {
        if (shutdown_)
        {
            state_ = RendererState::VanillaFallback;
            return Result<RenderMetrics>::Failure(
                MakeInvalidArgumentError("Render session is shut down", "session"));
        }
        if (!renderThread_->IsRenderThread())
        {
            state_ = RendererState::VanillaFallback;
            return Result<RenderMetrics>::Failure(
                MakeInvalidArgumentError("Render requires the render thread", "thread"));
        }
        if (!catalogState_.ActiveCatalog.has_value())
        {
            state_ = RendererState::VanillaFallback;
            return Result<RenderMetrics>::Failure(
                MakeInvalidArgumentError("No active catalog is available to render", "catalog"));
        }
        if (settings_.BloomMode != BloomMode::Game || !settings_.IsFinite()
            || !RenderSettingsValidator::Validate(settings_).IsValid())
        {
            state_ = RendererState::VanillaFallback;
            return Result<RenderMetrics>::Failure(
                MakeInvalidArgumentError("Render settings are invalid or not Game bloom", "settings"));
        }
        if (!frame.IsValid)
        {
            state_ = RendererState::VanillaFallback;
            return Result<RenderMetrics>::Failure(
                MakeInvalidArgumentError("Engine frame is marked invalid", "frame"));
        }

        Result<Unit> resizeResult = backend_->Resize(frame.Targets);
        if (resizeResult.HasError())
        {
            state_ = RendererState::VanillaFallback;
            return Result<RenderMetrics>::Failure(std::move(resizeResult.Error()));
        }

        Result<RenderMetrics> renderResult = backend_->Render(*catalogState_.ActiveCatalog, settings_, frame);
        if (renderResult.HasError())
        {
            state_ = RendererState::VanillaFallback;
            return Result<RenderMetrics>::Failure(std::move(renderResult.Error()));
        }

        state_ = RendererState::Active;
        return renderResult;
    }

    RendererState RenderSession::GetState() const noexcept
    {
        return state_;
    }

    CatalogState RenderSession::GetCatalogStatus() const noexcept
    {
        return catalogState_.Status;
    }

    DiagnosticsSnapshot RenderSession::ReadStatistics() const
    {
        return backend_->ReadStatistics();
    }

    Result<Unit> RenderSession::Shutdown()
    {
        if (shutdown_)
        {
            return Result<Unit>::Success(Unit{});
        }
        Result<Unit> shutdownResult = backend_->Shutdown();
        state_ = RendererState::VanillaFallback;
        shutdown_ = true;
        return shutdownResult;
    }
}
