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
#include "Infrastructure/Catalog/StrcCatalogRepository.h"
#include "Infrastructure/Diagnostics/FileLogger.h"
#include "Infrastructure/Generation/StandardGenerationExecutor.h"
#include "Infrastructure/F4SE/EngineFrameReader.h"
#include "Infrastructure/F4SE/RuntimeSupport.h"
#include "Infrastructure/F4SE/StarRenderHook.h"
#include "Infrastructure/Persistence/AtomicFileWriter.h"
#include "Infrastructure/Persistence/JsonRecipeRepository.h"
#include "Infrastructure/Persistence/JsonSettingsRepository.h"
#include "Infrastructure/Persistence/MonotonicClock.h"
#include "Infrastructure/Persistence/SettingsSaveWorker.h"
#include "Infrastructure/Persistence/WindowsFileSystem.h"
#include "Infrastructure/Rendering/CatalogPreviewHandoff.h"
#include "Infrastructure/Rendering/D3D11SmoothBloomPipeline.h"
#include "Infrastructure/Rendering/D3D11StarRenderer.h"
#include "Infrastructure/Rendering/D3D11StateScope.h"
#include "Infrastructure/UI/DmuiCatalogView.h"
#include "Infrastructure/UI/DmuiGeneratorView.h"
#include "Infrastructure/UI/DmuiHostBridge.h"
#include "Infrastructure/UI/DmuiRenderingView.h"

#include <F4SE/API.hpp>
#include <RE/B/BSGraphics_RendererData.hpp>
#include <REX/Log.hpp>

#include <StarSplatPixel.fxc.h>
#include <StarSplatVert.fxc.h>
#include <SmoothFullscreenVert.fxc.h>
#include <SmoothDownsample.fxc.h>
#include <SmoothUpsample.fxc.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <utility>

namespace
{
    struct PassThroughDiagnostics
    {
        bool ReaderStateChecked = false;
        bool ReaderStateEqual = false;
        bool FrameReported = false;
    };

