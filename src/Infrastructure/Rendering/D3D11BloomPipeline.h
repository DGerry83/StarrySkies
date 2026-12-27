#pragma once

#include "Application/Persistence/Result.h"
#include "Core/Rendering/RenderSettings.h"

#include <d3d11.h>
#include <wrl/client.h>

#include <cstddef>
#include <cstdint>

namespace StarrySkies
{
    struct alignas(16) BloomCompositeConstantsData
    {
        float ScreenSize[2];
        float InvScreenSize[2];
        float BloomThreshold;
        float BloomIntensity;
        float ExtinctionPreview;
        float DimmingPreview;
        std::int32_t EnableTonemapping;
        std::int32_t OutputSrgb;
        float ReservedPad[2];
    };

    struct alignas(16) SoftPrefilterConstantsData
    {
        float SourceSize[2];
        float InvSourceSize[2];
        float BloomThreshold;
        float BloomKnee;
        float OutputSize[2];
        float InvOutputSize[2];
        float ReservedPad[2];
    };

    struct alignas(16) SoftBlurConstantsData
    {
        float TexelSize[2];
        float BloomSpread;
        float Pad;
    };

    struct D3D11BloomShaderBytecode
    {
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

    struct D3D11BloomFaultConfig
    {
        std::uint32_t FailInitResourceIndex = 0;
        std::uint32_t FailTargetResourceIndex = 0;
        std::uint32_t FailMapCallIndex = 0;
        long SimulatedFailureHresult = static_cast<long>(0x80004005UL);
    };

    class D3D11BloomPipeline final
    {
    public:
        D3D11BloomPipeline() noexcept;
        ~D3D11BloomPipeline();

        D3D11BloomPipeline(const D3D11BloomPipeline&) = delete;
        D3D11BloomPipeline& operator=(const D3D11BloomPipeline&) = delete;
        D3D11BloomPipeline(D3D11BloomPipeline&&) = delete;
        D3D11BloomPipeline& operator=(D3D11BloomPipeline&&) = delete;

        Result<Unit> Initialize(
            ID3D11Device* device,
            ID3D11DeviceContext* context,
            const D3D11BloomShaderBytecode& bytecode);
        Result<Unit> EnsurePrivateTargets(std::uint32_t width, std::uint32_t height);
        Result<Unit> PrepareFrame(const RenderSettings& settings, std::uint32_t width, std::uint32_t height);
        Result<Unit> ExecuteCustomPasses(
            ID3D11RenderTargetView* sceneRtv,
            std::uint32_t width,
            std::uint32_t height,
            const RenderSettings& settings);

        void ReleasePrivateTargets() noexcept;
        Result<Unit> Shutdown();
        void SetFaultConfigForTesting(const D3D11BloomFaultConfig& config) noexcept;

        [[nodiscard]] bool IsInitialized() const noexcept;
        [[nodiscard]] bool IsDeviceLost() const noexcept;
        [[nodiscard]] bool HasPrivateTargets() const noexcept;
        [[nodiscard]] ID3D11RenderTargetView* GetStarHdrRtv() const noexcept;
        [[nodiscard]] std::uint32_t AllocatedWidth() const noexcept;
        [[nodiscard]] std::uint32_t AllocatedHeight() const noexcept;

    private:
        struct PrivateTarget
        {
            Microsoft::WRL::ComPtr<ID3D11Texture2D> Texture;
            Microsoft::WRL::ComPtr<ID3D11RenderTargetView> Rtv;
            Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> Srv;
        };

        Result<Unit> MapConstantBuffer(ID3D11Buffer* buffer, const void* data, std::size_t byteCount);
        void NoteD3DFailure(HRESULT hr) noexcept;

        ID3D11Device* Device_ = nullptr;
        ID3D11DeviceContext* Context_ = nullptr;

        Microsoft::WRL::ComPtr<ID3D11VertexShader> FullscreenVS_;
        Microsoft::WRL::ComPtr<ID3D11PixelShader> ClassicCompositePS_;
        Microsoft::WRL::ComPtr<ID3D11PixelShader> SoftPrefilterPS_;
        Microsoft::WRL::ComPtr<ID3D11PixelShader> BlurXPS_;
        Microsoft::WRL::ComPtr<ID3D11PixelShader> BlurYPS_;
        Microsoft::WRL::ComPtr<ID3D11PixelShader> SoftCompositePS_;

        Microsoft::WRL::ComPtr<ID3D11Buffer> CompositeCB_;
        Microsoft::WRL::ComPtr<ID3D11Buffer> PrefilterCB_;
        Microsoft::WRL::ComPtr<ID3D11Buffer> BlurCB_;
        Microsoft::WRL::ComPtr<ID3D11SamplerState> LinearSampler_;
        Microsoft::WRL::ComPtr<ID3D11BlendState> CompositeBlend_;
        Microsoft::WRL::ComPtr<ID3D11DepthStencilState> BloomDepthState_;
        Microsoft::WRL::ComPtr<ID3D11RasterizerState> RasterizerState_;

        PrivateTarget StarHdr_;
        PrivateTarget SoftTemp_;
        PrivateTarget SoftBlur_;
        std::uint32_t AllocatedWidth_ = 0;
        std::uint32_t AllocatedHeight_ = 0;

        bool Initialized_ = false;
        bool DeviceLost_ = false;
        HRESULT LastDeviceLostHr_ = 0;
        bool Prepared_ = false;
        RenderSettings PreparedSettings_{};
        std::uint32_t PreparedWidth_ = 0;
        std::uint32_t PreparedHeight_ = 0;

        D3D11BloomFaultConfig FaultConfig_{};
        std::uint32_t FaultMapCalls_ = 0;
    };
}
