#pragma once

#include <d3d11.h>

#include <array>
#include <cstddef>
#include <cstdint>

namespace StarrySkies
{
    enum class D3D11StateStatus : std::uint8_t
    {
        Success = 0,
        NullContext,
        CapacityExceeded,
        IncompleteCapture
    };

    // Captured coverage: IA layout/topology/vertex+index buffers, VS/PS shaders+class instances,
    // VS/PS CBs/SRVs/samplers, blend/factor/mask, depth-stencil/ref, rasterizer/viewports/scissors,
    // OM RTVs/DSV. GS/HS/DS/SO/predication/UAV state is intentionally not covered.
    class D3D11StateSnapshot final
    {
    public:
        static constexpr std::size_t VertexBufferSlotCount = D3D11_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT;
        static constexpr std::size_t ConstantBufferSlotCount = D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT;
        static constexpr std::size_t ShaderResourceSlotCount = D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT;
        static constexpr std::size_t SamplerSlotCount = D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT;
        static constexpr std::size_t RenderTargetSlotCount = D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT;
        static constexpr std::size_t ViewportSlotCount = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
        static constexpr std::size_t ScissorSlotCount = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
        static constexpr std::size_t MaxClassInstancesPerStage = 256;

        D3D11StateSnapshot() noexcept;
        ~D3D11StateSnapshot() noexcept;

        D3D11StateSnapshot(const D3D11StateSnapshot&) = delete;
        D3D11StateSnapshot& operator=(const D3D11StateSnapshot&) = delete;
        D3D11StateSnapshot(D3D11StateSnapshot&&) = delete;
        D3D11StateSnapshot& operator=(D3D11StateSnapshot&&) = delete;

        [[nodiscard]] D3D11StateStatus Capture(ID3D11DeviceContext* context) noexcept;
        [[nodiscard]] bool Restore(ID3D11DeviceContext* context) const noexcept;
        [[nodiscard]] bool Compare(const D3D11StateSnapshot& other) const noexcept;
        [[nodiscard]] bool Compare(ID3D11DeviceContext* context) const noexcept;
        void Release() noexcept;

        [[nodiscard]] bool IsCaptured() const noexcept;
        [[nodiscard]] D3D11StateStatus GetStatus() const noexcept;

    private:
        ID3D11InputLayout* InputLayout_ = nullptr;
        D3D11_PRIMITIVE_TOPOLOGY Topology_ = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
        std::array<ID3D11Buffer*, VertexBufferSlotCount> VertexBuffers_{};
        std::array<UINT, VertexBufferSlotCount> VertexStrides_{};
        std::array<UINT, VertexBufferSlotCount> VertexOffsets_{};
        ID3D11Buffer* IndexBuffer_ = nullptr;
        DXGI_FORMAT IndexFormat_ = DXGI_FORMAT_UNKNOWN;
        UINT IndexOffset_ = 0;

        ID3D11VertexShader* VsShader_ = nullptr;
        std::array<ID3D11ClassInstance*, MaxClassInstancesPerStage> VsClassInstances_{};
        UINT VsClassInstanceCount_ = 0;

        ID3D11PixelShader* PsShader_ = nullptr;
        std::array<ID3D11ClassInstance*, MaxClassInstancesPerStage> PsClassInstances_{};
        UINT PsClassInstanceCount_ = 0;

        std::array<ID3D11Buffer*, ConstantBufferSlotCount> VsConstantBuffers_{};
        std::array<ID3D11Buffer*, ConstantBufferSlotCount> PsConstantBuffers_{};
        std::array<ID3D11ShaderResourceView*, ShaderResourceSlotCount> VsShaderResources_{};
        std::array<ID3D11ShaderResourceView*, ShaderResourceSlotCount> PsShaderResources_{};
        std::array<ID3D11SamplerState*, SamplerSlotCount> VsSamplers_{};
        std::array<ID3D11SamplerState*, SamplerSlotCount> PsSamplers_{};

        ID3D11BlendState* BlendState_ = nullptr;
        std::array<float, 4> BlendFactor_{};
        UINT SampleMask_ = 0xFFFFFFFFU;

        ID3D11DepthStencilState* DepthStencilState_ = nullptr;
        UINT StencilRef_ = 0;

        ID3D11RasterizerState* RasterizerState_ = nullptr;
        std::array<D3D11_VIEWPORT, ViewportSlotCount> Viewports_{};
        UINT ViewportCount_ = 0;
        std::array<D3D11_RECT, ScissorSlotCount> ScissorRects_{};
        UINT ScissorRectCount_ = 0;

        std::array<ID3D11RenderTargetView*, RenderTargetSlotCount> RenderTargetViews_{};
        ID3D11DepthStencilView* DepthStencilView_ = nullptr;

        bool Captured_ = false;
        D3D11StateStatus Status_ = D3D11StateStatus::Success;
    };

    class D3D11StateScope final
    {
    public:
        explicit D3D11StateScope(ID3D11DeviceContext* context) noexcept;
        ~D3D11StateScope() noexcept;

        D3D11StateScope(const D3D11StateScope&) = delete;
        D3D11StateScope& operator=(const D3D11StateScope&) = delete;
        D3D11StateScope(D3D11StateScope&&) = delete;
        D3D11StateScope& operator=(D3D11StateScope&&) = delete;

        [[nodiscard]] bool IsCaptured() const noexcept;
        [[nodiscard]] D3D11StateStatus GetStatus() const noexcept;

    private:
        ID3D11DeviceContext* Context_ = nullptr;
        D3D11StateSnapshot Snapshot_{};
    };
}
