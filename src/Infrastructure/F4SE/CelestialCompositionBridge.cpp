#include "Infrastructure/F4SE/CelestialCompositionBridge.h"

#include <Windows.h>

#include <cmath>

namespace StarrySkies
{
    CelestialCompositionApi ResolveCelestialCompositionApi() noexcept
    {
        const HMODULE module = GetModuleHandleW(L"FO4CommunityShaders.dll");
        if (module == nullptr)
        {
            return {};
        }

        CelestialCompositionApi api{};
        api.Register = reinterpret_cast<CsRegisterCelestialCompositionCallback>(
            GetProcAddress(module, "CS_RegisterCelestialCompositionCallback"));
        api.Unregister = reinterpret_cast<CsUnregisterCelestialCompositionCallback>(
            GetProcAddress(module, "CS_UnregisterCelestialCompositionCallback"));
        return api.IsValid() ? api : CelestialCompositionApi{};
    }

    bool RegisterCelestialComposition(
        const CelestialCompositionApi& api,
        CsCelestialCompositionCallback callback,
        void* user) noexcept
    {
        if (!api.IsValid() || callback == nullptr)
        {
            return false;
        }
        CsCelestialCompositionRegistration registration{};
        registration.Size = sizeof(registration);
        registration.Version = CsCelestialCompositionApiVersion;
        registration.Callback = callback;
        registration.User = user;
        return api.Register(&registration);
    }

    bool UnregisterCelestialComposition(
        const CelestialCompositionApi& api,
        CsCelestialCompositionCallback callback,
        void* user) noexcept
    {
        return api.IsValid() && callback != nullptr && api.Unregister(callback, user);
    }

    bool ApplyCelestialCompositionFrame(
        const CsCelestialCompositionFrame& source,
        EngineFrame& destination) noexcept
    {
        constexpr std::uint32_t requiredFlags =
            CsCelestialCompositionFlagCloudTransmittanceValid
            | CsCelestialCompositionFlagSceneColorValid
            | CsCelestialCompositionFlagMotionVectorsValid
            | CsCelestialCompositionFlagDepthValid
            | CsCelestialCompositionFlagLinearPreTonemap;
        if (source.Size < sizeof(CsCelestialCompositionFrame)
            || source.Version != CsCelestialCompositionApiVersion
            || source.EngineFrame == 0
            || (source.Flags & requiredFlags) != requiredFlags
            || source.RenderWidth == 0 || source.RenderHeight == 0
            || source.OutputWidth == 0 || source.OutputHeight == 0
            || source.TransmittanceWidth == 0 || source.TransmittanceHeight == 0
            || source.RenderWidth > source.TransmittanceWidth
            || source.RenderHeight > source.TransmittanceHeight
            || source.CloudTransmittance == nullptr || source.SceneColor == nullptr
            || source.MotionVectors == nullptr || source.Depth == nullptr)
        {
            return false;
        }
        for (const float value : source.OutputViewport)
        {
            if (!std::isfinite(value))
            {
                return false;
            }
        }
        if (source.OutputViewport[2] <= 0.0F || source.OutputViewport[3] <= 0.0F
            || source.OutputViewport[4] < 0.0F || source.OutputViewport[4] > 1.0F
            || source.OutputViewport[5] < source.OutputViewport[4] || source.OutputViewport[5] > 1.0F)
        {
            return false;
        }

        EngineFrame updated = destination;
        updated.Targets.SceneColorRtv = source.SceneColor;
        updated.Targets.MotionRtv = source.MotionVectors;
        updated.Targets.DepthDsv = source.Depth;
        updated.Targets.Width = source.OutputWidth;
        updated.Targets.Height = source.OutputHeight;
        updated.Targets.HasSceneColor = true;
        updated.Targets.HasMotion = true;
        updated.Targets.HasDepth = true;
        updated.Viewport = {
            source.OutputViewport[0],
            source.OutputViewport[1],
            source.OutputViewport[2],
            source.OutputViewport[3],
            source.OutputViewport[4],
            source.OutputViewport[5]};
        updated.CloudTransmittance.Srv = source.CloudTransmittance;
        updated.CloudTransmittance.UvScaleX =
            static_cast<float>(source.RenderWidth) / static_cast<float>(source.TransmittanceWidth);
        updated.CloudTransmittance.UvScaleY =
            static_cast<float>(source.RenderHeight) / static_cast<float>(source.TransmittanceHeight);
        updated.CloudTransmittance.IsValid = true;
        destination = updated;
        return true;
    }
}
