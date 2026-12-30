#include <F4SE/Impl/PCH.hpp>

#include "Composition.h"

#include "AppConfig.h"
#include "Application/Catalog/CatalogLoader.h"
#include "Application/Diagnostics/DiagnosticsService.h"
#include "Application/Presentation/CatalogBrowserPresenter.h"
#include "Application/Presentation/GeneratorPresenter.h"
#include "Application/Presentation/RenderingPresenter.h"
#include "Application/Rendering/RenderSession.h"
#include "Application/Settings/SettingsService.h"
#include "Core/Rendering/SiderealSky.h"
#include "Infrastructure/Catalog/StrcCatalogRepository.h"
#include "Infrastructure/Diagnostics/AlignmentCapture.h"
#include "Infrastructure/Diagnostics/FileLogger.h"
#include "Infrastructure/Generation/StandardGenerationExecutor.h"
#include "Infrastructure/F4SE/AlignmentRuntime.h"
#include "Infrastructure/F4SE/CelestialCompositionBridge.h"
#include "Infrastructure/F4SE/EngineFrameReader.h"
#include "Infrastructure/F4SE/PostUpscaleRenderHook.h"
#include "Infrastructure/F4SE/PostUpscaleFrameReader.h"
#include "Infrastructure/F4SE/PostUpscaleRenderCoordinator.h"
#include "Infrastructure/F4SE/RuntimeSupport.h"
#include "Infrastructure/F4SE/SiderealSkyAdapter.h"
#include "Infrastructure/F4SE/StarRenderHook.h"
#include "Infrastructure/Persistence/AtomicFileWriter.h"
#include "Infrastructure/Persistence/JsonRecipeRepository.h"
#include "Infrastructure/Persistence/JsonSettingsRepository.h"
#include "Infrastructure/Persistence/MonotonicClock.h"
#include "Infrastructure/Persistence/SettingsSaveWorker.h"
#include "Infrastructure/Persistence/WindowsFileSystem.h"
#include "Infrastructure/Rendering/AlignmentImageCapture.h"
#include "Infrastructure/Rendering/CatalogPreviewHandoff.h"
#include "Infrastructure/Rendering/D3D11SmoothBloomPipeline.h"
#include "Infrastructure/Rendering/D3D11StarRenderer.h"
#include "Infrastructure/UI/DmuiCatalogView.h"
#include "Infrastructure/UI/DmuiGeneratorView.h"
#include "Infrastructure/UI/DmuiHostBridge.h"
#include "Infrastructure/UI/DmuiRenderingView.h"

#include <F4SE/API.hpp>
#include <RE/B/BSGraphics_RendererData.hpp>
#include <RE/B/BSGraphics_RenderTargetData.hpp>
#include <RE/C/Calendar.hpp>
#include <RE/I/ImageSpaceManager.hpp>
#include <REX/Log.hpp>

#include <StarSplatPixel.fxc.h>
#include <StarSplatVert.fxc.h>
#include <SmoothFullscreenVert.fxc.h>
#include <SmoothDownsample.fxc.h>
#include <SmoothUpsample.fxc.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <utility>

namespace
{
    struct PassThroughDiagnostics
    {
        bool FrameReported = false;
    };

    StarrySkies::HookRenderThread g_renderThread{};
    std::atomic_bool g_diagnosticLogging{false};

    bool DiagnosticLoggingEnabled() noexcept
    {
        return g_diagnosticLogging.load(std::memory_order_relaxed);
    }

    void SetDiagnosticLoggingRuntime(bool enabled) noexcept
    {
        g_diagnosticLogging.store(enabled, std::memory_order_relaxed);
    }

    StarrySkies::PostUpscaleRenderCoordinator g_postUpscaleCoordinator{};
    StarrySkies::CelestialCompositionApi g_celestialCompositionApi{};
    bool g_celestialCompositionAttempted = false;
    bool g_celestialCompositionRegistered = false;
    bool g_postUpscaleCallbackRegistered = false;
    bool g_communityShadersObserved = false;

    void RenderCelestialComposition(
        const StarrySkies::CsCelestialCompositionFrame* frame,
        void*) noexcept;

    void TryRegisterCelestialComposition() noexcept
    {
        if (g_celestialCompositionAttempted || g_celestialCompositionRegistered
            || GetModuleHandleW(L"FO4CommunityShaders.dll") == nullptr)
        {
            return;
        }
        g_celestialCompositionAttempted = true;
        g_celestialCompositionApi = StarrySkies::ResolveCelestialCompositionApi();
        if (!g_celestialCompositionApi.IsValid())
        {
            REX::LogInformation("[Celestial] compatible CS callback exports unavailable; upscaled frames use immediate rendering");
            return;
        }
        g_celestialCompositionRegistered = StarrySkies::RegisterCelestialComposition(
            g_celestialCompositionApi,
            &RenderCelestialComposition,
            nullptr);
        if (g_celestialCompositionRegistered)
        {
            REX::LogInformation("[Celestial] registered CS cloud-transmittance callback version={}",
                StarrySkies::CsCelestialCompositionApiVersion);
        }
        else
        {
            REX::LogWarning("[Celestial] CS callback registration failed; upscaled frames use immediate rendering");
        }
    }

    struct PostUpscaleTransitionKey
    {
        StarrySkies::PostUpscaleResolutionMode Mode = StarrySkies::PostUpscaleResolutionMode::None;
        std::uint32_t CachedWidth = 0;
        std::uint32_t CachedHeight = 0;
        std::uint32_t OutputWidth = 0;
        std::uint32_t OutputHeight = 0;

        bool operator==(const PostUpscaleTransitionKey&) const noexcept = default;
    };

    struct PostUpscaleIntegrationDiagnostics
    {
        bool ScheduleReported = false;
        bool RatioMismatchPassReported = false;
        bool PostSeamPassReported = false;
        bool FailureReported = false;
        std::uint32_t StaleReportCount = 0;
        std::uint32_t TransitionReportCount = 0;
        PostUpscaleTransitionKey LastTransition{};
    };

    PostUpscaleIntegrationDiagnostics g_postUpscaleDiagnostics{};

    struct CatalogRuntime
    {
        CatalogRuntime(
            std::filesystem::path catalogRoot,
            std::filesystem::path diagnosticsPath,
            std::filesystem::path settingsRoot,
            StarrySkies::SettingsService& settings)
            : CatalogRoot(std::move(catalogRoot))
            , SettingsRoot(std::move(settingsRoot))
            , FileSystem({
                StarrySkies::ApprovedRoot{ CatalogRoot, StarrySkies::FileRootKind::BuiltIn, true },
                StarrySkies::ApprovedRoot{ SettingsRoot, StarrySkies::FileRootKind::Settings, false } })
            , Writer({
                StarrySkies::ApprovedRoot{ CatalogRoot, StarrySkies::FileRootKind::BuiltIn, true },
                StarrySkies::ApprovedRoot{ SettingsRoot, StarrySkies::FileRootKind::Settings, false } })
            , Repository(FileSystem, Writer)
            , Loader(Repository)
            , Logger(std::move(diagnosticsPath))
            , Diagnostics(Logger, Clock)
            , Settings(settings)
            , Session(Renderer, g_renderThread)
        {
        }