    StarrySkies::HookRenderThread g_renderThread{};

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
        ID3D11ShaderResourceView* BloomQuarterInput = nullptr;
        ID3D11RenderTargetView* BloomOutputRtv = nullptr;
        ID3D11RenderTargetView* BloomCompositeOutputRtv = nullptr;
        ID3D11ShaderResourceView* BloomFinalSrv = nullptr;
        bool CustomSecondSucceeded = false;
        bool PublicationAttempted = false;
        bool SuccessReported = false;
        bool FailureReported = false;
    };

    StarrySkies::Result<StarrySkies::Unit> PublishRenderSettings(
        const StarrySkies::RenderSettings& settings);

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
            , Presenter(Settings, &PublishRenderSettings, &Bridge)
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

    StarrySkies::EngineFrame ReadFrameWithStateCheck(const StarrySkies::StarRenderPassContext& context) noexcept
    {
        if (g_diagnostics.ReaderStateChecked)
        {
            return StarrySkies::EngineFrameReader::Read(context);
        }
        g_diagnostics.ReaderStateChecked = true;

        ID3D11DeviceContext* const deviceContext = GetEngineContext();
        if (deviceContext == nullptr)
        {
            return StarrySkies::EngineFrameReader::Read(context);
        }

        StarrySkies::D3D11StateSnapshot before{};
        const auto beforeStatus = before.Capture(deviceContext);
        StarrySkies::EngineFrame frame = StarrySkies::EngineFrameReader::Read(context);
        StarrySkies::D3D11StateSnapshot after{};
        const auto afterStatus = after.Capture(deviceContext);
        g_diagnostics.ReaderStateEqual =
            beforeStatus == StarrySkies::D3D11StateStatus::Success
            && afterStatus == StarrySkies::D3D11StateStatus::Success
            && before.Compare(after);
        return frame;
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

    void ReportDiagnostic(StarrySkies::HookDiagnosticEvent event, std::uint64_t sequence) noexcept
    {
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

    void ReportFrame(
        const StarrySkies::StarRenderPassContext& context,
        const StarrySkies::EngineFrame& frame) noexcept
    {
        if (g_diagnostics.FrameReported)
        {
            return;
        }
        g_diagnostics.FrameReported = true;
        const bool targetsMatch = BoundTargetsMatch(frame);
        REX::LogInformation(
            "[PassThrough] frame sequence={} thread={} valid={} readerStateEqual={} boundTargetsMatch={}",
            context.FrameSequence,
            static_cast<std::uint32_t>(GetCurrentThreadId()),
            frame.IsValid,
            g_diagnostics.ReaderStateEqual,
            targetsMatch);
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

    StarrySkies::StarDispatchDisposition RenderCatalog(
        const StarrySkies::StarRenderPassContext&,
        const StarrySkies::EngineFrame& frame) noexcept
    {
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
        runtime.LastStarFrame = frame;
        if (g_generator.has_value())
        {
            if (!g_initialCatalogRequested)
            {
                g_initialCatalogRequested = true;
                std::filesystem::path initialPath = g_ui->Settings.GetSnapshotCopy().ActiveCatalogPath;
                if (initialPath.empty())
                {
                    initialPath = runtime.CatalogRoot / "RealSky.bin";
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
                runtime.CatalogRoot / "RealSky.bin");
            const auto published = runtime.Session.PublishCatalogState(state);
            if (published.HasError())
            {
                return StarrySkies::StarDispatchDisposition::RunOriginal;
            }
            runtime.PublishedCatalogState = state;
            const auto settings = runtime.Session.PublishSettings(runtime.Settings.GetRenderSettings());
            if (settings.HasError())
            {
                return StarrySkies::StarDispatchDisposition::RunOriginal;
            }
        }

        auto rendered = runtime.Session.Render(frame);
        runtime.Diagnostics.Publish(
            runtime.Session.GetState(),
            runtime.Session.GetCatalogStatus(),
            runtime.Session.ReadStatistics());
        if (rendered.HasError())
        {
            if (!runtime.FailureReported)
            {
                runtime.FailureReported = true;
                REX::LogWarning("[Catalog] render failed code={} thread={}; vanilla fallback",
                    static_cast<std::uint32_t>(rendered.Error().Code),
                    static_cast<std::uint32_t>(GetCurrentThreadId()));
            }
            return StarrySkies::StarDispatchDisposition::RunOriginal;
        }

        if (!runtime.SuccessReported)
        {
            runtime.SuccessReported = true;
            const auto& metrics = rendered.Value();
            REX::LogInformation(
                "[Catalog] rendered sequence={} thread={} catalogStars={} instances={} didDraw={} uploaded={}",
                metrics.FrameSequence,
                static_cast<std::uint32_t>(GetCurrentThreadId()),
                metrics.CatalogStarCount,
                metrics.DrawnInstanceCount,
                metrics.DidDraw,
                metrics.UploadedCatalogThisCall);
        }
        return StarrySkies::StarDispatchDisposition::Consumed;
    }

    const void* ExpectedShaderVtable(std::uintptr_t rva) noexcept
    {
        return reinterpret_cast<const void*>(
            reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr)) + rva);
    }

    void ProcessBloomAfterOriginal(const StarrySkies::StarRenderPassContext& context) noexcept
    {
        if (!g_runtime.has_value() || context.ShaderVtable == nullptr)
        {
            return;
        }
        auto& runtime = g_runtime.value();
        if (context.ShaderVtable == ExpectedShaderVtable(0x3087b88)
            || context.ShaderVtable == ExpectedShaderVtable(0x308e408))
        {
            ID3D11RenderTargetView* output = nullptr;
            GetEngineContext()->OMGetRenderTargets(1, &output, nullptr);
            if (output == nullptr)
            {
                return;
            }
            if (context.ShaderVtable == ExpectedShaderVtable(0x3087b88))
            {
                runtime.BloomOutputRtv = output;
            }
            else
            {
                runtime.BloomCompositeOutputRtv = output;
            }
            output->Release();
        }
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
        if (context.ShaderVtable == ExpectedShaderVtable(0x3088e88)
            && quality != StarrySkies::BloomQuality::Original)
        {
            ID3D11ShaderResourceView* input = nullptr;
            GetEngineContext()->PSGetShaderResources(0, 1, &input);
            if (input != nullptr)
            {
                ID3D11Resource* resource = nullptr;
                input->GetResource(&resource);
                if (resource != nullptr)
                {
                    D3D11_RESOURCE_DIMENSION dimension = D3D11_RESOURCE_DIMENSION_UNKNOWN;
                    resource->GetType(&dimension);
                    if (dimension == D3D11_RESOURCE_DIMENSION_TEXTURE2D)
                    {
                        D3D11_TEXTURE2D_DESC desc{};
                        static_cast<ID3D11Texture2D*>(resource)->GetDesc(&desc);
                        const std::uint32_t expectedWidth = (std::max)(1U, runtime.LastStarFrame.Targets.Width / 4U);
                        const std::uint32_t expectedHeight = (std::max)(1U, runtime.LastStarFrame.Targets.Height / 4U);
                        if (desc.Format == DXGI_FORMAT_R11G11B10_FLOAT
                            && desc.Width == expectedWidth && desc.Height == expectedHeight)
                        {
                            runtime.BloomQuarterInput = input;
                        }
                    }
                    resource->Release();
                }
                input->Release();
            }
            return StarrySkies::StarDispatchDisposition::RunOriginal;
        }

        if (context.ShaderVtable == ExpectedShaderVtable(0x3087b88)
            && quality != StarrySkies::BloomQuality::Original)
        {
            runtime.CustomSecondSucceeded = false;
            if (!runtime.SmoothBloom.IsInitialized())
            {
                return StarrySkies::StarDispatchDisposition::RunOriginal;
            }

            ID3D11RenderTargetView* const output = runtime.BloomOutputRtv;
            if ((quality == StarrySkies::BloomQuality::SmoothQuarter
                    && (runtime.BloomQuarterInput == nullptr || output == nullptr))
                || (quality == StarrySkies::BloomQuality::SmoothHalf
                    && runtime.LastStarFrame.Targets.SceneColorRtv == nullptr))
            {
                return StarrySkies::StarDispatchDisposition::RunOriginal;
            }
            StarrySkies::Result<StarrySkies::Unit> result = StarrySkies::Result<StarrySkies::Unit>::Success({});
            if (quality == StarrySkies::BloomQuality::SmoothQuarter
                && runtime.BloomQuarterInput != nullptr && output != nullptr)
            {
                result = runtime.SmoothBloom.RenderQuarter(runtime.BloomQuarterInput, output);
            }
            else if (quality == StarrySkies::BloomQuality::SmoothHalf
                && runtime.LastStarFrame.Targets.SceneColorRtv != nullptr)
            {
                result = runtime.SmoothBloom.RenderHalf(
                    reinterpret_cast<ID3D11RenderTargetView*>(
                        const_cast<void*>(runtime.LastStarFrame.Targets.SceneColorRtv)),
                    &runtime.BloomFinalSrv);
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
            runtime.CustomSecondSucceeded = true;
            return StarrySkies::StarDispatchDisposition::Consumed;
        }

        if (context.ShaderVtable == ExpectedShaderVtable(0x308e408)
            && quality == StarrySkies::BloomQuality::SmoothHalf
            && runtime.CustomSecondSucceeded)
        {
            ID3D11DeviceContext* const deviceContext = GetEngineContext();
            StarrySkies::D3D11StateScope scope(deviceContext);
            if (!scope.IsCaptured() || runtime.BloomFinalSrv == nullptr
                || runtime.BloomCompositeOutputRtv == nullptr)
            {
                REX::LogWarning("[Bloom] half composite state capture failed; original composite preserved");
                return StarrySkies::StarDispatchDisposition::RunOriginal;
            }
            const D3D11_VIEWPORT viewport{
                runtime.LastStarFrame.Viewport.TopLeftX,
                runtime.LastStarFrame.Viewport.TopLeftY,
                runtime.LastStarFrame.Viewport.Width,
                runtime.LastStarFrame.Viewport.Height,
                runtime.LastStarFrame.Viewport.MinDepth,
                runtime.LastStarFrame.Viewport.MaxDepth};
            deviceContext->RSSetViewports(1, &viewport);
            deviceContext->RSSetScissorRects(0, nullptr);
            std::array<ID3D11RenderTargetView*, D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT> targets{};
            targets[0] = runtime.BloomCompositeOutputRtv;
            deviceContext->OMSetRenderTargets(
                static_cast<UINT>(targets.size()), targets.data(), nullptr);
            deviceContext->PSSetShaderResources(0, 1, &runtime.BloomFinalSrv);
            deviceContext->DrawIndexed(3, 0, 0);
            return StarrySkies::StarDispatchDisposition::Consumed;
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

        InitializeUiRuntime();

        const RuntimeSupportResult support = RuntimeSupport::Evaluate(F4SE::GetRuntimeVersion());
        if (!support.CanInstallOgType5Hook())
        {
            REX::LogInformation("[PassThrough] OG hook disabled for runtime family {}",
                static_cast<std::uint32_t>(support.Family));
            return;
        }
        if (StarRenderHook::IsInstalled())
        {
            REX::LogInformation("[PassThrough] OG hook already installed");
            return;
        }

        if (!StarRenderHook::SetRenderThread(&g_renderThread)
            || !StarRenderHook::SetDispatchSink(&RenderCatalog)
            || !StarRenderHook::SetBloomInjectionSink(&ProcessBloomPass)
            || !StarRenderHook::SetBloomAfterOriginalSink(&ProcessBloomAfterOriginal))
        {
            REX::LogWarning("[Catalog] failed to register render callbacks");
            return;
        }
        if (!StarRenderHook::SetCallbacks(&ReportDiagnostic, &ReportFrame, &ReadFrameWithStateCheck))
        {
            REX::LogWarning("[PassThrough] failed to register diagnostics; hook not installed");
            return;
        }

        const StarHookResult installed = StarRenderHook::Install(support);
        if (!installed.Succeeded())
        {
            REX::LogWarning("[PassThrough] OG hook install failed status={}; vanilla rendering remains active",
                static_cast<std::uint32_t>(installed.Status));
            return;
        }
        REX::LogInformation("[PassThrough] OG hook installed");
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
        const StarHookResult result = StarRenderHook::Shutdown();
        if (!result.Succeeded())
        {
            REX::LogWarning("[PassThrough] OG hook shutdown failed status={}",
                static_cast<std::uint32_t>(result.Status));
            return;
        }

        (void)StarRenderHook::SetDispatchSink(nullptr);
        (void)StarRenderHook::SetBloomInjectionSink(nullptr);
        (void)StarRenderHook::SetBloomAfterOriginalSink(nullptr);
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
        g_catalogInitializationAttempted = false;
        g_initialCatalogRequested = false;
    }
}
