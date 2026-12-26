#include "Infrastructure/Rendering/D3D11StateScope.h"

#include <cstring>

namespace
{
    template <typename T>
    void ReleaseCom(T*& value) noexcept
    {
        if (value != nullptr)
        {
            value->Release();
            value = nullptr;
        }
    }

    template <typename T, std::size_t N>
    void ReleaseComArray(std::array<T*, N>& values) noexcept
    {
        for (T*& value : values)
        {
            ReleaseCom(value);
        }
    }

    template <typename T, std::size_t N>
    bool EqualPointerArray(const std::array<T*, N>& a, const std::array<T*, N>& b) noexcept
    {
        for (std::size_t i = 0; i < N; ++i)
        {
            if (a[i] != b[i])
            {
                return false;
            }
        }
        return true;
    }

    template <typename T, std::size_t N>
    bool EqualRawArray(const std::array<T, N>& a, const std::array<T, N>& b) noexcept
    {
        return std::memcmp(a.data(), b.data(), N * sizeof(T)) == 0;
    }
}

namespace StarrySkies
{

D3D11StateSnapshot::D3D11StateSnapshot() noexcept = default;

D3D11StateSnapshot::~D3D11StateSnapshot() noexcept
{
    Release();
}

D3D11StateStatus D3D11StateSnapshot::Capture(ID3D11DeviceContext* context) noexcept
{
    Release();
    if (context == nullptr)
    {
        Status_ = D3D11StateStatus::NullContext;
        return Status_;
    }

    const auto fail = [this](D3D11StateStatus status) noexcept
    {
        Release();
        Status_ = status;
        return status;
    };

    context->IAGetInputLayout(&InputLayout_);
    context->IAGetPrimitiveTopology(&Topology_);
    context->IAGetVertexBuffers(0, static_cast<UINT>(VertexBufferSlotCount), VertexBuffers_.data(), VertexStrides_.data(), VertexOffsets_.data());
    context->IAGetIndexBuffer(&IndexBuffer_, &IndexFormat_, &IndexOffset_);

    UINT vsInstanceCount = 0;
    context->VSGetShader(&VsShader_, nullptr, &vsInstanceCount);
    if (vsInstanceCount > MaxClassInstancesPerStage)
    {
        return fail(D3D11StateStatus::CapacityExceeded);
    }
    UINT vsFillCount = static_cast<UINT>(MaxClassInstancesPerStage);
    ID3D11VertexShader* vsShaderFill = nullptr;
    context->VSGetShader(&vsShaderFill, VsClassInstances_.data(), &vsFillCount);
    ReleaseCom(vsShaderFill);
    if (vsFillCount > MaxClassInstancesPerStage)
    {
        return fail(D3D11StateStatus::CapacityExceeded);
    }
    if (vsFillCount != vsInstanceCount)
    {
        return fail(D3D11StateStatus::IncompleteCapture);
    }
    VsClassInstanceCount_ = vsFillCount;

    UINT psInstanceCount = 0;
    context->PSGetShader(&PsShader_, nullptr, &psInstanceCount);
    if (psInstanceCount > MaxClassInstancesPerStage)
    {
        return fail(D3D11StateStatus::CapacityExceeded);
    }
    UINT psFillCount = static_cast<UINT>(MaxClassInstancesPerStage);
    ID3D11PixelShader* psShaderFill = nullptr;
    context->PSGetShader(&psShaderFill, PsClassInstances_.data(), &psFillCount);
    ReleaseCom(psShaderFill);
    if (psFillCount > MaxClassInstancesPerStage)
    {
        return fail(D3D11StateStatus::CapacityExceeded);
    }
    if (psFillCount != psInstanceCount)
    {
        return fail(D3D11StateStatus::IncompleteCapture);
    }
    PsClassInstanceCount_ = psFillCount;

    context->VSGetConstantBuffers(0, static_cast<UINT>(ConstantBufferSlotCount), VsConstantBuffers_.data());
    context->PSGetConstantBuffers(0, static_cast<UINT>(ConstantBufferSlotCount), PsConstantBuffers_.data());
    context->VSGetShaderResources(0, static_cast<UINT>(ShaderResourceSlotCount), VsShaderResources_.data());
    context->PSGetShaderResources(0, static_cast<UINT>(ShaderResourceSlotCount), PsShaderResources_.data());
    context->VSGetSamplers(0, static_cast<UINT>(SamplerSlotCount), VsSamplers_.data());
    context->PSGetSamplers(0, static_cast<UINT>(SamplerSlotCount), PsSamplers_.data());

    context->OMGetBlendState(&BlendState_, BlendFactor_.data(), &SampleMask_);
    context->OMGetDepthStencilState(&DepthStencilState_, &StencilRef_);
    context->RSGetState(&RasterizerState_);

    UINT viewportCount = 0;
    context->RSGetViewports(&viewportCount, nullptr);
    if (viewportCount > ViewportSlotCount)
    {
        return fail(D3D11StateStatus::CapacityExceeded);
    }
    UINT viewportFillCount = static_cast<UINT>(ViewportSlotCount);
    context->RSGetViewports(&viewportFillCount, Viewports_.data());
    if (viewportFillCount > ViewportSlotCount)
    {
        return fail(D3D11StateStatus::CapacityExceeded);
    }
    if (viewportFillCount != viewportCount)
    {
        return fail(D3D11StateStatus::IncompleteCapture);
    }
    ViewportCount_ = viewportFillCount;

    UINT scissorCount = 0;
    context->RSGetScissorRects(&scissorCount, nullptr);
    if (scissorCount > ScissorSlotCount)
    {
        return fail(D3D11StateStatus::CapacityExceeded);
    }
    UINT scissorFillCount = static_cast<UINT>(ScissorSlotCount);
    context->RSGetScissorRects(&scissorFillCount, ScissorRects_.data());
    if (scissorFillCount > ScissorSlotCount)
    {
        return fail(D3D11StateStatus::CapacityExceeded);
    }
    if (scissorFillCount != scissorCount)
    {
        return fail(D3D11StateStatus::IncompleteCapture);
    }
    ScissorRectCount_ = scissorFillCount;

    context->OMGetRenderTargets(static_cast<UINT>(RenderTargetSlotCount), RenderTargetViews_.data(), &DepthStencilView_);

    Captured_ = true;
    Status_ = D3D11StateStatus::Success;
    return Status_;
}

bool D3D11StateSnapshot::Restore(ID3D11DeviceContext* context) const noexcept
{
    if (context == nullptr || !Captured_)
    {
        return false;
    }

    context->IASetInputLayout(InputLayout_);
    context->IASetPrimitiveTopology(Topology_);
    context->IASetVertexBuffers(0, static_cast<UINT>(VertexBufferSlotCount), VertexBuffers_.data(), VertexStrides_.data(), VertexOffsets_.data());
    context->IASetIndexBuffer(IndexBuffer_, IndexFormat_, IndexOffset_);

    context->VSSetShader(VsShader_, VsClassInstances_.data(), VsClassInstanceCount_);
    context->PSSetShader(PsShader_, PsClassInstances_.data(), PsClassInstanceCount_);
    context->VSSetConstantBuffers(0, static_cast<UINT>(ConstantBufferSlotCount), VsConstantBuffers_.data());
    context->PSSetConstantBuffers(0, static_cast<UINT>(ConstantBufferSlotCount), PsConstantBuffers_.data());
    context->VSSetShaderResources(0, static_cast<UINT>(ShaderResourceSlotCount), VsShaderResources_.data());
    context->PSSetShaderResources(0, static_cast<UINT>(ShaderResourceSlotCount), PsShaderResources_.data());
    context->VSSetSamplers(0, static_cast<UINT>(SamplerSlotCount), VsSamplers_.data());
    context->PSSetSamplers(0, static_cast<UINT>(SamplerSlotCount), PsSamplers_.data());

    context->OMSetBlendState(BlendState_, BlendFactor_.data(), SampleMask_);
    context->OMSetDepthStencilState(DepthStencilState_, StencilRef_);
    context->RSSetState(RasterizerState_);
    context->RSSetViewports(ViewportCount_, Viewports_.data());
    context->RSSetScissorRects(ScissorRectCount_, ScissorRects_.data());
    context->OMSetRenderTargets(static_cast<UINT>(RenderTargetSlotCount), RenderTargetViews_.data(), DepthStencilView_);
    return true;
}

bool D3D11StateSnapshot::Compare(const D3D11StateSnapshot& other) const noexcept
{
    if (!Captured_ || !other.Captured_)
    {
        return false;
    }

    return InputLayout_ == other.InputLayout_
        && Topology_ == other.Topology_
        && EqualPointerArray(VertexBuffers_, other.VertexBuffers_)
        && EqualRawArray(VertexStrides_, other.VertexStrides_)
        && EqualRawArray(VertexOffsets_, other.VertexOffsets_)
        && IndexBuffer_ == other.IndexBuffer_
        && IndexFormat_ == other.IndexFormat_
        && IndexOffset_ == other.IndexOffset_
        && VsShader_ == other.VsShader_
        && VsClassInstanceCount_ == other.VsClassInstanceCount_
        && EqualPointerArray(VsClassInstances_, other.VsClassInstances_)
        && PsShader_ == other.PsShader_
        && PsClassInstanceCount_ == other.PsClassInstanceCount_
        && EqualPointerArray(PsClassInstances_, other.PsClassInstances_)
        && EqualPointerArray(VsConstantBuffers_, other.VsConstantBuffers_)
        && EqualPointerArray(PsConstantBuffers_, other.PsConstantBuffers_)
        && EqualPointerArray(VsShaderResources_, other.VsShaderResources_)
        && EqualPointerArray(PsShaderResources_, other.PsShaderResources_)
        && EqualPointerArray(VsSamplers_, other.VsSamplers_)
        && EqualPointerArray(PsSamplers_, other.PsSamplers_)
        && BlendState_ == other.BlendState_
        && EqualRawArray(BlendFactor_, other.BlendFactor_)
        && SampleMask_ == other.SampleMask_
        && DepthStencilState_ == other.DepthStencilState_
        && StencilRef_ == other.StencilRef_
        && RasterizerState_ == other.RasterizerState_
        && ViewportCount_ == other.ViewportCount_
        && EqualRawArray(Viewports_, other.Viewports_)
        && ScissorRectCount_ == other.ScissorRectCount_
        && EqualRawArray(ScissorRects_, other.ScissorRects_)
        && EqualPointerArray(RenderTargetViews_, other.RenderTargetViews_)
        && DepthStencilView_ == other.DepthStencilView_;
}

bool D3D11StateSnapshot::Compare(ID3D11DeviceContext* context) const noexcept
{
    if (context == nullptr || !Captured_)
    {
        return false;
    }
    D3D11StateSnapshot current{};
    if (current.Capture(context) != D3D11StateStatus::Success)
    {
        return false;
    }
    return Compare(current);
}

void D3D11StateSnapshot::Release() noexcept
{
    ReleaseCom(InputLayout_);
    ReleaseComArray(VertexBuffers_);
    ReleaseCom(IndexBuffer_);
    ReleaseCom(VsShader_);
    ReleaseComArray(VsClassInstances_);
    ReleaseCom(PsShader_);
    ReleaseComArray(PsClassInstances_);
    ReleaseComArray(VsConstantBuffers_);
    ReleaseComArray(PsConstantBuffers_);
    ReleaseComArray(VsShaderResources_);
    ReleaseComArray(PsShaderResources_);
    ReleaseComArray(VsSamplers_);
    ReleaseComArray(PsSamplers_);
    ReleaseCom(BlendState_);
    ReleaseCom(DepthStencilState_);
    ReleaseCom(RasterizerState_);
    ReleaseComArray(RenderTargetViews_);
    ReleaseCom(DepthStencilView_);

    Topology_ = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
    VertexStrides_ = {};
    VertexOffsets_ = {};
    IndexFormat_ = DXGI_FORMAT_UNKNOWN;
    IndexOffset_ = 0;
    VsClassInstanceCount_ = 0;
    PsClassInstanceCount_ = 0;
    BlendFactor_ = {};
    SampleMask_ = 0xFFFFFFFFU;
    StencilRef_ = 0;
    Viewports_ = {};
    ViewportCount_ = 0;
    ScissorRects_ = {};
    ScissorRectCount_ = 0;
    Captured_ = false;
    Status_ = D3D11StateStatus::Success;
}

bool D3D11StateSnapshot::IsCaptured() const noexcept
{
    return Captured_;
}

D3D11StateStatus D3D11StateSnapshot::GetStatus() const noexcept
{
    return Status_;
}

D3D11StateScope::D3D11StateScope(ID3D11DeviceContext* context) noexcept
    : Context_(context)
{
    (void)Snapshot_.Capture(Context_);
}

D3D11StateScope::~D3D11StateScope() noexcept
{
    if (Snapshot_.IsCaptured())
    {
        (void)Snapshot_.Restore(Context_);
    }
    Snapshot_.Release();
}

bool D3D11StateScope::IsCaptured() const noexcept
{
    return Snapshot_.IsCaptured();
}

D3D11StateStatus D3D11StateScope::GetStatus() const noexcept
{
    return Snapshot_.GetStatus();
}

}