        std::filesystem::path CatalogRoot;
        std::filesystem::path SettingsRoot;
        StarrySkies::WindowsFileSystem FileSystem;
        StarrySkies::AtomicFileWriter Writer;
        StarrySkies::StrcCatalogRepository Repository;
        StarrySkies::CatalogLoader Loader;
        StarrySkies::FileLogger Logger;
        StarrySkies::MonotonicClock Clock;
        StarrySkies::DiagnosticsService Diagnostics;
        StarrySkies::SettingsService& Settings;
        StarrySkies::D3D11StarRenderer Renderer;
        StarrySkies::D3D11SmoothBloomPipeline SmoothBloom;
        StarrySkies::RenderSession Session;
        StarrySkies::CatalogLoadState PublishedCatalogState;
        StarrySkies::EngineFrame LastStarFrame;
        ID3D11ShaderResourceView* BloomFinalSrv = nullptr;
        bool BloomSettingsReported = false;
        bool RenderSettingsPublished = false;
        bool PublicationAttempted = false;
        bool SuccessReported = false;
        bool FailureReported = false;
    };

    StarrySkies::Result<StarrySkies::Unit> PublishRenderSettings(
        const StarrySkies::RenderSettings& settings);
    StarrySkies::Result<std::filesystem::path> CaptureAlignmentReference();

    struct UiRuntime
    {
        explicit UiRuntime(std::filesystem::path settingsRoot)
            : SettingsRoot(std::move(settingsRoot))
            , FileSystem({
                StarrySkies::ApprovedRoot{ SettingsRoot, StarrySkies::FileRootKind::Settings, false } })
            , Writer({
                StarrySkies::ApprovedRoot{ SettingsRoot, StarrySkies::FileRootKind::Settings, false } })
            , SettingsRepository(FileSystem, Writer)
            , Settings(SettingsRepository, Clock)
            , Presenter(Settings, &PublishRenderSettings, &Bridge, &CaptureAlignmentReference, &SetDiagnosticLoggingRuntime)
            , View(Presenter, Bridge)
            , SaveWorker(Settings)
        {
        }

        std::filesystem::path SettingsRoot;
        StarrySkies::WindowsFileSystem FileSystem;
        StarrySkies::AtomicFileWriter Writer;
        StarrySkies::JsonSettingsRepository SettingsRepository;
        StarrySkies::MonotonicClock Clock;
        StarrySkies::SettingsService Settings;
        StarrySkies::DmuiHostBridge Bridge;
        StarrySkies::RenderingPresenter Presenter;
        StarrySkies::DmuiRenderingView View;
        StarrySkies::SettingsSaveWorker SaveWorker;
    };

    struct GeneratorRuntime
    {
        GeneratorRuntime(
            StarrySkies::SettingsService& settings,
            const StarrySkies::DmuiHostBridge& bridge,
            std::filesystem::path gameCatalogRoot,
            std::filesystem::path settingsRoot)
            : GameCatalogRoot(std::move(gameCatalogRoot))
            , UserCatalogRoot(settingsRoot / "Catalogs")
            , FileSystem({
                StarrySkies::ApprovedRoot{ GameCatalogRoot, StarrySkies::FileRootKind::BuiltIn, true },
                StarrySkies::ApprovedRoot{ UserCatalogRoot, StarrySkies::FileRootKind::UserCatalog, false },
                StarrySkies::ApprovedRoot{ settingsRoot, StarrySkies::FileRootKind::Settings, false } })
            , Writer({
                StarrySkies::ApprovedRoot{ GameCatalogRoot, StarrySkies::FileRootKind::BuiltIn, true },
                StarrySkies::ApprovedRoot{ UserCatalogRoot, StarrySkies::FileRootKind::UserCatalog, false },
                StarrySkies::ApprovedRoot{ settingsRoot, StarrySkies::FileRootKind::Settings, false } })
            , Repository(FileSystem, Writer)
            , RecipeRepository(FileSystem, Writer)
            , Saver(Repository, FileSystem, {
                StarrySkies::ApprovedRoot{ UserCatalogRoot, StarrySkies::FileRootKind::UserCatalog, false } })
            , Queue(Executor)
            , Presenter(
                settings,
                Queue,
                Repository,
                Saver,
                RecipeRepository,
                FileSystem,
                Preview,
                UserCatalogRoot,
                GameCatalogRoot,
                nullptr)
            , BrowserPresenter(Presenter)
            , CatalogView(BrowserPresenter, bridge)
            , GeneratorView(Presenter, bridge, UserCatalogRoot)
        {
        }

        std::filesystem::path GameCatalogRoot;
        std::filesystem::path UserCatalogRoot;
        StarrySkies::WindowsFileSystem FileSystem;
        StarrySkies::AtomicFileWriter Writer;
        StarrySkies::StrcCatalogRepository Repository;
        StarrySkies::JsonRecipeRepository RecipeRepository;
        StarrySkies::CatalogSaver Saver;
        StarrySkies::CatalogPreviewHandoff Preview;
        StarrySkies::StandardGenerationExecutor Executor;
        StarrySkies::GenerationJobQueue Queue;
        StarrySkies::GeneratorPresenter Presenter;
        StarrySkies::CatalogBrowserPresenter BrowserPresenter;
        StarrySkies::DmuiCatalogView CatalogView;
        StarrySkies::DmuiGeneratorView GeneratorView;
    };

    PassThroughDiagnostics g_diagnostics{};
    std::optional<CatalogRuntime> g_runtime{};
    std::optional<UiRuntime> g_ui{};
    std::optional<GeneratorRuntime> g_generator{};
    bool g_catalogInitializationAttempted = false;
    bool g_initialCatalogRequested = false;

    ID3D11DeviceContext* GetEngineContext() noexcept
    {
        const auto* rendererData = RE::BSGraphics::RendererData::GetSingleton();
        return rendererData != nullptr
            ? reinterpret_cast<ID3D11DeviceContext*>(rendererData->context)
            : nullptr;
    }

    ID3D11Device* GetEngineDevice() noexcept
    {
        const auto* rendererData = RE::BSGraphics::RendererData::GetSingleton();
        return rendererData != nullptr
            ? reinterpret_cast<ID3D11Device*>(rendererData->device)
            : nullptr;
    }

    ID3D11RenderTargetView* GetEngineRenderTarget(std::uint32_t logicalId) noexcept
    {
        const auto* rendererData = RE::BSGraphics::RendererData::GetSingleton();
        const auto* targetManager = &RE::BSGraphics::RenderTargetManager::GetSingleton();
        if (rendererData == nullptr || targetManager == nullptr)
        {
            return nullptr;
        }
        const auto* renderTargetIds = StarrySkies::RuntimeSupport::Evaluate(F4SE::GetRuntimeVersion()).Family == StarrySkies::RuntimeFamily::AE
            ? reinterpret_cast<const std::uint32_t*>(reinterpret_cast<const std::byte*>(targetManager) + 0xDF4)
            : targetManager->renderTargetIDs.data();
        const std::size_t slot = StarrySkies::EngineFrameReader::ResolveTargetSlotIndex(
            renderTargetIds, targetManager->renderTargetIDs.size(),
            logicalId, rendererData->renderTargets.size());
        if (slot == StarrySkies::EngineFrameReader::InvalidSlotIndex)
        {
            return nullptr;
        }
        return reinterpret_cast<ID3D11RenderTargetView*>(rendererData->renderTargets[slot].rtView);
    }

    std::filesystem::path GetCatalogRoot() noexcept
    {
        HMODULE module = nullptr;
        if (GetModuleHandleExW(
                GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR>(&StarrySkies::Composition::Initialize),
                &module) == 0)
        {
            return {};
        }
        std::array<wchar_t, MAX_PATH> modulePath{};
        const DWORD length = GetModuleFileNameW(
            module,
            modulePath.data(),
            static_cast<DWORD>(modulePath.size()));
        if (length == 0 || length >= modulePath.size())
        {
            return {};
        }
        return std::filesystem::path(modulePath.data()).parent_path().parent_path().parent_path()
            / "StarrySkies" / "Catalogs";
    }

