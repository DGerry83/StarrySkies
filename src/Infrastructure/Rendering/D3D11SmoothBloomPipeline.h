#pragma once

#include "Application/Persistence/Result.h"

#include <d3d11.h>
#include <wrl/client.h>

#include <array>
#include <cstddef>
#include <cstdint>

namespace StarrySkies
{
    struct alignas(16) SmoothDownsampleConstantsData
    {
        float InvSourceSize[2];
        float InvDestSize[2];
        float Threshold;
        float Reserved[3];
    };

    struct alignas(16) SmoothUpsampleConstantsData
    {
        float InvCoarserSize[2];
        float InvDestSize[2];
        float OriginalWeight;
        float CoarseWeight;
        float Reserved[2];
    };

    struct D3D11SmoothBloomShaderBytecode
    {
        const void* FullscreenVertexData = nullptr;
        std::size_t FullscreenVertexSize = 0;
        const void* DownsamplePixelData = nullptr;
        std::size_t DownsamplePixelSize = 0;
        const void* UpsamplePixelData = nullptr;
        std::size_t UpsamplePixelSize = 0;
    };

    struct D3D11SmoothBloomFaultConfig
    {
        std::uint32_t FailInitResourceIndex = 0;
        std::uint32_t FailTargetResourceIndex = 0;
        std::uint32_t FailSceneSrvCallIndex = 0;
        std::uint32_t FailMapCallIndex = 0;
        long SimulatedFailureHresult = static_cast<long>(0x80004005UL);
    };

    class D3D11SmoothBloomPipeline final
    {
    public:
        static constexpr std::uint32_t MinLevels = 5;
        static constexpr std::uint32_t MaxLevels = 7;

        D3D11SmoothBloomPipeline() noexcept;
        ~D3D11SmoothBloomPipeline();

        D3D11SmoothBloomPipeline(const D3D11SmoothBloomPipeline&) = delete;
        D3D11SmoothBloomPipeline& operator=(const D3D11SmoothBloomPipeline&) = delete;
        D3D11SmoothBloomPipeline(D3D11SmoothBloomPipeline&&) = delete;
        D3D11SmoothBloomPipeline& operator=(D3D11SmoothBloomPipeline&&) = delete;

        Result<Unit> Initialize(
            ID3D11Device* device,
            ID3D11DeviceContext* context,
            const D3D11SmoothBloomShaderBytecode& bytecode);
        Result<Unit> EnsureTargets(std::uint32_t baseWidth, std::uint32_t baseHeight);
        Result<Unit> RenderQuarter(ID3D11ShaderResourceView* inputSrv, ID3D11RenderTargetView* outputGameRtv);
        Result<Unit> RenderQuarterToTexture(
            ID3D11ShaderResourceView* inputSrv,
            ID3D11ShaderResourceView** outFinalSrv = nullptr);
        Result<Unit> RenderQuarterRtvToTexture(
            ID3D11RenderTargetView* inputRtv,
            ID3D11ShaderResourceView** outFinalSrv = nullptr);
        Result<Unit> RenderHalf(
            ID3D11RenderTargetView* fullSceneRtv,
            ID3D11ShaderResourceView** outFinalSrv = nullptr,
            float threshold = 0.2F,
            float scale = 1.0F);
        Result<Unit> ResolveToGameRtv(
            ID3D11ShaderResourceView* inputSrv,
            ID3D11RenderTargetView* outputGameRtv);
        Result<Unit> Shutdown();
        void SetFaultConfigForTesting(const D3D11SmoothBloomFaultConfig& config) noexcept;

