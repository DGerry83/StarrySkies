#include <F4SE/Impl/PCH.hpp>

#include "Composition.h"

#include "AppConfig.h"
#include "Infrastructure/F4SE/EngineFrameReader.h"
#include "Infrastructure/F4SE/RuntimeSupport.h"
#include "Infrastructure/F4SE/StarRenderHook.h"
#include "Infrastructure/Rendering/D3D11StateScope.h"

#include <F4SE/API.hpp>
#include <RE/B/BSGraphics_RendererData.hpp>
#include <REX/Log.hpp>

#include <array>
#include <cstdint>

namespace
{
    struct PassThroughDiagnostics
    {
        bool ReaderStateChecked = false;
        bool ReaderStateEqual = false;
        bool FrameReported = false;
    };

    PassThroughDiagnostics g_diagnostics{};

    ID3D11DeviceContext* GetEngineContext() noexcept
    {
        const auto* rendererData = RE::BSGraphics::RendererData::GetSingleton();
        return rendererData != nullptr
            ? reinterpret_cast<ID3D11DeviceContext*>(rendererData->context)
            : nullptr;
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
        }
    }
}