    bool BoundTargetsMatch(const StarrySkies::EngineFrame& frame) noexcept
    {
        ID3D11DeviceContext* const deviceContext = GetEngineContext();
        if (deviceContext == nullptr)
        {
            return false;
        }

        std::array<ID3D11RenderTargetView*, D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT> views{};
        ID3D11DepthStencilView* depth = nullptr;
        deviceContext->OMGetRenderTargets(
            static_cast<UINT>(views.size()),
            views.data(),
            &depth);
        const bool matches = views[0] == frame.Targets.SceneColorRtv
            && views[1] == frame.Targets.MotionRtv
            && depth == frame.Targets.DepthDsv;
        for (auto*& view : views)
        {
            if (view != nullptr)
            {
                view->Release();
            }
        }
        if (depth != nullptr)
        {
            depth->Release();
        }
        return matches;
    }

    void ReportPostUpscaleDiagnostic(
        StarrySkies::PostUpscaleDiagnosticEvent event,
        std::uint64_t sequence,
        std::uintptr_t callerAddress,
        bool callerIsContinuation,
        bool callerInEngineText) noexcept
    {
        if (!DiagnosticLoggingEnabled())
        {
            return;
        }
        REX::LogInformation(
            "[PostUpscale] {} sequence={} thread={} caller=0x{:X} continuation={} engineText={}",
            event == StarrySkies::PostUpscaleDiagnosticEvent::FirstInvocation
                ? "first invocation"
                : "caller changed",
            sequence,
            static_cast<std::uint32_t>(GetCurrentThreadId()),
            callerAddress,
            callerIsContinuation,
            callerInEngineText);
    }

    void ReportDiagnostic(StarrySkies::HookDiagnosticEvent event, std::uint64_t sequence) noexcept
    {
        if (!DiagnosticLoggingEnabled())
        {
            return;
        }
        const auto thread = static_cast<std::uint32_t>(GetCurrentThreadId());
        if (event == StarrySkies::HookDiagnosticEvent::FirstInvocation)
        {
            REX::LogInformation("[PassThrough] first dispatch sequence={} thread={} original=enabled",
                sequence,
                thread);
        }
        else
        {
            REX::LogInformation("[PassThrough] first eligible star pass sequence={} thread={}",
                sequence,
                thread);
        }
    }

    void LogBoundTargetDetails(const StarrySkies::EngineFrame&) noexcept
    {
        ID3D11DeviceContext* const deviceContext = GetEngineContext();
        const auto* rendererData = RE::BSGraphics::RendererData::GetSingleton();
        const auto* targetManager = &RE::BSGraphics::RenderTargetManager::GetSingleton();
        if (deviceContext == nullptr || rendererData == nullptr || targetManager == nullptr)
        {
            return;
        }
        const bool aeTargetMap = StarrySkies::RuntimeSupport::Evaluate(F4SE::GetRuntimeVersion()).Family == StarrySkies::RuntimeFamily::AE;
        const auto* managerBytes = reinterpret_cast<const std::byte*>(targetManager);
        const auto* renderTargetIds = aeTargetMap
            ? reinterpret_cast<const std::uint32_t*>(managerBytes + 0xDF4)
            : targetManager->renderTargetIDs.data();
        const auto* depthStencilTargetIds = aeTargetMap
            ? reinterpret_cast<const std::uint32_t*>(managerBytes + 0xF88)
            : targetManager->depthStencilTargetIDs.data();
        std::array<ID3D11RenderTargetView*, D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT> views{};
        ID3D11DepthStencilView* depth = nullptr;
        deviceContext->OMGetRenderTargets(static_cast<UINT>(views.size()), views.data(), &depth);
        std::int32_t scenePhysical = -1;
        std::int32_t sceneLogical = -1;
        for (std::size_t i = 0; i < rendererData->renderTargets.size(); ++i)
        {
            if (reinterpret_cast<ID3D11RenderTargetView*>(rendererData->renderTargets[i].rtView) == views[0] && i < targetManager->renderTargetIDs.size())
            {
                scenePhysical = static_cast<std::int32_t>(i);
                sceneLogical = static_cast<std::int32_t>(renderTargetIds[i]);
                break;
            }
        }
        std::int32_t depthPhysical = -1;
        std::int32_t depthLogical = -1;
        for (std::size_t i = 0; i < rendererData->depthStencilTargets.size(); ++i)
        {
            if (reinterpret_cast<ID3D11DepthStencilView*>(rendererData->depthStencilTargets[i].dsView[0]) == depth && i < targetManager->depthStencilTargetIDs.size())
            {
                depthPhysical = static_cast<std::int32_t>(i);
                depthLogical = static_cast<std::int32_t>(depthStencilTargetIds[i]);
                break;
            }
        }
        REX::LogInformation(
            "[PassThrough] bound scene view={} physical={} logical={} depth view={} physical={} logical={} manager scene1={} depth1={}",
            reinterpret_cast<std::uintptr_t>(views[0]), scenePhysical, sceneLogical,
            reinterpret_cast<std::uintptr_t>(depth), depthPhysical, depthLogical,
            renderTargetIds[1], depthStencilTargetIds[1]);
        for (std::size_t i = 0; i < rendererData->renderTargets.size(); ++i)
        {
            if (rendererData->renderTargets[i].rtView != nullptr)
            {
                REX::LogInformation("[PassThrough] color slot={} logical={} view={}", i,
                    i < targetManager->renderTargetIDs.size() ? renderTargetIds[i] : 0,
                    reinterpret_cast<std::uintptr_t>(rendererData->renderTargets[i].rtView));
            }
        }
        for (std::size_t offset = 0xF00; offset <= 0xFC0; offset += sizeof(std::uint32_t))
        {
            const auto value = *reinterpret_cast<const std::uint32_t*>(managerBytes + offset);
            REX::LogInformation("[PassThrough] manager offset={} u32={} f32={}", offset, value,
                *reinterpret_cast<const float*>(managerBytes + offset));
        }
        for (std::size_t i = 0; i < rendererData->depthStencilTargets.size(); ++i)
        {
            if (rendererData->depthStencilTargets[i].dsView[0] != nullptr)
            {
                REX::LogInformation("[PassThrough] depth slot={} logical={} view={}", i,
                    i < targetManager->depthStencilTargetIDs.size() ? depthStencilTargetIds[i] : 0,
                    reinterpret_cast<std::uintptr_t>(rendererData->depthStencilTargets[i].dsView[0]));
            }
        }
        for (auto*& view : views)
        {
            if (view != nullptr)
            {
                view->Release();
            }
        }
        if (depth != nullptr)
        {
            depth->Release();
        }
    }

