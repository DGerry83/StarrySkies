#pragma once

#include "Application/Rendering/RenderFrame.h"

#include <cstdint>

struct ID3D11DepthStencilView;
struct ID3D11RenderTargetView;
struct ID3D11ShaderResourceView;

namespace StarrySkies
{
    inline constexpr std::uint32_t CsCelestialCompositionApiVersion = 1;

    enum CsCelestialCompositionFlags : std::uint32_t
    {
        CsCelestialCompositionFlagCloudTransmittanceValid = 1U << 0,
        CsCelestialCompositionFlagSceneColorValid = 1U << 1,
        CsCelestialCompositionFlagMotionVectorsValid = 1U << 2,
        CsCelestialCompositionFlagDepthValid = 1U << 3,
        CsCelestialCompositionFlagLinearPreTonemap = 1U << 4
    };

    struct CsCelestialCompositionFrame
    {
        std::uint32_t Size = 0;
        std::uint32_t Version = 0;
        std::uint32_t EngineFrame = 0;
        std::uint32_t Flags = 0;
        std::uint32_t RenderWidth = 0;
        std::uint32_t RenderHeight = 0;
        std::uint32_t OutputWidth = 0;
        std::uint32_t OutputHeight = 0;
        std::uint32_t TransmittanceWidth = 0;
        std::uint32_t TransmittanceHeight = 0;
        float OutputViewport[6]{};
        ID3D11ShaderResourceView* CloudTransmittance = nullptr;
        ID3D11RenderTargetView* SceneColor = nullptr;
        ID3D11RenderTargetView* MotionVectors = nullptr;
        ID3D11DepthStencilView* Depth = nullptr;
    };

    using CsCelestialCompositionCallback = void (*)(const CsCelestialCompositionFrame*, void*);

    struct CsCelestialCompositionRegistration
    {
        std::uint32_t Size = 0;
        std::uint32_t Version = 0;
        CsCelestialCompositionCallback Callback = nullptr;
        void* User = nullptr;
    };

    using CsRegisterCelestialCompositionCallback = bool (*)(const CsCelestialCompositionRegistration*);
    using CsUnregisterCelestialCompositionCallback = bool (*)(CsCelestialCompositionCallback, void*);

    struct CelestialCompositionApi
    {
        CsRegisterCelestialCompositionCallback Register = nullptr;
        CsUnregisterCelestialCompositionCallback Unregister = nullptr;

        [[nodiscard]] bool IsValid() const noexcept
        {
            return Register != nullptr && Unregister != nullptr;
        }
    };

    [[nodiscard]] CelestialCompositionApi ResolveCelestialCompositionApi() noexcept;
    [[nodiscard]] bool RegisterCelestialComposition(
        const CelestialCompositionApi& api,
        CsCelestialCompositionCallback callback,
        void* user) noexcept;
    [[nodiscard]] bool UnregisterCelestialComposition(
        const CelestialCompositionApi& api,
        CsCelestialCompositionCallback callback,
        void* user) noexcept;
    [[nodiscard]] bool ApplyCelestialCompositionFrame(
        const CsCelestialCompositionFrame& source,
        EngineFrame& destination) noexcept;
}
