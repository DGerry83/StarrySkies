#pragma once

#include "Application/Rendering/IRenderBackend.h"
#include "Infrastructure/Rendering/D3D11BloomPipeline.h"

#include <d3d11.h>
#include <wrl/client.h>

#include <cstddef>
#include <cstdint>

namespace StarrySkies
{
    struct GpuStarData
    {
        std::uint32_t SourceId;
        float DistancePc;
        std::uint32_t SpectralType;
        std::uint32_t Flags;
        float Direction[3];
        float ApparentMagnitude;
        float Color[3];
        float TemperatureK;
    };

    struct alignas(16) StarSplatConstantsData
    {
        float CurrentViewProj[16];
        float PreviousViewProj[16];
        float CurrentSkyRow0[4];
        float CurrentSkyRow1[4];
        float CurrentSkyRow2[4];
        float PreviousSkyRow0[4];
        float PreviousSkyRow1[4];
        float PreviousSkyRow2[4];
        float TargetSize[2];
        float InvTanHalfFovY;
        std::int32_t StarSizeMode;
        float Exposure;
        float AngularSigmaArcmin;
        float LegacyPixelSigma;
        std::uint32_t CatalogCount;
        float FadeRGBA[4];
    };

    struct D3D11StarShaderBytecode
    {
        const void* VertexData = nullptr;
        std::size_t VertexSize = 0;
        const void* PixelData = nullptr;
        std::size_t PixelSize = 0;
        const void* FullscreenVertexData = nullptr;
        std::size_t FullscreenVertexSize = 0;
        const void* ClassicCompositePixelData = nullptr;
        std::size_t ClassicCompositePixelSize = 0;
        const void* SoftPrefilterPixelData = nullptr;
        std::size_t SoftPrefilterPixelSize = 0;
        const void* BlurXPixelData = nullptr;
        std::size_t BlurXPixelSize = 0;
        const void* BlurYPixelData = nullptr;
        std::size_t BlurYPixelSize = 0;
        const void* SoftCompositePixelData = nullptr;
        std::size_t SoftCompositePixelSize = 0;
    };

    struct D3D11StarFaultConfig
    {
        std::uint32_t FailInitResourceIndex = 0;
        std::uint32_t FailMapCallIndex = 0;
        long SimulatedFailureHresult = static_cast<long>(0x80004005UL);
    };

    class D3D11StarRenderer final : public IRenderBackend
    {
    public:
        D3D11StarRenderer() noexcept;
        ~D3D11StarRenderer() override;

        D3D11StarRenderer(const D3D11StarRenderer&) = delete;
        D3D11StarRenderer& operator=(const D3D11StarRenderer&) = delete;
        D3D11StarRenderer(D3D11StarRenderer&&) = delete;
        D3D11StarRenderer& operator=(D3D11StarRenderer&&) = delete;

        Result<Unit> Initialize(
            ID3D11Device* device,
            ID3D11DeviceContext* context,
            const D3D11StarShaderBytecode& bytecode);

        Result<Unit> UploadCatalog(const Catalog& catalog) override;
        Result<Unit> Resize(const RenderTargetSnapshot& targetSnapshot) override;
        Result<RenderMetrics> Render(
            const Catalog& catalog,
            const RenderSettings& settings,
            const EngineFrame& engineFrame) override;
        DiagnosticsSnapshot ReadStatistics() const override;
        Result<Unit> Shutdown() override;

        Result<RenderMetrics> RenderPostExtraction(
            const Catalog& catalog,
            const RenderSettings& settings,
            const EngineFrame& frame);
        D3D11BloomPipeline& GetBloomPipeline() noexcept;
        const D3D11BloomPipeline& GetBloomPipeline() const noexcept;

        void SetFaultConfigForTesting(const D3D11StarFaultConfig& config) noexcept;

    private:
        Result<Unit> MapPostSplatConstants(const StarSplatConstantsData& constants);
        void NoteD3DFailure(HRESULT hr) noexcept;

        ID3D11Device* Device_ = nullptr;
        ID3D11DeviceContext* Context_ = nullptr;
        D3D11BloomPipeline BloomPipeline_;

        Microsoft::WRL::ComPtr<ID3D11VertexShader> StarSplatVS_;
        Microsoft::WRL::ComPtr<ID3D11PixelShader> StarSplatPS_;
        Microsoft::WRL::ComPtr<ID3D11Buffer> ConstantBuffer_;
        Microsoft::WRL::ComPtr<ID3D11BlendState> BlendState_;
        Microsoft::WRL::ComPtr<ID3D11DepthStencilState> DepthStencilState_;
        Microsoft::WRL::ComPtr<ID3D11RasterizerState> RasterizerState_;
        Microsoft::WRL::ComPtr<ID3D11Buffer> CatalogBuffer_;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> CatalogSrv_;

        Catalog CachedCatalog_;
        bool HasUploadedCatalog_ = false;
        bool Initialized_ = false;
        bool DeviceLost_ = false;
        HRESULT LastDeviceLostHr_ = 0;
        std::uint32_t CatalogCount_ = 0;
        std::uint32_t TargetWidth_ = 0;
        std::uint32_t TargetHeight_ = 0;
        bool TargetDimensionsValid_ = false;

        D3D11StarFaultConfig FaultConfig_{};
        std::uint32_t FaultMapCalls_ = 0;
        DiagnosticsSnapshot Stats_{};
    };
}