    void ReportFrame(
        const StarrySkies::StarRenderPassContext& context,
        const StarrySkies::EngineFrame& frame) noexcept
    {
        if (!DiagnosticLoggingEnabled() || g_diagnostics.FrameReported)
        {
            return;
        }
        g_diagnostics.FrameReported = true;
        const bool targetsMatch = BoundTargetsMatch(frame);
        REX::LogInformation(
            "[PassThrough] frame sequence={} thread={} valid={} boundTargetsMatch={}",
            context.FrameSequence,
            static_cast<std::uint32_t>(GetCurrentThreadId()),
            frame.IsValid,
            targetsMatch);
        REX::LogInformation(
            "[PassThrough] frame fields transforms={} projection={} viewport={} scene={} motion={} depth={} width={} height={} vp00={} vp10={} camera00={} rtv0={} rtv1={} dsv={}",
            frame.HasTransforms,
            frame.HasProjection,
            frame.HasViewport,
            frame.Targets.HasSceneColor,
            frame.Targets.HasMotion,
            frame.Targets.HasDepth,
            frame.Targets.Width,
            frame.Targets.Height,
            frame.Viewport.Width,
            frame.Viewport.Height,
            frame.CurrentViewProjection.Values[0],
            reinterpret_cast<std::uintptr_t>(frame.Targets.SceneColorRtv),
            reinterpret_cast<std::uintptr_t>(frame.Targets.MotionRtv),
            reinterpret_cast<std::uintptr_t>(frame.Targets.DepthDsv));
        LogBoundTargetDetails(frame);
    }

    void InitializeCatalogRuntime() noexcept;
    void InitializeUiRuntime() noexcept;

    StarrySkies::Result<StarrySkies::Unit> PublishRenderSettings(
        const StarrySkies::RenderSettings& settings)
    {
        if (!g_runtime.has_value())
        {
            return StarrySkies::Result<StarrySkies::Unit>::Success(StarrySkies::Unit{});
        }
        return g_runtime->Session.PublishSettings(settings);
    }

    StarrySkies::Result<std::filesystem::path> CaptureAlignmentReference()
    {
        if (!g_runtime.has_value() || !g_ui.has_value()
            || !g_runtime->PublishedCatalogState.ActiveCatalog.has_value())
        {
            StarrySkies::Error error{};
            error.Code = StarrySkies::ErrorCode::NotFound;
            error.Message = "Load a catalog before capturing alignment data.";
            error.Field = "alignment.capture";
            return StarrySkies::Result<std::filesystem::path>::Failure(error);
        }

        const StarrySkies::AlignmentRuntimeContext context = StarrySkies::ReadAlignmentRuntimeContext();
        const auto output = g_ui->SettingsRoot / "alignment-reference.json";
        auto written = StarrySkies::WriteAlignmentCapture(
            g_runtime->LastStarFrame,
            *g_runtime->PublishedCatalogState.ActiveCatalog,
            context,
            output,
            g_ui->Writer);
        if (written.HasError())
        {
            return written;
        }

        const auto imageOutput = g_ui->SettingsRoot / "alignment-stars.bmp";
        auto image = StarrySkies::CaptureStarLayerImage(
            g_runtime->Renderer,
            GetEngineDevice(),
            GetEngineContext(),
            *g_runtime->PublishedCatalogState.ActiveCatalog,
            g_ui->Settings.GetRenderSettings(),
            g_runtime->LastStarFrame,
            imageOutput);
        if (image.HasError())
        {
            return image;
        }
        REX::LogInformation("[Alignment] capture written to {} and {}", output.string(), imageOutput.string());
        return written;
    }

    void ConsumePreviewRequests(CatalogRuntime& runtime) noexcept
    {
        if (!g_generator.has_value())
        {
            return;
        }
        StarrySkies::CatalogPreviewHandoff::PendingRequest request{};
        while (g_generator->Preview.ConsumePending(request))
        {
            try
            {
                StarrySkies::CatalogLoadState next{};
                next.Status = StarrySkies::CatalogState::Ready;
                next.PreviousCatalog = runtime.PublishedCatalogState.ActiveCatalog;
                next.ActiveCatalog = std::move(request.CatalogValue);
                const auto published = runtime.Session.PublishCatalogState(next);
                if (published.HasError())
                {
                    REX::LogWarning("[Generator] preview publication failed code={}",
                        static_cast<std::uint32_t>(published.Error().Code));
                    continue;
                }
                runtime.PublishedCatalogState = std::move(next);
                runtime.PublicationAttempted = true;
            }
            catch (...)
            {
                REX::LogWarning("[Generator] preview publication failed with an exception");
            }
        }
    }

    void ReportPostUpscaleLatch() noexcept
    {
        if (g_postUpscaleDiagnostics.FailureReported)
        {
            return;
        }
        g_postUpscaleDiagnostics.FailureReported = true;
        const auto state = g_postUpscaleCoordinator.GetSnapshot();
        REX::LogWarning(
            "[PostUpscale] deferred rendering disabled reason={} thread={} scheduled={} deferred={} succeeded={} failed={} stale={} cancelled={} latch={}",
            static_cast<std::uint32_t>(state.Failure),
            static_cast<std::uint32_t>(GetCurrentThreadId()),
            state.DeferredScheduled,
            state.DeferredConsumed,
            state.DeferredSucceeded,
            state.DeferredFailed,
            state.Stale,
            state.Cancelled,
            state.LatchedOff);
    }

    void FailPostUpscaleDeferred(StarrySkies::PostUpscaleDeferredFailure reason) noexcept
    {
        g_postUpscaleCoordinator.FailDeferred(reason);
        ReportPostUpscaleLatch();
    }

    void ReportPostUpscaleStale(std::uint32_t engineFrame, std::uint32_t thread) noexcept
    {
        if (!DiagnosticLoggingEnabled())
        {
            return;
        }
        if (g_postUpscaleDiagnostics.StaleReportCount >= 4)
        {
            return;
        }
        ++g_postUpscaleDiagnostics.StaleReportCount;
        const auto state = g_postUpscaleCoordinator.GetSnapshot();
        REX::LogInformation(
            "[PostUpscale] stale pending cleared engineFrame={} thread={} scheduled={} deferred={} stale={} cancelled={} latch={}",
            engineFrame,
            thread,
            state.DeferredScheduled,
            state.DeferredConsumed,
            state.Stale,
            state.Cancelled,
            state.LatchedOff);
    }

    void ReportPostUpscaleDeferredSuccess(
        const StarrySkies::PostUpscaleRefreshResult& refreshed,
        const StarrySkies::EngineFrame& pendingFrame,
        std::uint32_t expectedEngineFrame,
        const StarrySkies::RenderMetrics& metrics) noexcept
    {
        if (!DiagnosticLoggingEnabled())
        {
            return;
        }
        const auto& cached = pendingFrame;
        const PostUpscaleTransitionKey transition{
            refreshed.Selection.Mode,
            cached.Targets.Width,
            cached.Targets.Height,
            refreshed.Live.OutputWidth,
            refreshed.Live.OutputHeight
        };
        const auto pending = g_postUpscaleCoordinator.GetSnapshot();
        if (g_postUpscaleDiagnostics.TransitionReportCount >= 8
            || transition == g_postUpscaleDiagnostics.LastTransition)
        {
            return;
        }
        ++g_postUpscaleDiagnostics.TransitionReportCount;
        g_postUpscaleDiagnostics.LastTransition = transition;

        const auto& scene = refreshed.Allocations.SceneColor;
        const auto& motion = refreshed.Allocations.Motion;
        const auto& depth = refreshed.Allocations.Depth;
        const auto& viewport = refreshed.Frame.Viewport;
        REX::LogInformation(
            "[PostUpscale] deferred rendered engineFrame={} sequence={} thread={} mode={} cached={}x{} active={}x{} output={}x{} ratios={}x{} scene={}x{} format={} motion={}x{} format={} depth={}x{} format={} cloud={} scale={}x{} viewport={}x{}+{}+{} depthRange={}..{} instances={} didDraw={} scheduled={} deferred={} succeeded={} failed={} stale={} cancelled={} latch={}",
            expectedEngineFrame,
            metrics.FrameSequence,
            static_cast<std::uint32_t>(GetCurrentThreadId()),
            static_cast<std::uint32_t>(refreshed.Selection.Mode),
            cached.Targets.Width,
            cached.Targets.Height,
            refreshed.Selection.Width,
            refreshed.Selection.Height,
            refreshed.Live.OutputWidth,
            refreshed.Live.OutputHeight,
            refreshed.Live.DynamicWidthRatio,
            refreshed.Live.DynamicHeightRatio,
            scene.Width,
            scene.Height,
            scene.Format,
            motion.Width,
            motion.Height,
            motion.Format,
            depth.Width,
            depth.Height,
            depth.Format,
            refreshed.Frame.CloudTransmittance.IsValid,
            refreshed.Frame.CloudTransmittance.UvScaleX,
            refreshed.Frame.CloudTransmittance.UvScaleY,
            viewport.Width,
            viewport.Height,
            viewport.TopLeftX,
            viewport.TopLeftY,
            viewport.MinDepth,
            viewport.MaxDepth,
            metrics.DrawnInstanceCount,
            metrics.DidDraw,
            pending.DeferredScheduled,
            pending.DeferredConsumed,
            pending.DeferredSucceeded,
            pending.DeferredFailed,
            pending.Stale,
            pending.Cancelled,
            pending.LatchedOff);
    }