        [[nodiscard]] bool IsInitialized() const noexcept;
        [[nodiscard]] bool IsDeviceLost() const noexcept;
        [[nodiscard]] std::uint32_t GetBaseWidth() const noexcept;
        [[nodiscard]] std::uint32_t GetBaseHeight() const noexcept;
        [[nodiscard]] std::uint32_t GetLevelCount() const noexcept;
        [[nodiscard]] std::uint32_t GetLevelWidth(std::size_t level) const noexcept;
        [[nodiscard]] std::uint32_t GetLevelHeight(std::size_t level) const noexcept;
        [[nodiscard]] float GetLevelWeight(std::size_t level) const noexcept;
        [[nodiscard]] const std::array<float, MaxLevels>& GetLevelWeights() const noexcept;
        [[nodiscard]] ID3D11ShaderResourceView* GetFinalOutputSrv() const noexcept;
        [[nodiscard]] std::uint64_t GetTargetTextureCreationCount() const noexcept;
        [[nodiscard]] std::uint64_t GetSceneSrvCreationCount() const noexcept;
        [[nodiscard]] std::int64_t GetLastPlatformCode() const noexcept;
        [[nodiscard]] bool HasLastPlatformCode() const noexcept;
        [[nodiscard]] ID3D11RenderTargetView* GetDownsampleRtv(std::size_t level) const noexcept;
        [[nodiscard]] ID3D11RenderTargetView* GetUpsampleRtv(std::size_t level) const noexcept;

    private:
        struct Target
        {
            Microsoft::WRL::ComPtr<ID3D11Texture2D> Texture;
            Microsoft::WRL::ComPtr<ID3D11RenderTargetView> Rtv;
            Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> Srv;
        };

        Result<Unit> MapConstantBuffer(ID3D11Buffer* buffer, const void* data, std::size_t byteCount);
        Result<Unit> RenderQuarterInternal(
            ID3D11ShaderResourceView* inputSrv,
            ID3D11RenderTargetView* outputGameRtv,
            ID3D11ShaderResourceView** outFinalSrv);
        Result<Unit> RunPyramid(
            ID3D11ShaderResourceView* levelZeroSrcSrv,
            std::uint32_t levelZeroSrcW,
            std::uint32_t levelZeroSrcH,
            ID3D11RenderTargetView* quarterOutputRtv,
            std::uint32_t quarterOutputW,
            std::uint32_t quarterOutputH,
            bool skipLevelZero,
            float levelZeroThreshold,
            float levelZeroScale);
        void NoteD3DFailure(HRESULT hr) noexcept;

        ID3D11Device* Device_ = nullptr;
        ID3D11DeviceContext* Context_ = nullptr;

        Microsoft::WRL::ComPtr<ID3D11VertexShader> FullscreenVS_;
        Microsoft::WRL::ComPtr<ID3D11PixelShader> DownsamplePS_;
        Microsoft::WRL::ComPtr<ID3D11PixelShader> UpsamplePS_;
        Microsoft::WRL::ComPtr<ID3D11SamplerState> LinearSampler_;
        Microsoft::WRL::ComPtr<ID3D11DepthStencilState> DepthState_;
        Microsoft::WRL::ComPtr<ID3D11RasterizerState> RasterizerState_;
        std::array<Microsoft::WRL::ComPtr<ID3D11Buffer>, MaxLevels> DownCB_{};
        std::array<Microsoft::WRL::ComPtr<ID3D11Buffer>, MaxLevels> UpCB_{};

        std::array<Target, MaxLevels> ChainA_{};
        std::array<Target, MaxLevels> ChainB_{};
        Microsoft::WRL::ComPtr<ID3D11Texture2D> SceneTexture_;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> SceneSrv_;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> QuarterTexture_;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> QuarterSrv_;

        std::array<std::uint32_t, MaxLevels> LevelDimsW_{};
        std::array<std::uint32_t, MaxLevels> LevelDimsH_{};
        std::array<float, MaxLevels> Weights_{};
        std::uint32_t BaseWidth_ = 0;
        std::uint32_t BaseHeight_ = 0;
        std::uint32_t LevelCount_ = 0;

        bool Initialized_ = false;
        bool DeviceLost_ = false;
        bool HalfOutputValid_ = false;
        HRESULT LastDeviceLostHr_ = 0;
        std::int64_t LastPlatformCode_ = 0;
        bool HasLastPlatformCode_ = false;
        std::uint64_t TargetTextureCreations_ = 0;
        std::uint64_t SceneSrvCreations_ = 0;

        D3D11SmoothBloomFaultConfig FaultConfig_{};
        std::uint32_t FaultMapCalls_ = 0;
    };
}
