#include <F4SE/Impl/PCH.hpp>

#include "Composition.h"

#include "AppConfig.h"
#include "Application/Catalog/CatalogLoader.h"
#include "Application/Diagnostics/DiagnosticsService.h"
#include "Application/Rendering/RenderSession.h"
#include "Infrastructure/Catalog/StrcCatalogRepository.h"
#include "Infrastructure/Diagnostics/FileLogger.h"
#include "Infrastructure/F4SE/EngineFrameReader.h"
#include "Infrastructure/F4SE/RuntimeSupport.h"
#include "Infrastructure/F4SE/StarRenderHook.h"
#include "Infrastructure/Persistence/AtomicFileWriter.h"
#include "Infrastructure/Persistence/MonotonicClock.h"
#include "Infrastructure/Persistence/WindowsFileSystem.h"
#include "Infrastructure/Rendering/D3D11StarRenderer.h"
#include "Infrastructure/Rendering/D3D11StateScope.h"

#include <F4SE/API.hpp>
#include <RE/B/BSGraphics_RendererData.hpp>
#include <REX/Log.hpp>

#include <StarSplatPixel.fxc.h>
#include <StarSplatVert.fxc.h>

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
        CatalogRuntime(std::filesystem::path catalogRoot, std::filesystem::path diagnosticsPath)
            : CatalogRoot(std::move(catalogRoot))
            , FileSystem({ StarrySkies::ApprovedRoot{ CatalogRoot, StarrySkies::FileRootKind::BuiltIn, true } })
            , Writer({ StarrySkies::ApprovedRoot{ CatalogRoot, StarrySkies::FileRootKind::BuiltIn, true } })
            , Repository(FileSystem, Writer)
            , Loader(Repository)
            , Logger(std::move(diagnosticsPath))
            , Diagnostics(Logger, Clock)
            , Session(Renderer, g_renderThread)
        {
        }

        std::filesystem::path CatalogRoot;
        StarrySkies::WindowsFileSystem FileSystem;
        StarrySkies::AtomicFileWriter Writer;
        StarrySkies::StrcCatalogRepository Repository;
        StarrySkies::CatalogLoader Loader;
        StarrySkies::FileLogger Logger;
        StarrySkies::MonotonicClock Clock;
        StarrySkies::DiagnosticsService Diagnostics;
        StarrySkies::D3D11StarRenderer Renderer;
        StarrySkies::RenderSession Session;
        bool PublicationAttempted = false;
        bool SuccessReported = false;
        bool FailureReported = false;
    };

    PassThroughDiagnostics g_diagnostics{};
    std::optional<CatalogRuntime> g_runtime{};
    bool g_catalogInitializationAttempted = false;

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
        if (!runtime.PublicationAttempted)
        {
            runtime.PublicationAttempted = true;
            const StarrySkies::CatalogLoadState state = runtime.Loader.Load(
                runtime.CatalogRoot / "RealSky.bin");
            const auto published = runtime.Session.PublishCatalogState(state);
            if (published.HasError())
            {
                return StarrySkies::StarDispatchDisposition::RunOriginal;
            }
            const auto settings = runtime.Session.PublishSettings(StarrySkies::RenderSettings{});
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

    void InitializeCatalogRuntime() noexcept
    {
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
            F4SE::GetLogDirectoryPath() / "StarrySkiesDiagnostics.log");
        const StarrySkies::D3D11StarShaderBytecode bytecode{
            kStarSplatVertexShader,
            sizeof(kStarSplatVertexShader),
            kStarSplatPixelShader,
            sizeof(kStarSplatPixelShader)
        };
        const auto initialized = g_runtime->Renderer.Initialize(device, context, bytecode);
        if (initialized.HasError())
        {
            REX::LogWarning("[Catalog] renderer initialization failed code={} platform={}",
                static_cast<std::uint32_t>(initialized.Error().Code),
                initialized.Error().PlatformCode.value_or(0));
            g_runtime.reset();
            return;
        }

        REX::LogInformation("[Catalog] runtime initialized at {}", catalogRoot.string());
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
            || !StarRenderHook::SetDispatchSink(&RenderCatalog))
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
        (void)StarRenderHook::SetCallbacks(nullptr, nullptr, nullptr);
        (void)StarRenderHook::SetRenderThread(nullptr);
        if (g_runtime.has_value())
        {
            const auto shutdown = g_runtime->Session.Shutdown();
            if (shutdown.HasError())
            {
                REX::LogWarning("[Catalog] backend shutdown failed code={}",
                    static_cast<std::uint32_t>(shutdown.Error().Code));
            }
            g_runtime.reset();
        }
        g_renderThread.Reset();
        g_catalogInitializationAttempted = false;
    }
}