    StarrySkies::Result<StarrySkies::RenderMetrics> RenderPreparedFrame(
        CatalogRuntime& runtime,
        const StarrySkies::EngineFrame& frame,
        bool deferred) noexcept
    {
        runtime.LastStarFrame = frame;
        runtime.LastStarFrame.CloudTransmittance = {};
        auto rendered = runtime.Session.Render(frame);
        if (DiagnosticLoggingEnabled())
        {
            runtime.Diagnostics.Publish(
                runtime.Session.GetState(),
                runtime.Session.GetCatalogStatus(),
                runtime.Session.ReadStatistics());
        }
        if (rendered.HasError())
        {
            if (!runtime.FailureReported)
            {
                runtime.FailureReported = true;
                REX::LogWarning("[Catalog] render failed code={} thread={} deferred={}; vanilla fallback",
                    static_cast<std::uint32_t>(rendered.Error().Code),
                    static_cast<std::uint32_t>(GetCurrentThreadId()),
                    deferred);
            }
            return rendered;
        }

        if (DiagnosticLoggingEnabled() && !runtime.SuccessReported)
        {
            runtime.SuccessReported = true;
            const auto& metrics = rendered.Value();
            REX::LogInformation(
                "[Catalog] rendered sequence={} thread={} deferred={} catalogStars={} instances={} didDraw={} uploaded={}",
                metrics.FrameSequence,
                static_cast<std::uint32_t>(GetCurrentThreadId()),
                deferred,
                metrics.CatalogStarCount,
                metrics.DrawnInstanceCount,
                metrics.DidDraw,
                metrics.UploadedCatalogThisCall);
        }
        return rendered;
    }

    StarrySkies::StarDispatchDisposition RenderCatalog(
        const StarrySkies::StarRenderPassContext&,
        const StarrySkies::EngineFrame& rawFrame) noexcept
    {
        StarrySkies::EngineFrame frame = rawFrame;
        if (const auto* calendar = RE::Calendar::GetSingleton())
        {
            StarrySkies::ApplySiderealSkyTransforms(frame, StarrySkies::ComputeGameDaysFromCalendar(
                static_cast<int>(calendar->GetYear()),
                static_cast<unsigned int>(calendar->GetMonth()),
                static_cast<unsigned int>(calendar->GetDay()),
                static_cast<double>(calendar->GetHour().count())));
        }
        if (!g_catalogInitializationAttempted)
        {
            g_catalogInitializationAttempted = true;
            InitializeCatalogRuntime();
        }
        if (!g_runtime.has_value())
        {
            return StarrySkies::StarDispatchDisposition::RunOriginal;
        }

        auto& runtime = g_runtime.value();
        if (g_generator.has_value())
        {
            if (!g_initialCatalogRequested)
            {
                g_initialCatalogRequested = true;
                std::filesystem::path initialPath = g_ui->Settings.GetSnapshotCopy().ActiveCatalogPath;
                if (initialPath.empty())
                {
                    initialPath = runtime.CatalogRoot / "hyg_v42_tycho2_250k.bin";
                }
                if (!g_generator->Presenter.LoadCatalog(initialPath))
                {
                    REX::LogWarning("[Generator] initial catalog load could not be queued");
                }
            }
            (void)g_generator->Presenter.Pump();
            ConsumePreviewRequests(runtime);
        }
        if (!runtime.PublicationAttempted && !g_generator.has_value())
        {
            runtime.PublicationAttempted = true;
            const StarrySkies::CatalogLoadState state = runtime.Loader.Load(
                runtime.CatalogRoot / "hyg_v42_tycho2_250k.bin");
            const auto published = runtime.Session.PublishCatalogState(state);
            if (published.HasError())
            {
                return StarrySkies::StarDispatchDisposition::RunOriginal;
            }
            runtime.PublishedCatalogState = state;
        }

        if (!runtime.RenderSettingsPublished)
        {
            const auto published = runtime.Session.PublishSettings(runtime.Settings.GetRenderSettings());
            if (published.HasError())
            {
                REX::LogWarning("[Settings] initial render publication failed code={}; vanilla fallback",
                    static_cast<std::uint32_t>(published.Error().Code));
                return StarrySkies::StarDispatchDisposition::RunOriginal;
            }
            runtime.RenderSettingsPublished = true;
        }

        if (!g_communityShadersObserved && GetModuleHandleW(L"FO4CommunityShaders.dll") != nullptr)
        {
            g_communityShadersObserved = true;
            if (DiagnosticLoggingEnabled())
            {
                REX::LogInformation("[PostUpscale] Community Shaders module observed");
            }
            TryRegisterCelestialComposition();
        }
        const auto live = StarrySkies::PostUpscaleFrameReader::ReadCurrentLiveState();
        StarrySkies::PostUpscaleScheduleInput scheduling{};
        scheduling.Frame = frame;
        scheduling.EngineFrameId = live.EngineFrameId;
        scheduling.ThreadId = static_cast<std::uint32_t>(GetCurrentThreadId());
        scheduling.OutputWidth = live.OutputWidth;
        scheduling.OutputHeight = live.OutputHeight;
        scheduling.DynamicWidthRatio = live.DynamicWidthRatio;
        scheduling.DynamicHeightRatio = live.DynamicHeightRatio;
        scheduling.SupportedOg = StarrySkies::RuntimeSupport::Evaluate(F4SE::GetRuntimeVersion()).Family
            == StarrySkies::RuntimeFamily::OG;
        scheduling.HookReady = StarrySkies::PostUpscaleRenderHook::IsInstalled();
        scheduling.CallbackReady = g_postUpscaleCallbackRegistered && g_celestialCompositionRegistered;
        scheduling.CommunityShadersObserved = g_communityShadersObserved;
        scheduling.ActiveCatalog = runtime.PublishedCatalogState.ActiveCatalog.has_value();
        const auto scheduled = g_postUpscaleCoordinator.Schedule(scheduling);
        if (DiagnosticLoggingEnabled()
            && scheduled.Disposition == StarrySkies::PostUpscaleScheduleDisposition::Immediate
            && !g_postUpscaleDiagnostics.RatioMismatchPassReported)
        {
            const bool extentSmaller = frame.Targets.Width != 0 && frame.Targets.Height != 0
                && live.OutputWidth != 0 && live.OutputHeight != 0
                && (frame.Targets.Width < live.OutputWidth || frame.Targets.Height < live.OutputHeight);
            std::uint32_t expectedWidth = 0;
            std::uint32_t expectedHeight = 0;
            const bool worldRatios = std::isfinite(live.DynamicWidthRatio) && std::isfinite(live.DynamicHeightRatio)
                && live.DynamicWidthRatio > 0.0F && live.DynamicWidthRatio <= 1.0F
                && live.DynamicHeightRatio > 0.0F && live.DynamicHeightRatio <= 1.0F
                && (live.DynamicWidthRatio < 1.0F || live.DynamicHeightRatio < 1.0F)
                && StarrySkies::PostUpscaleResolutionPolicy::TryScaleExtent(
                    live.OutputWidth, live.DynamicWidthRatio, expectedWidth)
                && StarrySkies::PostUpscaleResolutionPolicy::TryScaleExtent(
                    live.OutputHeight, live.DynamicHeightRatio, expectedHeight);
            if (extentSmaller
                && (!worldRatios || frame.Targets.Width != expectedWidth || frame.Targets.Height != expectedHeight))
            {
                g_postUpscaleDiagnostics.RatioMismatchPassReported = true;
                REX::LogInformation(
                    "[PostUpscale] ratio-mismatched star pass kept immediate engineFrame={} sequence={} thread={} cached={}x{} output={}x{} ratios={}x{}",
                    live.EngineFrameId,
                    frame.Sequence,
                    scheduling.ThreadId,
                    frame.Targets.Width,
                    frame.Targets.Height,
                    live.OutputWidth,
                    live.OutputHeight,
                    live.DynamicWidthRatio,
                    live.DynamicHeightRatio);
            }
        }
        if (DiagnosticLoggingEnabled()
            && scheduled.Disposition == StarrySkies::PostUpscaleScheduleDisposition::Immediate
            && !g_postUpscaleDiagnostics.PostSeamPassReported)
        {
            const auto state = g_postUpscaleCoordinator.GetSnapshot();
            const bool scaled = frame.Targets.Width != 0 && frame.Targets.Height != 0
                && live.OutputWidth != 0 && live.OutputHeight != 0
                && frame.Targets.Width <= live.OutputWidth && frame.Targets.Height <= live.OutputHeight
                && (frame.Targets.Width < live.OutputWidth || frame.Targets.Height < live.OutputHeight);
            if (scaled && live.EngineFrameId != 0 && state.LastCallbackEngineFrameId == live.EngineFrameId)
            {
                g_postUpscaleDiagnostics.PostSeamPassReported = true;
                REX::LogInformation(
                    "[PostUpscale] post-seam star pass kept immediate engineFrame={} sequence={} thread={} cached={}x{} output={}x{}",
                    live.EngineFrameId,
                    frame.Sequence,
                    scheduling.ThreadId,
                    frame.Targets.Width,
                    frame.Targets.Height,
                    live.OutputWidth,
                    live.OutputHeight);
            }
        }
        if (DiagnosticLoggingEnabled()
            && scheduled.Disposition == StarrySkies::PostUpscaleScheduleDisposition::DeferredArmed
            && !g_postUpscaleDiagnostics.ScheduleReported)
        {
            g_postUpscaleDiagnostics.ScheduleReported = true;
            const auto state = g_postUpscaleCoordinator.GetSnapshot();
            REX::LogInformation(
                "[PostUpscale] deferred scheduled engineFrame={} sequence={} thread={} cached={}x{} output={}x{} ratios={}x{} immediate={} scheduled={} latch={}",
                live.EngineFrameId,
                frame.Sequence,
                scheduling.ThreadId,
                frame.Targets.Width,
                frame.Targets.Height,
                live.OutputWidth,
                live.OutputHeight,
                live.DynamicWidthRatio,
                live.DynamicHeightRatio,
                state.ImmediateScheduled,
                state.DeferredScheduled,
                state.LatchedOff);
        }
        if (scheduled.ConsumesScheduledPass())
        {
            return StarrySkies::StarDispatchDisposition::Consumed;
        }

        auto rendered = RenderPreparedFrame(runtime, frame, false);
        return rendered.HasError()
            ? StarrySkies::StarDispatchDisposition::RunOriginal
            : StarrySkies::StarDispatchDisposition::Consumed;
    }

    void RenderPostUpscalePending(
        std::uint32_t engineFrame,
        const StarrySkies::CsCelestialCompositionFrame* composition) noexcept
    {
        const std::uint32_t thread = static_cast<std::uint32_t>(GetCurrentThreadId());
        auto pending = g_postUpscaleCoordinator.Consume(engineFrame, thread);
        if (pending.Status == StarrySkies::PendingPostUpscaleConsumeStatus::Empty
            || pending.Status == StarrySkies::PendingPostUpscaleConsumeStatus::Shutdown)
        {
            return;
        }
        if (pending.Status == StarrySkies::PendingPostUpscaleConsumeStatus::StaleFrame)
        {
            ReportPostUpscaleStale(engineFrame, thread);
            return;
        }
        if (pending.Status == StarrySkies::PendingPostUpscaleConsumeStatus::WrongThread)
        {
            ReportPostUpscaleLatch();
            return;
        }
        if (!pending.HasFrame())
        {
            return;
        }
        if (!g_runtime.has_value())
        {
            FailPostUpscaleDeferred(StarrySkies::PostUpscaleDeferredFailure::RenderFailed);
            return;
        }

        auto refreshed = StarrySkies::PostUpscaleFrameReader::Refresh(
            pending.Frame,
            pending.ExpectedEngineFrameId);
        if (!refreshed.Succeeded())
        {
            FailPostUpscaleDeferred(StarrySkies::PostUpscaleDeferredFailure::RefreshFailed);
            return;
        }
        if (composition != nullptr
            && !StarrySkies::ApplyCelestialCompositionFrame(*composition, refreshed.Frame))
        {
            REX::LogWarning("[Celestial] invalid CS frame or cloud mask engineFrame={} thread={}; deferred rendering disabled",
                engineFrame,
                thread);
            FailPostUpscaleDeferred(StarrySkies::PostUpscaleDeferredFailure::RefreshFailed);
            return;
        }
        auto rendered = RenderPreparedFrame(*g_runtime, refreshed.Frame, true);
        if (rendered.HasError())
        {
            FailPostUpscaleDeferred(StarrySkies::PostUpscaleDeferredFailure::RenderFailed);
            return;
        }
        g_postUpscaleCoordinator.CompleteSuccess();
        ReportPostUpscaleDeferredSuccess(
            refreshed,
            pending.Frame,
            pending.ExpectedEngineFrameId,
            rendered.Value());
    }

    void RenderCelestialComposition(
        const StarrySkies::CsCelestialCompositionFrame* frame,
        void*) noexcept
    {
        if (frame != nullptr)
        {
            RenderPostUpscalePending(frame->EngineFrame, frame);
        }
    }

    void RenderPostUpscale(
        void*,
        std::uint32_t,
        std::uint32_t,
        std::uint32_t,
        std::uint32_t) noexcept
    {
        if (g_celestialCompositionRegistered)
        {
            return;
        }
        RenderPostUpscalePending(
            StarrySkies::PostUpscaleFrameReader::ReadCurrentEngineFrameCount(),
            nullptr);
    }

    const void* ExpectedShaderVtable(std::uintptr_t rva) noexcept
    {
        return reinterpret_cast<const void*>(
            reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr)) + rva);
    }

    StarrySkies::StarDispatchDisposition ProcessBloomPass(
        const StarrySkies::StarRenderPassContext& context) noexcept
    {
        if (!g_runtime.has_value() || context.ShaderVtable == nullptr)
        {
            return StarrySkies::StarDispatchDisposition::RunOriginal;
        }

        auto& runtime = g_runtime.value();
        const auto quality = runtime.Settings.GetRenderSettings().Quality;
        const auto blurVtableRva = StarrySkies::RuntimeSupport::Evaluate(F4SE::GetRuntimeVersion()).Family == StarrySkies::RuntimeFamily::AE
            ? 0x29055c0ULL
            : 0x3087b88ULL;
        if (context.ShaderVtable == ExpectedShaderVtable(blurVtableRva)
            && quality != StarrySkies::BloomQuality::Original)
        {
            if (!runtime.SmoothBloom.IsInitialized())
            {
                return StarrySkies::StarDispatchDisposition::RunOriginal;
            }

            StarrySkies::Result<StarrySkies::Unit> result = StarrySkies::Result<StarrySkies::Unit>::Success({});
            if (quality == StarrySkies::BloomQuality::SmoothQuarter)
            {
                result = runtime.SmoothBloom.RenderQuarterRtvToTexture(
                    GetEngineRenderTarget(0x44), &runtime.BloomFinalSrv);
            }
            else if (quality == StarrySkies::BloomQuality::SmoothHalf
                && runtime.LastStarFrame.Targets.SceneColorRtv != nullptr)
            {
                const auto* imageSpace = RE::ImageSpaceManager::GetSingleton();
                const float threshold = imageSpace != nullptr
                    ? imageSpace->currentEOFData.baseData.hdrData.bloomThreshold
                    : 0.6F;
                const float scale = imageSpace != nullptr
                    ? imageSpace->currentEOFData.baseData.hdrData.bloomScale
                    : 0.5F;
                if (DiagnosticLoggingEnabled() && !runtime.BloomSettingsReported)
                {
                    runtime.BloomSettingsReported = true;
                    REX::LogInformation("[Bloom] runtime threshold={} scale={}", threshold, scale);
                }
                result = runtime.SmoothBloom.RenderHalf(
                    reinterpret_cast<ID3D11RenderTargetView*>(
                        const_cast<void*>(runtime.LastStarFrame.Targets.SceneColorRtv)),
                    &runtime.BloomFinalSrv, threshold, scale);
            }
            else
            {
                return StarrySkies::StarDispatchDisposition::RunOriginal;
            }
            if (result.HasError())
            {
                if (!runtime.FailureReported)
                {
                    runtime.FailureReported = true;
                    REX::LogWarning("[Bloom] smooth pyramid failed code={}; original Blur15 preserved",
                        static_cast<std::uint32_t>(result.Error().Code));
                }
                return StarrySkies::StarDispatchDisposition::RunOriginal;
            }
            const auto resolved = runtime.SmoothBloom.ResolveToGameRtv(
                runtime.BloomFinalSrv, GetEngineRenderTarget(0x44));
            if (resolved.HasError() && !runtime.FailureReported)
            {
                runtime.FailureReported = true;
                REX::LogWarning("[Bloom] smooth resolve failed code={}; original Blur15 preserved",
                    static_cast<std::uint32_t>(resolved.Error().Code));
            }
            return StarrySkies::StarDispatchDisposition::RunOriginal;
        }

        return StarrySkies::StarDispatchDisposition::RunOriginal;
    }

    void InitializeCatalogRuntime() noexcept
    {
        InitializeUiRuntime();
        if (!g_ui.has_value())
        {
            REX::LogWarning("[Catalog] runtime initialization failed: settings UI unavailable");
            return;
        }
        const std::filesystem::path catalogRoot = GetCatalogRoot();
        ID3D11Device* const device = GetEngineDevice();
        ID3D11DeviceContext* const context = GetEngineContext();
        if (catalogRoot.empty())
        {
            REX::LogWarning("[Catalog] runtime initialization failed: module path unavailable");
            return;
        }
        if (device == nullptr || context == nullptr)
        {
            REX::LogWarning("[Catalog] runtime initialization failed: D3D device unavailable");
            return;
        }

        g_runtime.emplace(
            catalogRoot,
            F4SE::GetLogDirectoryPath() / "StarrySkiesDiagnostics.log",
            F4SE::GetLogDirectoryPath() / "StarrySkies",
            g_ui->Settings);
        StarrySkies::D3D11StarShaderBytecode bytecode{};
        bytecode.VertexData = kStarSplatVertexShader;
        bytecode.VertexSize = sizeof(kStarSplatVertexShader);
        bytecode.PixelData = kStarSplatPixelShader;
        bytecode.PixelSize = sizeof(kStarSplatPixelShader);
        const auto initialized = g_runtime->Renderer.Initialize(device, context, bytecode);
        if (initialized.HasError())
        {
            REX::LogWarning("[Catalog] renderer initialization failed code={} platform={}",
                static_cast<std::uint32_t>(initialized.Error().Code),
                initialized.Error().PlatformCode.value_or(0));
            g_runtime.reset();
            return;
        }
        StarrySkies::D3D11SmoothBloomShaderBytecode smoothBytecode{};
        smoothBytecode.FullscreenVertexData = kSmoothFullscreenVertexShader;
        smoothBytecode.FullscreenVertexSize = sizeof(kSmoothFullscreenVertexShader);
        smoothBytecode.DownsamplePixelData = kSmoothDownsamplePixelShader;
        smoothBytecode.DownsamplePixelSize = sizeof(kSmoothDownsamplePixelShader);
        smoothBytecode.UpsamplePixelData = kSmoothUpsamplePixelShader;
        smoothBytecode.UpsamplePixelSize = sizeof(kSmoothUpsamplePixelShader);
        const auto smoothInitialized = g_runtime->SmoothBloom.Initialize(device, context, smoothBytecode);
        if (smoothInitialized.HasError())
        {
            REX::LogWarning("[Bloom] smooth pipeline initialization failed code={} platform={}",
                static_cast<std::uint32_t>(smoothInitialized.Error().Code),
                smoothInitialized.Error().PlatformCode.value_or(0));
            g_runtime.reset();
            return;
        }

        REX::LogInformation("[Catalog] runtime initialized at {}", catalogRoot.string());
    }

    void InitializeUiRuntime() noexcept
    {
        if (g_ui.has_value())
        {
            return;
        }
        try
        {
            g_ui.emplace(F4SE::GetLogDirectoryPath() / "StarrySkies");
            const bool settingsLoaded = g_ui->Settings.Load(g_ui->SettingsRoot / "settings.json");
            SetDiagnosticLoggingRuntime(g_ui->Settings.GetSnapshot().DiagnosticLogging);
            if (!settingsLoaded && g_ui->Settings.GetLastWarning().has_value())
            {
                REX::LogWarning("[Settings] load failed; using defaults without rewriting the source");
            }
            if (!g_generator.has_value())
            {
                try
                {
                    g_generator.emplace(
                        g_ui->Settings,
                        g_ui->Bridge,
                        GetCatalogRoot(),
                        g_ui->SettingsRoot);
                }
                catch (...)
                {
                    REX::LogWarning("[Generator] runtime initialization failed; RealSky rendering remains available");
                }
            }
        }
        catch (...)
        {
            REX::LogWarning("[Settings] UI runtime initialization failed");
        }
    }
}

namespace StarrySkies::Composition
{
    void Initialize() noexcept
    {
        REX::LogInformation("{} version {}.{}.{}.{} initialized",
            PluginName,
            VersionMajor,
            VersionMinor,
            VersionPatch,
            VersionBuild);

        TryRegisterCelestialComposition();
        InitializeUiRuntime();

        const RuntimeSupportResult support = RuntimeSupport::Evaluate(F4SE::GetRuntimeVersion());
        if (!support.CanInstallType5Hook())
        {
            REX::LogInformation("[PassThrough] type-5 hook disabled for runtime family {}",
                static_cast<std::uint32_t>(support.Family));
            return;
        }
        if (support.CanInstallPostUpscaleHook())
        {
            if (!StarrySkies::PostUpscaleRenderHook::SetCallbacks(&RenderPostUpscale, &ReportPostUpscaleDiagnostic))
            {
                REX::LogWarning("[PostUpscale] failed to register diagnostics; pass-through hook not installed");
            }
            else
            {
                const auto postUpscaleInstalled = StarrySkies::PostUpscaleRenderHook::Install(support);
                if (!postUpscaleInstalled.Succeeded())
                {
                    REX::LogWarning("[PostUpscale] pass-through install failed status={}; existing rendering remains active",
                        static_cast<std::uint32_t>(postUpscaleInstalled.Status));
                }
                else
                {
                    g_postUpscaleCallbackRegistered = true;
                    if (DiagnosticLoggingEnabled())
                    {
                        const auto state = StarrySkies::PostUpscaleRenderHook::GetStateSnapshot();
                        REX::LogInformation(
                            "[PostUpscale] OG pass-through installed callSite=0x{:X} original=0x{:X} foreign={} branchIsland=0x{:X}",
                            reinterpret_cast<std::uintptr_t>(state.CallSite),
                            reinterpret_cast<std::uintptr_t>(state.Original),
                            state.ForeignOriginal,
                            reinterpret_cast<std::uintptr_t>(state.BranchIsland));
                    }
                }
            }
        }

        if (StarRenderHook::IsInstalled())
        {
            REX::LogInformation("[PassThrough] type-5 hook already installed");
            return;
        }

        if (!StarRenderHook::SetRenderThread(&g_renderThread)
            || !StarRenderHook::SetDispatchSink(&RenderCatalog)
            || !StarRenderHook::SetBloomInjectionSink(&ProcessBloomPass))
        {
            REX::LogWarning("[Catalog] failed to register render callbacks");
            return;
        }
        if (!StarRenderHook::SetCallbacks(&ReportDiagnostic, &ReportFrame, nullptr))
        {
            REX::LogWarning("[PassThrough] failed to register diagnostics; hook not installed");
            return;
        }

        const StarHookResult installed = StarRenderHook::Install(support);
        if (!installed.Succeeded())
        {
            REX::LogWarning("[PassThrough] type-5 hook install failed status={}; vanilla rendering remains active",
                static_cast<std::uint32_t>(installed.Status));
            return;
        }
        REX::LogInformation("[PassThrough] type-5 hook installed for runtime family {}", static_cast<std::uint32_t>(support.Family));
    }

    void PostPostLoad() noexcept
    {
        InitializeUiRuntime();
        if (!g_ui.has_value())
        {
            return;
        }
        std::array<StarrySkies::DmuiPageRegistration, 4> pages{
            g_ui->View.GetPageRegistration(),
            g_ui->View.GetPageRegistration(),
            g_ui->View.GetPageRegistration(),
            g_ui->View.GetPageRegistration()};
        std::size_t pageCount = 1;
        std::array<StarrySkies::DmuiActionRegistration, 2> actions{};
        std::size_t actionCount = 0;
        if (g_generator.has_value())
        {
            pages[pageCount++] = g_generator->CatalogView.GetPageRegistration();
            const auto generatorPages = g_generator->GeneratorView.GetPageRegistrations();
            pages[pageCount++] = generatorPages[0];
            pages[pageCount++] = generatorPages[1];
            actions = g_generator->GeneratorView.GetActionRegistrations();
            actionCount = actions.size();
        }
        if (!g_ui->Bridge.PostPostLoad(
                std::span<const StarrySkies::DmuiPageRegistration>(pages.data(), pageCount),
                std::span<const StarrySkies::DmuiActionRegistration>(actions.data(), actionCount)))
        {
            REX::LogInformation("[UI] Dear Modding UI unavailable; rendering page disabled result={}",
                static_cast<std::uint32_t>(g_ui->Bridge.GetLastResult()));
            return;
        }
        REX::LogInformation("[UI] Dear Modding UI rendering page registered");
    }

    void Shutdown() noexcept
    {
        if (g_celestialCompositionRegistered)
        {
            if (!StarrySkies::UnregisterCelestialComposition(
                    g_celestialCompositionApi,
                    &RenderCelestialComposition,
                    nullptr))
            {
                REX::LogWarning("[Celestial] CS callback unregistration failed");
            }
            else
            {
                REX::LogInformation("[Celestial] CS callback unregistered");
            }
        }
        g_celestialCompositionRegistered = false;
        g_celestialCompositionAttempted = false;
        g_celestialCompositionApi = {};
        g_postUpscaleCoordinator.Shutdown();
        g_postUpscaleCallbackRegistered = false;
        const auto postUpscaleResult = StarrySkies::PostUpscaleRenderHook::Shutdown();
        if (!postUpscaleResult.Succeeded())
        {
            REX::LogWarning("[PostUpscale] pass-through shutdown failed status={}; callbacks disabled",
                static_cast<std::uint32_t>(postUpscaleResult.Status));
        }
        else if (StarrySkies::PostUpscaleRenderHook::IsRetained())
        {
            REX::LogInformation("[PostUpscale] later wrapper preserved; retained pass-through has callbacks disabled");
        }

        const StarHookResult result = StarRenderHook::Shutdown();
        if (!result.Succeeded())
        {
            REX::LogWarning("[PassThrough] type-5 hook shutdown failed status={}",
                static_cast<std::uint32_t>(result.Status));
            return;
        }

        (void)StarRenderHook::SetDispatchSink(nullptr);
        (void)StarRenderHook::SetBloomInjectionSink(nullptr);
        (void)StarRenderHook::SetCallbacks(nullptr, nullptr, nullptr);
        (void)StarRenderHook::SetRenderThread(nullptr);
        if (g_generator.has_value())
        {
            if (g_ui.has_value() && g_ui->Bridge.IsReady())
            {
                (void)g_generator->CatalogView.CancelActiveDialog(
                    *g_ui->Bridge.GetApi(),
                    g_ui->Bridge.GetClientHandle());
            }
            g_generator->GeneratorView.CancelDialogs();
            g_generator->Presenter.Shutdown();
            g_generator->Preview.Shutdown();
        }
        if (g_runtime.has_value())
        {
            const auto shutdown = g_runtime->Session.Shutdown();
            if (shutdown.HasError())
            {
                REX::LogWarning("[Catalog] backend shutdown failed code={}",
                    static_cast<std::uint32_t>(shutdown.Error().Code));
            }
            (void)g_runtime->SmoothBloom.Shutdown();
            g_runtime.reset();
        }
        if (g_ui.has_value())
        {
            g_ui->Bridge.Shutdown();
            (void)g_ui->SaveWorker.Stop();
        }
        g_renderThread.Reset();
        SetDiagnosticLoggingRuntime(false);
        g_communityShadersObserved = false;
        g_catalogInitializationAttempted = false;
        g_initialCatalogRequested = false;
    }
}
