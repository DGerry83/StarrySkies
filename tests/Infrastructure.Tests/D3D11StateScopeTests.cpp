#include <F4SE/Impl/PCH.hpp>

#include <d3d11.h>
#include <d3d11shader.h>
#include <d3dcompiler.h>

#include "Infrastructure/Rendering/D3D11StateScope.h"
#include "Infrastructure/F4SE/EngineFrameReader.h"
#include "Infrastructure/F4SE/StarRenderHook.h"

#include <RE/B/BSGraphics_DepthStencilTarget.hpp>
#include <RE/B/BSGraphics_RenderTarget.hpp>
#include <RE/B/BSGraphics_RenderTargetData.hpp>
#include <RE/B/BSGraphics_RendererData.hpp>
#include <RE/B/BSGraphics_RendererShadowState.hpp>
#include <RE/B/BSGraphics_ViewData.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <type_traits>

namespace
{
    std::size_t g_newCalls = 0;
    bool g_countNew = false;
}

void* operator new(std::size_t size)
{
    void* p = std::malloc(size == 0 ? 1 : size);
    if (p == nullptr) throw std::bad_alloc();
    if (g_countNew) ++g_newCalls;
    return p;
}

void* operator new[](std::size_t size)
{
    void* p = std::malloc(size == 0 ? 1 : size);
    if (p == nullptr) throw std::bad_alloc();
    if (g_countNew) ++g_newCalls;
    return p;
}

void* operator new(std::size_t size, std::align_val_t alignment)
{
    void* p = _aligned_malloc(size == 0 ? 1 : size, static_cast<std::size_t>(alignment));
    if (p == nullptr) throw std::bad_alloc();
    if (g_countNew) ++g_newCalls;
    return p;
}

void* operator new[](std::size_t size, std::align_val_t alignment)
{
    void* p = _aligned_malloc(size == 0 ? 1 : size, static_cast<std::size_t>(alignment));
    if (p == nullptr) throw std::bad_alloc();
    if (g_countNew) ++g_newCalls;
    return p;
}

void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }
void operator delete(void* p, std::align_val_t) noexcept { _aligned_free(p); }
void operator delete[](void* p, std::align_val_t) noexcept { _aligned_free(p); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept { _aligned_free(p); }
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept { _aligned_free(p); }

namespace
{
    using StarrySkies::D3D11StateScope;
    using StarrySkies::D3D11StateSnapshot;
    using StarrySkies::D3D11StateStatus;
    using StarrySkies::EngineFrame;
    using StarrySkies::EngineFrameReader;
    using StarrySkies::StarRenderHook;
    using StarrySkies::StarRenderPassContext;

    static_assert(!std::is_copy_constructible_v<D3D11StateSnapshot>);
    static_assert(!std::is_copy_assignable_v<D3D11StateSnapshot>);
    static_assert(!std::is_move_constructible_v<D3D11StateSnapshot>);
    static_assert(!std::is_move_assignable_v<D3D11StateSnapshot>);
    static_assert(!std::is_copy_constructible_v<D3D11StateScope>);
    static_assert(!std::is_copy_assignable_v<D3D11StateScope>);
    static_assert(!std::is_move_constructible_v<D3D11StateScope>);
    static_assert(!std::is_move_assignable_v<D3D11StateScope>);
    static_assert(noexcept(std::declval<D3D11StateSnapshot&>().Capture(nullptr)));
    static_assert(noexcept(std::declval<const D3D11StateSnapshot&>().Restore(nullptr)));
    static_assert(noexcept(std::declval<const D3D11StateSnapshot&>().Compare(std::declval<const D3D11StateSnapshot&>())));
    static_assert(noexcept(std::declval<const D3D11StateSnapshot&>().Compare(static_cast<ID3D11DeviceContext*>(nullptr))));
    static_assert(noexcept(std::declval<D3D11StateSnapshot&>().Release()));
    static_assert(noexcept(D3D11StateScope(static_cast<ID3D11DeviceContext*>(nullptr))));
    static_assert(D3D11StateSnapshot::VertexBufferSlotCount == 32);
    static_assert(D3D11StateSnapshot::ConstantBufferSlotCount == 14);
    static_assert(D3D11StateSnapshot::ShaderResourceSlotCount == 128);
    static_assert(D3D11StateSnapshot::SamplerSlotCount == 16);
    static_assert(D3D11StateSnapshot::RenderTargetSlotCount == 8);
    static_assert(D3D11StateSnapshot::ViewportSlotCount == 16);
    static_assert(D3D11StateSnapshot::ScissorSlotCount == 16);
    static_assert(D3D11StateSnapshot::MaxClassInstancesPerStage == 256);
    static_assert(sizeof(D3D11StateSnapshot) < 65536);

    std::size_t g_checks = 0;
    std::size_t g_failures = 0;
    std::size_t g_cases = 0;

    void Expect(bool condition, const char* detail)
    {
        ++g_checks;
        if (!condition)
        {
            ++g_failures;
            std::printf("FAIL: %s\n", detail);
        }
    }

    ULONG RefCount(IUnknown* obj) noexcept
    {
        const ULONG count = obj->AddRef();
        obj->Release();
        return count - 1;
    }

    template <typename T>
    void SafeRelease(T*& p) noexcept
    {
        if (p != nullptr)
        {
            p->Release();
            p = nullptr;
        }
    }

    struct Resources
    {
        ID3D11Device* Device = nullptr;
        ID3D11DeviceContext* Context = nullptr;

        ID3D11InputLayout* LayoutA = nullptr;
        ID3D11InputLayout* LayoutB = nullptr;

        std::array<ID3D11Buffer*, 6> Vbs{};
        std::array<ID3D11Buffer*, 4> Cbs{};
        ID3D11Buffer* IbA = nullptr;
        ID3D11Buffer* IbB = nullptr;

        std::array<ID3D11Texture2D*, 4> VsTex{};
        std::array<ID3D11Texture2D*, 4> PsTex{};
        std::array<ID3D11ShaderResourceView*, 4> VsSrvs{};
        std::array<ID3D11ShaderResourceView*, 4> PsSrvs{};
        std::array<ID3D11SamplerState*, 4> Samplers{};

        ID3D11VertexShader* VsA = nullptr;
        ID3D11VertexShader* VsB = nullptr;
        ID3D11VertexShader* VsClass = nullptr;
        ID3D11ClassLinkage* VsLinkage = nullptr;
        ID3D11ClassInstance* VsCi1 = nullptr;
        ID3D11ClassInstance* VsCi2 = nullptr;

        ID3D11PixelShader* PsA = nullptr;
        ID3D11PixelShader* PsB = nullptr;
        ID3D11PixelShader* PsClass = nullptr;
        ID3D11ClassLinkage* PsLinkage = nullptr;
        ID3D11ClassInstance* PsCi1 = nullptr;
        ID3D11ClassInstance* PsCi2 = nullptr;

        ID3D11BlendState* BlendA = nullptr;
        ID3D11BlendState* BlendB = nullptr;
        ID3D11DepthStencilState* DepthA = nullptr;
        ID3D11DepthStencilState* DepthB = nullptr;
        ID3D11RasterizerState* RsA = nullptr;
        ID3D11RasterizerState* RsB = nullptr;

        std::array<ID3D11RenderTargetView*, 4> Rtvs{};
        std::array<ID3D11Texture2D*, 4> RtvTextures{};
        ID3D11DepthStencilView* DsvA = nullptr;
        ID3D11DepthStencilView* DsvB = nullptr;
        std::array<ID3D11Texture2D*, 2> DsvTextures{};

        std::array<IUnknown*, 256> Tracked{};
        std::array<ULONG, 256> BaseRefs{};
        std::size_t TrackedCount = 0;

        void Track(IUnknown* obj) noexcept
        {
            if (obj != nullptr && TrackedCount < Tracked.size())
            {
                Tracked[TrackedCount] = obj;
                BaseRefs[TrackedCount] = RefCount(obj);
                ++TrackedCount;
            }
        }

        void ReleaseAll() noexcept
        {
            if (Context != nullptr) Context->ClearState();
            for (auto& p : Vbs) SafeRelease(p);
            for (auto& p : Cbs) SafeRelease(p);
            for (auto& p : VsSrvs) SafeRelease(p);
            for (auto& p : PsSrvs) SafeRelease(p);
            for (auto& p : VsTex) SafeRelease(p);
            for (auto& p : PsTex) SafeRelease(p);
            for (auto& p : Samplers) SafeRelease(p);
            for (auto& p : Rtvs) SafeRelease(p);
            for (auto& p : RtvTextures) SafeRelease(p);
            for (auto& p : DsvTextures) SafeRelease(p);
            SafeRelease(IbA);
            SafeRelease(IbB);
            SafeRelease(LayoutA);
            SafeRelease(LayoutB);
            SafeRelease(VsA);
            SafeRelease(VsB);
            SafeRelease(VsClass);
            SafeRelease(VsLinkage);
            SafeRelease(VsCi1);
            SafeRelease(VsCi2);
            SafeRelease(PsA);
            SafeRelease(PsB);
            SafeRelease(PsClass);
            SafeRelease(PsLinkage);
            SafeRelease(PsCi1);
            SafeRelease(PsCi2);
            SafeRelease(BlendA);
            SafeRelease(BlendB);
            SafeRelease(DepthA);
            SafeRelease(DepthB);
            SafeRelease(RsA);
            SafeRelease(RsB);
            SafeRelease(DsvA);
            SafeRelease(DsvB);
            SafeRelease(Context);
            SafeRelease(Device);
        }
    };

    std::array<UINT, 32> MakeStrides(UINT base)
    {
        std::array<UINT, 32> s{};
        for (std::size_t i = 0; i < s.size(); ++i) s[i] = base + static_cast<UINT>(i);
        return s;
    }

    std::array<UINT, 32> MakeOffsets(UINT base)
    {
        std::array<UINT, 32> o{};
        for (std::size_t i = 0; i < o.size(); ++i) o[i] = base + static_cast<UINT>(i);
        return o;
    }

    const std::array<UINT, 32> kStridesA = MakeStrides(16);
    const std::array<UINT, 32> kStridesB = MakeStrides(48);
    const std::array<UINT, 32> kOffsetsA = MakeOffsets(0);
    const std::array<UINT, 32> kOffsetsB = MakeOffsets(8);

    const std::array<float, 4> kFactorA{ 0.125F, 0.25F, 0.375F, 0.5F };
    const std::array<float, 4> kFactorB{ 0.625F, 0.5F, 0.25F, 0.125F };

    const std::array<D3D11_VIEWPORT, 3> kViewportsA{ {
        { 1.0F, 2.0F, 100.0F, 200.0F, 0.125F, 0.875F },
        { 10.0F, 20.0F, 300.0F, 400.0F, 0.25F, 0.75F },
        { -3.0F, -4.0F, 640.0F, 480.0F, 0.0F, 1.0F }
    } };
    const std::array<D3D11_VIEWPORT, 3> kViewportsB{ {
        { 5.0F, 6.0F, 111.0F, 222.0F, 0.5F, 1.0F },
        { 50.0F, 60.0F, 333.0F, 444.0F, 0.125F, 0.625F },
        { 7.0F, 8.0F, 777.0F, 888.0F, 0.0F, 0.5F }
    } };
    const std::array<D3D11_RECT, 4> kRectsA{ {
        { 0, 0, 100, 100 }, { 10, 20, 300, 400 }, { 5, 5, 50, 80 }, { -10, -20, 40, 60 }
    } };
    const std::array<D3D11_RECT, 4> kRectsB{ {
        { 3, 4, 123, 234 }, { 11, 22, 333, 444 }, { 7, 8, 90, 90 }, { 1, 2, 300, 300 }
    } };

    bool CompileBlob(const char* source, const char* target, UINT flags, ID3DBlob*& blob)
    {
        ID3DBlob* errs = nullptr;
        const HRESULT hr = D3DCompile(source, std::strlen(source), "c15_test", nullptr, nullptr, "main", target, flags, 0, &blob, &errs);
        if (errs != nullptr)
        {
            if (FAILED(hr)) std::printf("HLSL error: %s\n", static_cast<const char*>(errs->GetBufferPointer()));
            errs->Release();
        }
        return SUCCEEDED(hr) && blob != nullptr;
    }

    UINT InterfaceSlotCount(const void* data, std::size_t size)
    {
        ID3D11ShaderReflection* refl = nullptr;
        UINT slots = 0xFFFFFFFFU;
        if (SUCCEEDED(D3DReflect(data, size, __uuidof(ID3D11ShaderReflection), reinterpret_cast<void**>(&refl))) && refl != nullptr)
        {
            slots = refl->GetNumInterfaceSlots();
            refl->Release();
        }
        return slots;
    }

    bool InitResources(Resources& r)
    {
        const auto mustHr = [](const char* step, HRESULT hr) -> bool
        {
            if (FAILED(hr))
            {
                std::printf("INIT_HR_FAIL step=%s hr=0x%08lX\n", step, static_cast<unsigned long>(hr));
                return false;
            }
            return true;
        };

        if (!mustHr("D3D11CreateDevice", D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &r.Device, nullptr, &r.Context)))
            return false;

        D3D11_BUFFER_DESC bdesc{};
        bdesc.ByteWidth = 4096;
        bdesc.Usage = D3D11_USAGE_DEFAULT;
        for (auto& vb : r.Vbs)
        {
            bdesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            if (!mustHr("CreateBufferVB", r.Device->CreateBuffer(&bdesc, nullptr, &vb))) return false;
            r.Track(vb);
        }
        bdesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        for (auto& cb : r.Cbs)
        {
            if (!mustHr("CreateBufferCB", r.Device->CreateBuffer(&bdesc, nullptr, &cb))) return false;
            r.Track(cb);
        }
        bdesc.BindFlags = D3D11_BIND_INDEX_BUFFER;
        if (!mustHr("CreateBufferIBA", r.Device->CreateBuffer(&bdesc, nullptr, &r.IbA))) return false;
        if (!mustHr("CreateBufferIBB", r.Device->CreateBuffer(&bdesc, nullptr, &r.IbB))) return false;
        r.Track(r.IbA); r.Track(r.IbB);

        D3D11_TEXTURE2D_DESC tdesc{};
        tdesc.Width = 16; tdesc.Height = 16; tdesc.MipLevels = 1; tdesc.ArraySize = 1;
        tdesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; tdesc.SampleDesc.Count = 1;
        tdesc.Usage = D3D11_USAGE_DEFAULT; tdesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        for (std::size_t i = 0; i < 4; ++i)
        {
            if (!mustHr("CreateTextureSRV_V", r.Device->CreateTexture2D(&tdesc, nullptr, &r.VsTex[i]))) return false;
            if (!mustHr("CreateSRV_V", r.Device->CreateShaderResourceView(r.VsTex[i], nullptr, &r.VsSrvs[i]))) return false;
            if (!mustHr("CreateTextureSRV_P", r.Device->CreateTexture2D(&tdesc, nullptr, &r.PsTex[i]))) return false;
            if (!mustHr("CreateSRV_P", r.Device->CreateShaderResourceView(r.PsTex[i], nullptr, &r.PsSrvs[i]))) return false;
            r.Track(r.VsTex[i]); r.Track(r.VsSrvs[i]); r.Track(r.PsTex[i]); r.Track(r.PsSrvs[i]);
        }

        D3D11_TEXTURE2D_DESC rtdesc{};
        rtdesc.Width = 64; rtdesc.Height = 64; rtdesc.MipLevels = 1; rtdesc.ArraySize = 1;
        rtdesc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; rtdesc.SampleDesc.Count = 1;
        rtdesc.Usage = D3D11_USAGE_DEFAULT; rtdesc.BindFlags = D3D11_BIND_RENDER_TARGET;
        for (std::size_t i = 0; i < 4; ++i)
        {
            if (!mustHr("CreateTextureRTV", r.Device->CreateTexture2D(&rtdesc, nullptr, &r.RtvTextures[i]))) return false;
            if (!mustHr("CreateRTV", r.Device->CreateRenderTargetView(r.RtvTextures[i], nullptr, &r.Rtvs[i]))) return false;
            r.Track(r.RtvTextures[i]); r.Track(r.Rtvs[i]);
        }

        D3D11_TEXTURE2D_DESC dtdesc{};
        dtdesc.Width = 64; dtdesc.Height = 64; dtdesc.MipLevels = 1; dtdesc.ArraySize = 1;
        dtdesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT; dtdesc.SampleDesc.Count = 1;
        dtdesc.Usage = D3D11_USAGE_DEFAULT; dtdesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        D3D11_DEPTH_STENCIL_VIEW_DESC dsvdesc{};
        dsvdesc.Format = dtdesc.Format; dsvdesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        for (std::size_t i = 0; i < 2; ++i)
        {
            ID3D11DepthStencilView*& dsvOut = i == 0 ? r.DsvA : r.DsvB;
            if (!mustHr("CreateTextureDSV", r.Device->CreateTexture2D(&dtdesc, nullptr, &r.DsvTextures[i]))) return false;
            if (!mustHr("CreateDSV", r.Device->CreateDepthStencilView(r.DsvTextures[i], &dsvdesc, &dsvOut))) return false;
            r.Track(r.DsvTextures[i]); r.Track(dsvOut);
        }

        D3D11_SAMPLER_DESC sd{};
        sd.MaxAnisotropy = 1;
        sd.MaxLOD = D3D11_FLOAT32_MAX;
        for (std::size_t i = 0; i < 4; ++i)
        {
            sd.Filter = (i % 2 == 0) ? D3D11_FILTER_MIN_MAG_MIP_LINEAR : D3D11_FILTER_MIN_MAG_MIP_POINT;
            sd.AddressU = sd.AddressV = sd.AddressW = (i < 2) ? D3D11_TEXTURE_ADDRESS_WRAP : D3D11_TEXTURE_ADDRESS_CLAMP;
            if (!mustHr("CreateSampler", r.Device->CreateSamplerState(&sd, &r.Samplers[i]))) return false;
            r.Track(r.Samplers[i]);
        }

        constexpr char vsSrc[] =
            "struct Vin { float3 p : POSITION; float2 uv : TEXCOORD0; };\n"
            "struct Vout { float4 p : SV_Position; float2 uv : TEXCOORD0; };\n"
            "Vout main(Vin i) { Vout o; o.p = float4(i.p.x + 0.5, i.p.y, i.p.z, 1.0); o.uv = i.uv; return o; }";
        constexpr char vsSrcB[] =
            "struct Vin { float4 p : POSITION; float2 uv : TEXCOORD0; };\n"
            "struct Vout { float4 p : SV_Position; float2 uv : TEXCOORD0; };\n"
            "Vout main(Vin i) { Vout o; o.p = float4(i.p.x - 2.5, i.p.y + 1.0, i.p.z, 1.0); o.uv = i.uv * 2.0; return o; }";
        constexpr char vsClassSrc[] =
            "interface IVFoo { float4 Run(float3 p); };\n"
            "class VFoo1 : IVFoo { float4 Run(float3 p) { return float4(p.x + 1.0, p.y, p.z, 1.0); } };\n"
            "class VFoo2 : IVFoo { float4 Run(float3 p) { return float4(p.x + 2.0, p.y, p.z, 1.0); } };\n"
            "IVFoo g_vsFoos[2];\n"
            "cbuffer VsIdx { int g_vsIdx; };\n"
            "struct Vin { float3 p : POSITION; float2 uv : TEXCOORD0; };\n"
            "struct Vout { float4 p : SV_Position; float2 uv : TEXCOORD0; };\n"
            "Vout main(Vin i) { Vout o; o.p = g_vsFoos[g_vsIdx].Run(i.p); o.uv = i.uv; return o; }";

        ID3DBlob* vsCode = nullptr;
        ID3DBlob* vsCodeB = nullptr;
        ID3DBlob* vsClassCode = nullptr;
        if (!CompileBlob(vsSrc, "vs_5_0", 0, vsCode) || !CompileBlob(vsSrcB, "vs_5_0", 0, vsCodeB)
            || !CompileBlob(vsClassSrc, "vs_5_0", D3DCOMPILE_SKIP_OPTIMIZATION, vsClassCode)) return false;
        if (!mustHr("CreateVS_A", r.Device->CreateVertexShader(vsCode->GetBufferPointer(), vsCode->GetBufferSize(), nullptr, &r.VsA))) return false;
        if (!mustHr("CreateVS_B", r.Device->CreateVertexShader(vsCodeB->GetBufferPointer(), vsCodeB->GetBufferSize(), nullptr, &r.VsB))) return false;
        if (!mustHr("CreateVsLinkage", r.Device->CreateClassLinkage(&r.VsLinkage))) return false;
        if (!mustHr("CreateVS_Class", r.Device->CreateVertexShader(vsClassCode->GetBufferPointer(), vsClassCode->GetBufferSize(), r.VsLinkage, &r.VsClass))) return false;
        if (!mustHr("CreateVS_CI1", r.VsLinkage->CreateClassInstance("VFoo1", 0, 0, 0, 0, &r.VsCi1))) return false;
        if (!mustHr("CreateVS_CI2", r.VsLinkage->CreateClassInstance("VFoo2", 0, 0, 0, 0, &r.VsCi2))) return false;

        r.Track(r.VsA); r.Track(r.VsB); r.Track(r.VsClass); r.Track(r.VsLinkage); r.Track(r.VsCi1); r.Track(r.VsCi2);
        std::printf("VS_CLASS_INTERFACE_SLOTS=%u\n", InterfaceSlotCount(vsClassCode->GetBufferPointer(), vsClassCode->GetBufferSize()));

        D3D11_INPUT_ELEMENT_DESC layA[2]{
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 }
        };
        D3D11_INPUT_ELEMENT_DESC layB[2]{
            { "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0 }
        };
        if (!mustHr("CreateInputLayout_A", r.Device->CreateInputLayout(layA, 2, vsCode->GetBufferPointer(), vsCode->GetBufferSize(), &r.LayoutA))) return false;
        if (!mustHr("CreateInputLayout_B", r.Device->CreateInputLayout(layB, 2, vsCodeB->GetBufferPointer(), vsCodeB->GetBufferSize(), &r.LayoutB))) return false;
        r.Track(r.LayoutA); r.Track(r.LayoutB);
        vsCode->Release(); vsCodeB->Release(); vsClassCode->Release();

        constexpr char psSrc[] = "float4 main() : SV_Target { return float4(1, 2, 3, 4); }";
        constexpr char psSrcB[] = "float4 main() : SV_Target { return float4(4, 5, 6, 7); }";
        constexpr char psClassSrc[] =
            "interface IPFoo { float4 Run(); };\n"
            "class PFoo1 : IPFoo { float4 Run() { return float4(0.125, 0.25, 0.375, 0.5); } };\n"
            "class PFoo2 : IPFoo { float4 Run() { return float4(0.5, 0.625, 0.75, 0.875); } };\n"
            "IPFoo g_psFoos[2];\n"
            "cbuffer PsIdx { int g_psIdx; };\n"
            "float4 main() : SV_Target { return g_psFoos[g_psIdx].Run(); }";

        ID3DBlob* psCode = nullptr;
        ID3DBlob* psCodeB = nullptr;
        ID3DBlob* psClassCode = nullptr;
        if (!CompileBlob(psSrc, "ps_5_0", 0, psCode) || !CompileBlob(psSrcB, "ps_5_0", 0, psCodeB)
            || !CompileBlob(psClassSrc, "ps_5_0", D3DCOMPILE_SKIP_OPTIMIZATION, psClassCode)) return false;
        if (!mustHr("CreatePS_A", r.Device->CreatePixelShader(psCode->GetBufferPointer(), psCode->GetBufferSize(), nullptr, &r.PsA))) return false;
        if (!mustHr("CreatePS_B", r.Device->CreatePixelShader(psCodeB->GetBufferPointer(), psCodeB->GetBufferSize(), nullptr, &r.PsB))) return false;
        if (!mustHr("CreatePsLinkage", r.Device->CreateClassLinkage(&r.PsLinkage))) return false;
        if (!mustHr("CreatePS_Class", r.Device->CreatePixelShader(psClassCode->GetBufferPointer(), psClassCode->GetBufferSize(), r.PsLinkage, &r.PsClass))) return false;
        if (!mustHr("CreatePS_CI1", r.PsLinkage->CreateClassInstance("PFoo1", 0, 0, 0, 0, &r.PsCi1))) return false;
        if (!mustHr("CreatePS_CI2", r.PsLinkage->CreateClassInstance("PFoo2", 0, 0, 0, 0, &r.PsCi2))) return false;
        r.Track(r.PsA); r.Track(r.PsB); r.Track(r.PsClass); r.Track(r.PsLinkage); r.Track(r.PsCi1); r.Track(r.PsCi2);
        std::printf("PS_CLASS_INTERFACE_SLOTS=%u\n", InterfaceSlotCount(psClassCode->GetBufferPointer(), psClassCode->GetBufferSize()));
        psCode->Release(); psCodeB->Release(); psClassCode->Release();

        D3D11_RENDER_TARGET_BLEND_DESC rtb{};
        rtb.BlendEnable = FALSE;
        rtb.SrcBlend = D3D11_BLEND_ONE; rtb.DestBlend = D3D11_BLEND_ZERO; rtb.BlendOp = D3D11_BLEND_OP_ADD;
        rtb.SrcBlendAlpha = D3D11_BLEND_ONE; rtb.DestBlendAlpha = D3D11_BLEND_ZERO; rtb.BlendOpAlpha = D3D11_BLEND_OP_ADD;
        rtb.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;

        D3D11_BLEND_DESC bd{};
        for (auto& rt : bd.RenderTarget) rt = rtb;
        if (!mustHr("CreateBlend_A", r.Device->CreateBlendState(&bd, &r.BlendA))) return false;

        rtb.BlendEnable = TRUE;
        rtb.SrcBlend = D3D11_BLEND_SRC_ALPHA; rtb.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        for (auto& rt : bd.RenderTarget) rt = rtb;
        bd.AlphaToCoverageEnable = TRUE;
        if (!mustHr("CreateBlend_B", r.Device->CreateBlendState(&bd, &r.BlendB))) return false;
        r.Track(r.BlendA); r.Track(r.BlendB);

        D3D11_DEPTH_STENCIL_DESC dsd{};
        dsd.DepthEnable = TRUE; dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL; dsd.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
        dsd.StencilEnable = TRUE; dsd.StencilReadMask = 0xFF; dsd.StencilWriteMask = 0xFF;
        dsd.FrontFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
        dsd.FrontFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
        dsd.FrontFace.StencilFailOp = D3D11_STENCIL_OP_KEEP;
        dsd.FrontFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;
        dsd.BackFace = dsd.FrontFace;
        if (!mustHr("CreateDepth_A", r.Device->CreateDepthStencilState(&dsd, &r.DepthA))) return false;
        dsd.DepthFunc = D3D11_COMPARISON_GREATER; dsd.StencilReadMask = 0x0F;
        if (!mustHr("CreateDepth_B", r.Device->CreateDepthStencilState(&dsd, &r.DepthB))) return false;
        r.Track(r.DepthA); r.Track(r.DepthB);

        D3D11_RASTERIZER_DESC rd{};
        rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_BACK;
        if (!mustHr("CreateRS_A", r.Device->CreateRasterizerState(&rd, &r.RsA))) return false;
        rd.FillMode = D3D11_FILL_WIREFRAME; rd.CullMode = D3D11_CULL_FRONT; rd.ScissorEnable = TRUE;
        if (!mustHr("CreateRS_B", r.Device->CreateRasterizerState(&rd, &r.RsB))) return false;
        r.Track(r.RsA); r.Track(r.RsB);

        return true;
    }

    void ApplyStateA(Resources& r, ID3D11DeviceContext* ctx)
    {
        ctx->IASetInputLayout(r.LayoutA);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        std::array<ID3D11Buffer*, 32> vbs{};
        vbs[0] = r.Vbs[0]; vbs[1] = r.Vbs[1]; vbs[7] = r.Vbs[2];
        ctx->IASetVertexBuffers(0, 32, vbs.data(), kStridesA.data(), kOffsetsA.data());
        ctx->IASetIndexBuffer(r.IbA, DXGI_FORMAT_R16_UINT, 0);

        ID3D11ClassInstance* vsInst[2]{ r.VsCi1, r.VsCi2 };
        ID3D11ClassInstance* psInst[2]{ r.PsCi1, r.PsCi2 };
        ctx->VSSetShader(r.VsClass, vsInst, 2);
        ctx->PSSetShader(r.PsClass, psInst, 2);

        std::array<ID3D11Buffer*, 14> vsCb{}; vsCb[0] = r.Cbs[0]; vsCb[3] = r.Cbs[1]; vsCb[13] = r.Cbs[2];
        std::array<ID3D11Buffer*, 14> psCb{}; psCb[1] = r.Cbs[3]; psCb[4] = r.Cbs[0]; psCb[12] = r.Cbs[1];
        ctx->VSSetConstantBuffers(0, 14, vsCb.data());
        ctx->PSSetConstantBuffers(0, 14, psCb.data());

        std::array<ID3D11ShaderResourceView*, 128> vsSrv{}; vsSrv[0] = r.VsSrvs[0]; vsSrv[7] = r.VsSrvs[1]; vsSrv[127] = r.VsSrvs[2];
        std::array<ID3D11ShaderResourceView*, 128> psSrv{}; psSrv[1] = r.PsSrvs[0]; psSrv[9] = r.PsSrvs[1]; psSrv[126] = r.PsSrvs[3];
        ctx->VSSetShaderResources(0, 128, vsSrv.data());
        ctx->PSSetShaderResources(0, 128, psSrv.data());

        std::array<ID3D11SamplerState*, 16> vsSamp{}; vsSamp[0] = r.Samplers[0]; vsSamp[5] = r.Samplers[1]; vsSamp[15] = r.Samplers[2];
        std::array<ID3D11SamplerState*, 16> psSamp{}; psSamp[2] = r.Samplers[3]; psSamp[8] = r.Samplers[0];
        ctx->VSSetSamplers(0, 16, vsSamp.data());
        ctx->PSSetSamplers(0, 16, psSamp.data());

        ctx->OMSetBlendState(r.BlendA, kFactorA.data(), 0xFFFFFFFFU);
        ctx->OMSetDepthStencilState(r.DepthA, 7U);
        ctx->RSSetState(r.RsA);
        ctx->RSSetViewports(3, kViewportsA.data());
        ctx->RSSetScissorRects(3, kRectsA.data());

        std::array<ID3D11RenderTargetView*, 8> rts{}; rts[0] = r.Rtvs[0]; rts[1] = r.Rtvs[1]; rts[5] = r.Rtvs[2];
        ctx->OMSetRenderTargets(8, rts.data(), r.DsvA);
    }

    void ApplyStateB(Resources& r, ID3D11DeviceContext* ctx)
    {
        ctx->IASetInputLayout(r.LayoutB);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        std::array<ID3D11Buffer*, 32> vbs{};
        vbs[0] = r.Vbs[3]; vbs[2] = r.Vbs[4]; vbs[8] = r.Vbs[5];
        ctx->IASetVertexBuffers(0, 32, vbs.data(), kStridesB.data(), kOffsetsB.data());
        ctx->IASetIndexBuffer(r.IbB, DXGI_FORMAT_R32_UINT, 16);

        ctx->VSSetShader(r.VsB, nullptr, 0);
        ctx->PSSetShader(r.PsB, nullptr, 0);

        std::array<ID3D11Buffer*, 14> vsCb{}; vsCb[2] = r.Cbs[2]; vsCb[5] = r.Cbs[3];
        std::array<ID3D11Buffer*, 14> psCb{}; psCb[0] = r.Cbs[1]; psCb[7] = r.Cbs[3];
        ctx->VSSetConstantBuffers(0, 14, vsCb.data());
        ctx->PSSetConstantBuffers(0, 14, psCb.data());

        std::array<ID3D11ShaderResourceView*, 128> vsSrv{}; vsSrv[2] = r.VsSrvs[3]; vsSrv[64] = r.VsSrvs[0];
        std::array<ID3D11ShaderResourceView*, 128> psSrv{}; psSrv[3] = r.PsSrvs[2]; psSrv[127] = r.PsSrvs[1];
        ctx->VSSetShaderResources(0, 128, vsSrv.data());
        ctx->PSSetShaderResources(0, 128, psSrv.data());

        std::array<ID3D11SamplerState*, 16> vsSamp{}; vsSamp[1] = r.Samplers[1]; vsSamp[9] = r.Samplers[3];
        std::array<ID3D11SamplerState*, 16> psSamp{}; psSamp[0] = r.Samplers[1]; psSamp[11] = r.Samplers[2];
        ctx->VSSetSamplers(0, 16, vsSamp.data());
        ctx->PSSetSamplers(0, 16, psSamp.data());

        ctx->OMSetBlendState(r.BlendB, kFactorB.data(), 0x00FF00FFU);
        ctx->OMSetDepthStencilState(r.DepthB, 99U);
        ctx->RSSetState(r.RsB);
        ctx->RSSetViewports(2, kViewportsB.data());
        ctx->RSSetScissorRects(4, kRectsB.data());

        std::array<ID3D11RenderTargetView*, 8> rts{}; rts[0] = r.Rtvs[3]; rts[1] = r.Rtvs[0]; rts[2] = r.Rtvs[1];
        ctx->OMSetRenderTargets(8, rts.data(), r.DsvB);
    }

    struct FakeContext
    {
        void** Vtable = nullptr;
        ID3D11DeviceContext* Real = nullptr;
        UINT SetCalls = 0;
        UINT ForbiddenGetCalls = 0;
        UINT GetCalls = 0;
        UINT ContextComCalls = 0;
        UINT VsGetCalls = 0;
        UINT PsGetCalls = 0;
        UINT VsInputCapacity = 0;
        UINT PsInputCapacity = 0;
        bool VsArraySeen = false;
        bool PsArraySeen = false;
        bool VsShaderOutputSeen = false;
        bool PsShaderOutputSeen = false;
        UINT VsFillOverride = 0;
        UINT PsFillOverride = 0;
        UINT VpPreOverride = 0;
        UINT VpFillOverride = 0;
        UINT ScPreOverride = 0;
        UINT ScFillOverride = 0;
    };

    static_assert(offsetof(FakeContext, Vtable) == 0);

    void* g_fakeVtable[115]{};

    FakeContext* AsFake(void* self) noexcept
    {
        return static_cast<FakeContext*>(self);
    }

    void FakeSetOrOtherSlot(void* self, ...) noexcept
    {
        ++AsFake(self)->SetCalls;
    }

    void FakeForbiddenGetSlot(void* self, ...) noexcept
    {
        ++AsFake(self)->ForbiddenGetCalls;
    }

    HRESULT FakeQI(void* self, const void*, void** out) noexcept
    {
        ++AsFake(self)->ContextComCalls;
        if (out != nullptr) *out = nullptr;
        return E_NOINTERFACE;
    }

    ULONG FakeAddRef(void* self) noexcept
    {
        ++AsFake(self)->ContextComCalls;
        return 1;
    }

    ULONG FakeRelease(void* self) noexcept
    {
        ++AsFake(self)->ContextComCalls;
        return 1;
    }

    void FakeVSGetConstantBuffers(void* self, UINT start, UINT num, ID3D11Buffer** out)
    { FakeContext* f = AsFake(self); ++f->GetCalls; f->Real->VSGetConstantBuffers(start, num, out); }
    void FakePSGetShaderResources(void* self, UINT start, UINT num, ID3D11ShaderResourceView** out)
    { FakeContext* f = AsFake(self); ++f->GetCalls; f->Real->PSGetShaderResources(start, num, out); }
    void FakePSGetSamplers(void* self, UINT start, UINT num, ID3D11SamplerState** out)
    { FakeContext* f = AsFake(self); ++f->GetCalls; f->Real->PSGetSamplers(start, num, out); }
    void FakePSGetConstantBuffers(void* self, UINT start, UINT num, ID3D11Buffer** out)
    { FakeContext* f = AsFake(self); ++f->GetCalls; f->Real->PSGetConstantBuffers(start, num, out); }
    void FakeIAGetInputLayout(void* self, ID3D11InputLayout** out)
    { FakeContext* f = AsFake(self); ++f->GetCalls; f->Real->IAGetInputLayout(out); }
    void FakeIAGetVertexBuffers(void* self, UINT start, UINT num, ID3D11Buffer** bufs, UINT* strides, UINT* offsets)
    { FakeContext* f = AsFake(self); ++f->GetCalls; f->Real->IAGetVertexBuffers(start, num, bufs, strides, offsets); }
    void FakeIAGetIndexBuffer(void* self, ID3D11Buffer** out, DXGI_FORMAT* fmt, UINT* off)
    { FakeContext* f = AsFake(self); ++f->GetCalls; f->Real->IAGetIndexBuffer(out, fmt, off); }
    void FakeIAGetPrimitiveTopology(void* self, D3D11_PRIMITIVE_TOPOLOGY* out)
    { FakeContext* f = AsFake(self); ++f->GetCalls; f->Real->IAGetPrimitiveTopology(out); }
    void FakeVSGetShaderResources(void* self, UINT start, UINT num, ID3D11ShaderResourceView** out)
    { FakeContext* f = AsFake(self); ++f->GetCalls; f->Real->VSGetShaderResources(start, num, out); }
    void FakeVSGetSamplers(void* self, UINT start, UINT num, ID3D11SamplerState** out)
    { FakeContext* f = AsFake(self); ++f->GetCalls; f->Real->VSGetSamplers(start, num, out); }
    void FakeOMGetRenderTargets(void* self, UINT num, ID3D11RenderTargetView** rts, ID3D11DepthStencilView** dsv)
    { FakeContext* f = AsFake(self); ++f->GetCalls; f->Real->OMGetRenderTargets(num, rts, dsv); }
    void FakeOMGetBlendState(void* self, ID3D11BlendState** blend, float* factor, UINT* mask)
    { FakeContext* f = AsFake(self); ++f->GetCalls; f->Real->OMGetBlendState(blend, factor, mask); }
    void FakeOMGetDepthStencilState(void* self, ID3D11DepthStencilState** ds, UINT* ref)
    { FakeContext* f = AsFake(self); ++f->GetCalls; f->Real->OMGetDepthStencilState(ds, ref); }
    void FakeRSGetState(void* self, ID3D11RasterizerState** out)
    { FakeContext* f = AsFake(self); ++f->GetCalls; f->Real->RSGetState(out); }

    void FakeVSGetShader(void* self, ID3D11VertexShader** shader, ID3D11ClassInstance** insts, UINT* num)
    {
        FakeContext* f = AsFake(self);
        ++f->GetCalls;
        ++f->VsGetCalls;
        f->VsShaderOutputSeen = f->VsShaderOutputSeen || shader != nullptr;
        if (insts != nullptr)
        {
            f->VsArraySeen = true;
            f->VsInputCapacity = num != nullptr ? *num : 0;
        }
        f->Real->VSGetShader(shader, insts, num);
        if (num != nullptr && insts != nullptr && f->VsFillOverride != 0)
        {
            *num = f->VsFillOverride;
        }
    }

    void FakePSGetShader(void* self, ID3D11PixelShader** shader, ID3D11ClassInstance** insts, UINT* num)
    {
        FakeContext* f = AsFake(self);
        ++f->GetCalls;
        ++f->PsGetCalls;
        f->PsShaderOutputSeen = f->PsShaderOutputSeen || shader != nullptr;
        if (insts != nullptr)
        {
            f->PsArraySeen = true;
            f->PsInputCapacity = num != nullptr ? *num : 0;
        }
        f->Real->PSGetShader(shader, insts, num);
        if (num != nullptr && insts != nullptr && f->PsFillOverride != 0)
        {
            *num = f->PsFillOverride;
        }
    }

    void FakeRSGetViewports(void* self, UINT* num, D3D11_VIEWPORT* arr)
    {
        FakeContext* f = AsFake(self);
        ++f->GetCalls;
        f->Real->RSGetViewports(num, arr);
        if (num != nullptr)
        {
            if (arr == nullptr && f->VpPreOverride != 0) *num = f->VpPreOverride;
            if (arr != nullptr && f->VpFillOverride != 0) *num = f->VpFillOverride;
        }
    }

    void FakeRSGetScissorRects(void* self, UINT* num, D3D11_RECT* arr)
    {
        FakeContext* f = AsFake(self);
        ++f->GetCalls;
        f->Real->RSGetScissorRects(num, arr);
        if (num != nullptr)
        {
            if (arr == nullptr && f->ScPreOverride != 0) *num = f->ScPreOverride;
            if (arr != nullptr && f->ScFillOverride != 0) *num = f->ScFillOverride;
        }
    }

    void InitFakeVtable()
    {
        for (auto& slot : g_fakeVtable) slot = reinterpret_cast<void*>(&FakeSetOrOtherSlot);
        g_fakeVtable[0] = reinterpret_cast<void*>(&FakeQI);
        g_fakeVtable[1] = reinterpret_cast<void*>(&FakeAddRef);
        g_fakeVtable[2] = reinterpret_cast<void*>(&FakeRelease);
        g_fakeVtable[72] = reinterpret_cast<void*>(&FakeVSGetConstantBuffers);
        g_fakeVtable[73] = reinterpret_cast<void*>(&FakePSGetShaderResources);
        g_fakeVtable[74] = reinterpret_cast<void*>(&FakePSGetShader);
        g_fakeVtable[75] = reinterpret_cast<void*>(&FakePSGetSamplers);
        g_fakeVtable[76] = reinterpret_cast<void*>(&FakeVSGetShader);
        g_fakeVtable[77] = reinterpret_cast<void*>(&FakePSGetConstantBuffers);
        g_fakeVtable[78] = reinterpret_cast<void*>(&FakeIAGetInputLayout);
        g_fakeVtable[79] = reinterpret_cast<void*>(&FakeIAGetVertexBuffers);
        g_fakeVtable[80] = reinterpret_cast<void*>(&FakeIAGetIndexBuffer);
        g_fakeVtable[83] = reinterpret_cast<void*>(&FakeIAGetPrimitiveTopology);
        g_fakeVtable[84] = reinterpret_cast<void*>(&FakeVSGetShaderResources);
        g_fakeVtable[85] = reinterpret_cast<void*>(&FakeVSGetSamplers);
        g_fakeVtable[89] = reinterpret_cast<void*>(&FakeOMGetRenderTargets);
        g_fakeVtable[91] = reinterpret_cast<void*>(&FakeOMGetBlendState);
        g_fakeVtable[92] = reinterpret_cast<void*>(&FakeOMGetDepthStencilState);
        g_fakeVtable[94] = reinterpret_cast<void*>(&FakeRSGetState);
        g_fakeVtable[95] = reinterpret_cast<void*>(&FakeRSGetViewports);
        g_fakeVtable[96] = reinterpret_cast<void*>(&FakeRSGetScissorRects);

        const UINT forbiddenGets[] = { 81, 82, 86, 87, 88, 90, 93, 97, 98, 99, 100, 101, 102, 103, 104, 105, 106, 107, 108, 109 };
        for (UINT slot : forbiddenGets) g_fakeVtable[slot] = reinterpret_cast<void*>(&FakeForbiddenGetSlot);
    }

    ID3D11DeviceContext* FakePtr(FakeContext& f) noexcept
    {
        return reinterpret_cast<ID3D11DeviceContext*>(&f);
    }

    void ApplyVsInstOnly(Resources& r, ID3D11DeviceContext* ctx, ID3D11ClassInstance* a, ID3D11ClassInstance* b)
    {
        ID3D11ClassInstance* inst[2]{ a, b };
        ctx->VSSetShader(r.VsClass, inst, 2);
    }

    void ApplyPsInstOnly(Resources& r, ID3D11DeviceContext* ctx, ID3D11ClassInstance* a, ID3D11ClassInstance* b)
    {
        ID3D11ClassInstance* inst[2]{ a, b };
        ctx->PSSetShader(r.PsClass, inst, 2);
    }

    void VbArrayA(Resources& r, std::array<ID3D11Buffer*, 32>& vbs)
    {
        vbs.fill(nullptr);
        vbs[0] = r.Vbs[0]; vbs[1] = r.Vbs[1]; vbs[7] = r.Vbs[2];
    }

    using MutateFn = void (*)(Resources&, ID3D11DeviceContext*);

    struct MutationCase
    {
        const char* Name;
        MutateFn Apply;
    };

    const MutationCase kMutations[] = {
        { "IA.InputLayout", [](Resources& r, ID3D11DeviceContext* c) { c->IASetInputLayout(r.LayoutB); } },
        { "IA.Topology", [](Resources&, ID3D11DeviceContext* c) { c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST); } },
        { "IA.VertexBufferPointers", [](Resources& r, ID3D11DeviceContext* c) { std::array<ID3D11Buffer*, 32> v{}; VbArrayA(r, v); v[0] = r.Vbs[4]; c->IASetVertexBuffers(0, 32, v.data(), kStridesA.data(), kOffsetsA.data()); } },
        { "IA.VertexBufferStrides", [](Resources& r, ID3D11DeviceContext* c) { std::array<ID3D11Buffer*, 32> v{}; VbArrayA(r, v); auto s = kStridesA; s[0] += 4; c->IASetVertexBuffers(0, 32, v.data(), s.data(), kOffsetsA.data()); } },
        { "IA.VertexBufferOffsets", [](Resources& r, ID3D11DeviceContext* c) { std::array<ID3D11Buffer*, 32> v{}; VbArrayA(r, v); auto o = kOffsetsA; o[1] = 16; c->IASetVertexBuffers(0, 32, v.data(), kStridesA.data(), o.data()); } },
        { "IA.IndexBufferPointer", [](Resources& r, ID3D11DeviceContext* c) { c->IASetIndexBuffer(r.IbB, DXGI_FORMAT_R16_UINT, 0); } },
        { "IA.IndexBufferFormat", [](Resources& r, ID3D11DeviceContext* c) { c->IASetIndexBuffer(r.IbA, DXGI_FORMAT_R32_UINT, 0); } },
        { "IA.IndexBufferOffset", [](Resources& r, ID3D11DeviceContext* c) { c->IASetIndexBuffer(r.IbA, DXGI_FORMAT_R16_UINT, 8); } },
        { "VS.Shader", [](Resources& r, ID3D11DeviceContext* c) { c->VSSetShader(r.VsB, nullptr, 0); } },
        { "VS.ClassInstancesOrder", [](Resources& r, ID3D11DeviceContext* c) { ApplyVsInstOnly(r, c, r.VsCi2, r.VsCi1); } },
        { "PS.Shader", [](Resources& r, ID3D11DeviceContext* c) { c->PSSetShader(r.PsB, nullptr, 0); } },
        { "PS.ClassInstancesOrder", [](Resources& r, ID3D11DeviceContext* c) { ApplyPsInstOnly(r, c, r.PsCi2, r.PsCi1); } },
        { "VS.ConstantBuffers", [](Resources& r, ID3D11DeviceContext* c) { ID3D11Buffer* b[1]{ r.Cbs[2] }; c->VSSetConstantBuffers(2, 1, b); } },
        { "PS.ConstantBuffers", [](Resources& r, ID3D11DeviceContext* c) { ID3D11Buffer* b[1]{ r.Cbs[2] }; c->PSSetConstantBuffers(5, 1, b); } },
        { "VS.ShaderResources", [](Resources& r, ID3D11DeviceContext* c) { ID3D11ShaderResourceView* s[1]{ r.VsSrvs[3] }; c->VSSetShaderResources(2, 1, s); } },
        { "PS.ShaderResources", [](Resources& r, ID3D11DeviceContext* c) { ID3D11ShaderResourceView* s[1]{ r.PsSrvs[2] }; c->PSSetShaderResources(20, 1, s); } },
        { "VS.Samplers", [](Resources& r, ID3D11DeviceContext* c) { ID3D11SamplerState* s[1]{ r.Samplers[3] }; c->VSSetSamplers(3, 1, s); } },
        { "PS.Samplers", [](Resources& r, ID3D11DeviceContext* c) { ID3D11SamplerState* s[1]{ r.Samplers[1] }; c->PSSetSamplers(7, 1, s); } },
        { "OM.BlendState", [](Resources& r, ID3D11DeviceContext* c) { c->OMSetBlendState(r.BlendB, kFactorA.data(), 0xFFFFFFFFU); } },
        { "OM.BlendFactor", [](Resources& r, ID3D11DeviceContext* c) { c->OMSetBlendState(r.BlendA, kFactorB.data(), 0xFFFFFFFFU); } },
        { "OM.SampleMask", [](Resources& r, ID3D11DeviceContext* c) { c->OMSetBlendState(r.BlendA, kFactorA.data(), 0x00FFFFFFU); } },
        { "OM.DepthStencilState", [](Resources& r, ID3D11DeviceContext* c) { c->OMSetDepthStencilState(r.DepthB, 7U); } },
        { "OM.StencilRef", [](Resources& r, ID3D11DeviceContext* c) { c->OMSetDepthStencilState(r.DepthA, 42U); } },
        { "RS.RasterizerState", [](Resources& r, ID3D11DeviceContext* c) { c->RSSetState(r.RsB); } },
        { "RS.ViewportValues", [](Resources&, ID3D11DeviceContext* c) { c->RSSetViewports(3, kViewportsB.data()); } },
        { "RS.ViewportCount", [](Resources&, ID3D11DeviceContext* c) { c->RSSetViewports(2, kViewportsA.data()); } },
        { "RS.ScissorValues", [](Resources&, ID3D11DeviceContext* c) { c->RSSetScissorRects(3, kRectsB.data()); } },
        { "RS.ScissorCount", [](Resources&, ID3D11DeviceContext* c) { c->RSSetScissorRects(2, kRectsA.data()); } },
        { "OM.RenderTargetViews", [](Resources& r, ID3D11DeviceContext* c) { std::array<ID3D11RenderTargetView*, 8> rt{}; rt[0] = r.Rtvs[3]; rt[1] = r.Rtvs[1]; rt[5] = r.Rtvs[2]; c->OMSetRenderTargets(8, rt.data(), r.DsvA); } },
        { "OM.DepthStencilView", [](Resources& r, ID3D11DeviceContext* c) { std::array<ID3D11RenderTargetView*, 8> rt{}; rt[0] = r.Rtvs[0]; rt[1] = r.Rtvs[1]; rt[5] = r.Rtvs[2]; c->OMSetRenderTargets(8, rt.data(), r.DsvB); } }
    };

    void TestNonRestoringAndEquality(Resources& r)
    {
        ++g_cases;
        ApplyStateA(r, r.Context);
        D3D11StateSnapshot refA{};
        D3D11StateSnapshot before{};
        D3D11StateSnapshot after{};

        Expect(refA.Capture(r.Context) == D3D11StateStatus::Success, "refA capture A");
        const ULONG psRefBefore = RefCount(r.PsClass);
        const ULONG ciRefBefore = RefCount(r.PsCi1);
        const ULONG rtRefBefore = RefCount(r.Rtvs[0]);

        Expect(!before.IsCaptured(), "fresh snapshot not captured");
        Expect(!before.Restore(r.Context), "uncaptured restore rejected");
        Expect(!before.Compare(r.Context), "uncaptured live compare false");
        Expect(!before.Compare(refA), "uncaptured snapshot compare false");
        Expect(before.GetStatus() == D3D11StateStatus::Success, "fresh status Success");

        Expect(before.Capture(r.Context) == D3D11StateStatus::Success, "before capture A");
        Expect(before.IsCaptured() && before.GetStatus() == D3D11StateStatus::Success, "before valid status");
        Expect(before.Compare(refA) && refA.Compare(before), "two A snapshots equal");
        Expect(before.Compare(r.Context), "live Compare equal for unchanged context");
        Expect(before.Compare(r.Context), "second live Compare equal");
        Expect(RefCount(r.PsClass) == psRefBefore + 1, "only before holds +1 PS shader ref after live compares");
        Expect(RefCount(r.PsCi1) == ciRefBefore + 1, "only before holds +1 PS class instance ref after live compares");
        Expect(RefCount(r.Rtvs[0]) == rtRefBefore + 1, "only before holds +1 RTV ref after live compares");
        Expect(refA.Compare(r.Context), "refA live Compare unchanged after operations");

        before.Release();
        Expect(!before.IsCaptured() && before.GetStatus() == D3D11StateStatus::Success, "released before state reset");
        before.Release();
        Expect(RefCount(r.PsClass) == psRefBefore && RefCount(r.PsCi1) == ciRefBefore && RefCount(r.Rtvs[0]) == rtRefBefore,
            "Release twice releases Get refs exactly once");
        Expect(refA.Compare(r.Context), "capture/compare/release did not alter current pipeline state");

        ApplyStateB(r, r.Context);
        const ULONG ciControlB = RefCount(r.PsCi1);
        ApplyStateA(r, r.Context);
        const ULONG ciBeforeTempBlock = RefCount(r.PsCi1);
        {
            D3D11StateSnapshot tempDtor{};
            (void)tempDtor.Capture(r.Context);
            Expect(RefCount(r.PsCi1) == ciBeforeTempBlock + 1, "temp snapshot holds +1 class instance ref while alive");
            ApplyStateB(r, r.Context);
        }
        const ULONG ciAfterTempDtor = RefCount(r.PsCi1);
        D3D11StateSnapshot refB{};
        (void)refB.Capture(r.Context);
        Expect(refB.Compare(r.Context) && !refB.Compare(refA), "snapshot destructor releases without restoring A over B");
        Expect(ciAfterTempDtor == ciControlB, "temp snapshot destructor released its refs back to identical context-B baseline");
        refB.Release();
        Expect(refA.Restore(r.Context), "restore A back onto context after destructor test");
        Expect(refA.Compare(r.Context), "restored A matches refA after destructor test");

        (void)after.Capture(r.Context);
        Expect(after.Compare(refA), "after capture equals A");
        after.Release();
        refA.Release();
    }

    void TestScopeAllStateClassesAndRefs(Resources& r)
    {
        ++g_cases;
        ApplyStateA(r, r.Context);
        D3D11StateSnapshot refA{};
        Expect(refA.Capture(r.Context) == D3D11StateStatus::Success, "scope refA capture");

        std::array<ULONG, 4> trackedARefs{
            RefCount(r.LayoutA), RefCount(r.BlendA), RefCount(r.PsCi1), RefCount(r.Rtvs[0])
        };

        {
            D3D11StateScope scope(r.Context);
            Expect(scope.IsCaptured() && scope.GetStatus() == D3D11StateStatus::Success, "scope captured on construction");
            Expect(RefCount(r.LayoutA) == trackedARefs[0] + 1, "scope holds input layout ref while active");
            Expect(RefCount(r.PsCi1) == trackedARefs[2] + 1, "scope holds class instance ref while active");
            Expect(refA.Compare(r.Context), "scope construction itself does not alter pipeline");

            ApplyStateB(r, r.Context);
            Expect(!refA.Compare(r.Context), "State B differs from State A before scope exit");

            ID3D11InputLayout* gotLayout = nullptr;
            r.Context->IAGetInputLayout(&gotLayout);
            Expect(gotLayout == r.LayoutB, "in-context layout is B inside scope");
            SafeRelease(gotLayout);
        }

        Expect(refA.Compare(r.Context), "scope destructor restored every captured state class");
        Expect(RefCount(r.LayoutA) == trackedARefs[0] && RefCount(r.BlendA) == trackedARefs[1]
            && RefCount(r.PsCi1) == trackedARefs[2] && RefCount(r.Rtvs[0]) == trackedARefs[3],
            "scope destructor released all held A refs after restore");

        ID3D11InputLayout* layout = nullptr;
        r.Context->IAGetInputLayout(&layout);
        Expect(layout == r.LayoutA, "direct Get confirms LayoutA restored");
        SafeRelease(layout);

        D3D11_PRIMITIVE_TOPOLOGY topo{};
        r.Context->IAGetPrimitiveTopology(&topo);
        Expect(topo == D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, "direct Get confirms topology restored");

        ID3D11Buffer* ib = nullptr; DXGI_FORMAT fmt{}; UINT off = 0;
        r.Context->IAGetIndexBuffer(&ib, &fmt, &off);
        Expect(ib == r.IbA && fmt == DXGI_FORMAT_R16_UINT && off == 0, "direct Get confirms index buffer/format/offset restored");
        SafeRelease(ib);

        ID3D11VertexShader* vs = nullptr;
        ID3D11ClassInstance* vsInst[8]{};
        UINT vsCount = 8;
        r.Context->VSGetShader(&vs, vsInst, &vsCount);
        Expect(vs == r.VsClass && vsCount == 2 && vsInst[0] == r.VsCi1 && vsInst[1] == r.VsCi2,
            "direct Get confirms VS class shader and instance order restored");
        SafeRelease(vs);
        for (auto& p : vsInst) SafeRelease(p);

        ID3D11PixelShader* ps = nullptr;
        ID3D11ClassInstance* psInst[8]{};
        UINT psCount = 8;
        r.Context->PSGetShader(&ps, psInst, &psCount);
        Expect(ps == r.PsClass && psCount == 2 && psInst[0] == r.PsCi1 && psInst[1] == r.PsCi2,
            "direct Get confirms PS class shader and instance order restored");
        SafeRelease(ps);
        for (auto& p : psInst) SafeRelease(p);

        ID3D11BlendState* blend = nullptr; float factor[4]{}; UINT mask = 0;
        r.Context->OMGetBlendState(&blend, factor, &mask);
        Expect(blend == r.BlendA && std::memcmp(factor, kFactorA.data(), sizeof(float) * 4) == 0 && mask == 0xFFFFFFFFU,
            "direct Get confirms blend state/factor/mask restored");
        SafeRelease(blend);

        ID3D11DepthStencilState* ds = nullptr; UINT sref = 0;
        r.Context->OMGetDepthStencilState(&ds, &sref);
        Expect(ds == r.DepthA && sref == 7U, "direct Get confirms depth-stencil state/ref restored");
        SafeRelease(ds);

        ID3D11RasterizerState* rs = nullptr;
        r.Context->RSGetState(&rs);
        Expect(rs == r.RsA, "direct Get confirms rasterizer state restored");
        SafeRelease(rs);

        UINT vpCount = 16; D3D11_VIEWPORT vps[16]{};
        r.Context->RSGetViewports(&vpCount, vps);
        Expect(vpCount == 3 && std::memcmp(vps, kViewportsA.data(), 3 * sizeof(D3D11_VIEWPORT)) == 0,
            "direct Get confirms viewports count and values restored");

        UINT scCount = 16; D3D11_RECT scs[16]{};
        r.Context->RSGetScissorRects(&scCount, scs);
        Expect(scCount == 3 && std::memcmp(scs, kRectsA.data(), 3 * sizeof(D3D11_RECT)) == 0,
            "direct Get confirms scissors count and values restored");

        ID3D11RenderTargetView* rts[8]{}; ID3D11DepthStencilView* dsv = nullptr;
        r.Context->OMGetRenderTargets(8, rts, &dsv);
        Expect(rts[0] == r.Rtvs[0] && rts[1] == r.Rtvs[1] && rts[2] == nullptr && rts[5] == r.Rtvs[2] && dsv == r.DsvA,
            "direct Get confirms RTVs and DSV restored");
        for (auto& p : rts) SafeRelease(p);
        SafeRelease(dsv);

        refA.Release();
    }

    void TestCompareAllMutations(Resources& r)
    {
        ++g_cases;
        std::size_t detectedBoth = 0;
        std::size_t detectedSnapshot = 0;
        std::size_t nonRestoring = 0;

        for (const MutationCase& mc : kMutations)
        {
            ApplyStateA(r, r.Context);
            D3D11StateSnapshot refA{};
            D3D11StateSnapshot mutated{};
            (void)refA.Capture(r.Context);
            mc.Apply(r, r.Context);
            (void)mutated.Capture(r.Context);

            const bool eqSnap = refA.Compare(mutated);
            const bool eqLive = refA.Compare(r.Context);
            if (!eqSnap && !eqLive) ++detectedBoth;
            if (!eqSnap) ++detectedSnapshot;
            if (mutated.Compare(r.Context)) ++nonRestoring;

            Expect(!eqSnap, "snapshot Compare detected mutation");
            Expect(!eqLive, "live Compare detected mutation");
            Expect(mutated.Compare(r.Context), "mutated reference still matches context after failed compares (non-restoring)");
            Expect(refA.Compare(refA) && mutated.Compare(mutated), "self comparison equality");

            refA.Release();
            mutated.Release();
            Expect(!refA.IsCaptured() && !mutated.IsCaptured(), "mutation snapshots released");
        }

        std::printf("MUTATION_CASES=%llu DETECTED_BOTH=%llu DETECTED_SNAPSHOT=%llu NON_RESTORING=%llu\n",
            static_cast<unsigned long long>(sizeof(kMutations) / sizeof(kMutations[0])),
            static_cast<unsigned long long>(detectedBoth),
            static_cast<unsigned long long>(detectedSnapshot),
            static_cast<unsigned long long>(nonRestoring));
        Expect(detectedBoth == sizeof(kMutations) / sizeof(kMutations[0]), "all 30 state sub-mutations detected by both Compare overloads");
        ApplyStateA(r, r.Context);
    }

    void TestClassInstanceTransitions(Resources& r)
    {
        ++g_cases;
        ApplyStateA(r, r.Context);
        D3D11StateSnapshot refA{};
        (void)refA.Capture(r.Context);

        const ULONG vsCi1Base = RefCount(r.VsCi1);
        const ULONG psCi2Base = RefCount(r.PsCi2);

        {
            D3D11StateScope scope(r.Context);
            ApplyVsInstOnly(r, r.Context, r.VsCi2, r.VsCi1);
            ApplyPsInstOnly(r, r.Context, r.PsCi2, r.PsCi1);
            Expect(!refA.Compare(r.Context), "class instance order swap detected with scope open");
            ApplyStateB(r, r.Context);
            Expect(!refA.Compare(r.Context), "class instance count 2->0 via State B detected");
        }

        Expect(refA.Compare(r.Context), "scope restored non-empty VS/PS class instances after transitions");
        Expect(RefCount(r.VsCi1) == vsCi1Base && RefCount(r.PsCi2) == psCi2Base,
            "class instance Get refs fully released after scope transitions");
        refA.Release();

        UINT vsN = 0; ID3D11VertexShader* vsDummy = nullptr;
        r.Context->VSGetShader(&vsDummy, nullptr, &vsN);
        SafeRelease(vsDummy);
        ID3D11ClassInstance* vsArr[256]{};
        ID3D11VertexShader* vsDummy2 = nullptr;
        r.Context->VSGetShader(&vsDummy2, vsArr, &vsN);
        SafeRelease(vsDummy2);
        Expect(vsN == 2 && vsArr[0] == r.VsCi1 && vsArr[1] == r.VsCi2, "independent GetShader verifies VS instances [Ci1,Ci2]");
        for (auto& p : vsArr) SafeRelease(p);
    }

    void TestSingleQueryShaderCapture(Resources& r)
    {
        ++g_cases;
        ApplyStateA(r, r.Context);
        D3D11StateSnapshot reference{};
        Expect(reference.Capture(r.Context) == D3D11StateStatus::Success, "single-query reference capture");

        FakeContext context{};
        context.Vtable = g_fakeVtable;
        context.Real = r.Context;
        D3D11StateSnapshot snapshot{};
        Expect(snapshot.Capture(FakePtr(context)) == D3D11StateStatus::Success,
            "single-query fake capture succeeds");
        Expect(context.VsGetCalls == 1 && context.PsGetCalls == 1,
            "Capture performs exactly one VSGetShader and one PSGetShader");
        Expect(context.VsArraySeen && context.PsArraySeen,
            "Capture supplies non-null VS/PS class-instance arrays");
        Expect(context.VsShaderOutputSeen && context.PsShaderOutputSeen,
            "Capture supplies non-null VS/PS shader output pointers");
        Expect(context.VsInputCapacity == D3D11StateSnapshot::MaxClassInstancesPerStage
            && context.PsInputCapacity == D3D11StateSnapshot::MaxClassInstancesPerStage,
            "Capture supplies the fixed 256-entry class-instance capacity");
        Expect(snapshot.Compare(reference), "single-query capture preserves complete State A");
        snapshot.Release();
        reference.Release();
    }

    void TestNullAndReuse(Resources& r)
    {
        ++g_cases;
        ApplyStateA(r, r.Context);
        D3D11StateSnapshot refA{};
        D3D11StateSnapshot snap{};
        (void)refA.Capture(r.Context);

        Expect(snap.Capture(nullptr) == D3D11StateStatus::NullContext, "null Capture returns NullContext");
        Expect(!snap.IsCaptured() && snap.GetStatus() == D3D11StateStatus::NullContext, "null Capture marks uncaptured with NullContext status");
        Expect(!snap.Restore(r.Context) && !snap.Restore(nullptr), "null-captured snapshot cannot restore");
        snap.Release();
        snap.Release();
        Expect(refA.Compare(r.Context), "null capture and release left pipeline unchanged");

        (void)snap.Capture(r.Context);
        const ULONG vsRefHeld = RefCount(r.VsClass);
        ApplyStateB(r, r.Context);
        Expect(snap.Capture(r.Context) == D3D11StateStatus::Success, "Capture on populated snapshot reuses safely");
        Expect(snap.Compare(r.Context) && !snap.Compare(refA), "reused snapshot holds new B state not old A state");
        Expect(RefCount(r.VsClass) == vsRefHeld - 1, "reuse released old A shader ref and captured B ref once");
        snap.Release();

        (void)snap.Capture(r.Context); // context currently B
        ApplyStateA(r, r.Context);
        const ULONG aBlendBase = RefCount(r.BlendA);
        const ULONG bBlendHeldBySnap = RefCount(r.BlendB);
        Expect(snap.Capture(nullptr) == D3D11StateStatus::NullContext, "null Capture on populated snapshot fails cleanly");
        Expect(!snap.IsCaptured() && snap.GetStatus() == D3D11StateStatus::NullContext, "null Capture on populated leaves uncaptured");
        Expect(!snap.Restore(r.Context), "failed null Capture leaves nothing restorable");
        Expect(refA.Compare(r.Context), "Restore after failed null Capture performed zero Set calls");
        Expect(RefCount(r.BlendB) == bBlendHeldBySnap - 1 && RefCount(r.BlendA) == aBlendBase,
            "failed null Capture released prior captured B blend ref and did not touch A blend");

        {
            D3D11StateScope nullScope(nullptr);
            Expect(!nullScope.IsCaptured() && nullScope.GetStatus() == D3D11StateStatus::NullContext, "null scope constructor status");
            Expect(refA.Compare(r.Context), "null scope leaves pipeline unchanged while alive");
        }
        Expect(refA.Compare(r.Context), "null scope destructor performs zero restores");
        refA.Release();
        snap.Release();
    }

    void TestFakeFailurePaths(Resources& r)
    {
        ++g_cases;
        ApplyStateA(r, r.Context);
        D3D11StateSnapshot refA{};
        (void)refA.Capture(r.Context);
        const ULONG vsShaderRef = RefCount(r.VsClass);
        const ULONG psShaderRef = RefCount(r.PsClass);
        const ULONG blendRef = RefCount(r.BlendA);

        const auto runFail = [&](const char* label, FakeContext& fc, D3D11StateStatus expected)
        {
            FakeContext fresh = fc;
            fresh.Vtable = g_fakeVtable;
            fresh.Real = r.Context;
            D3D11StateSnapshot snap{};
            const D3D11StateStatus st = snap.Capture(FakePtr(fresh));
            Expect(st == expected, label);
            Expect(!snap.IsCaptured() && snap.GetStatus() == expected, "failed capture leaves uncaptured state and status");
            Expect(fresh.SetCalls == 0, "failed capture performed zero Set calls on fake context");
            Expect(fresh.ForbiddenGetCalls == 0, "failed capture touched zero forbidden GS/HS/DS/SO/predication/UAV Gets");
            Expect(fresh.ContextComCalls == 0, "failed capture did zero QI/AddRef/Release on context itself");
            Expect(!snap.Restore(FakePtr(fresh)), "failed capture Restore returns false on fake context");
            Expect(fresh.SetCalls == 0, "Restore on failed capture performed zero Set calls");
            Expect(snap.Compare(FakePtr(fresh)) == false, "failed capture live Compare returns false without Get calls");
            snap.Release();
            snap.Release();
            Expect(refA.Compare(r.Context), "failed fake capture did not change real pipeline state");
        };

        // 1. VS returned class-instance count over capacity
        FakeContext fc1{}; fc1.VsFillOverride = 300;
        runFail("VS returned 300 -> CapacityExceeded", fc1, D3D11StateStatus::CapacityExceeded);

        // 2. PS returned class-instance count over capacity
        FakeContext fc2{}; fc2.PsFillOverride = 257;
        runFail("PS returned 257 -> CapacityExceeded", fc2, D3D11StateStatus::CapacityExceeded);

        // 3. Viewport pre-query overflow (>16)
        FakeContext fc3{}; fc3.VpPreOverride = 17;
        runFail("Viewport pre-query 17 -> CapacityExceeded", fc3, D3D11StateStatus::CapacityExceeded);

        // 4. Viewport count mismatch
        FakeContext fc4{}; fc4.VpPreOverride = 4;
        runFail("Viewport pre=4 fill=3 -> IncompleteCapture", fc4, D3D11StateStatus::IncompleteCapture);

        // 5. Scissor pre-query overflow
        FakeContext fc5{}; fc5.ScPreOverride = 17;
        runFail("Scissor pre-query 17 -> CapacityExceeded", fc5, D3D11StateStatus::CapacityExceeded);

        // 6. Scissor mismatch
        FakeContext fc6{}; fc6.ScPreOverride = 4;
        runFail("Scissor pre=4 fill=3 -> IncompleteCapture", fc6, D3D11StateStatus::IncompleteCapture);

        // 7. Overflow after prior state groups acquired refs: verify all partial Get refs released via RefCount baselines
        {
            FakeContext fLate{};
            fLate.VpPreOverride = 20;
            fLate.Vtable = g_fakeVtable;
            fLate.Real = r.Context;
            D3D11StateSnapshot lateSnap{};
            (void)lateSnap.Capture(FakePtr(fLate));
            lateSnap.Release();
        }
        Expect(RefCount(r.VsClass) == vsShaderRef && RefCount(r.PsClass) == psShaderRef && RefCount(r.BlendA) == blendRef,
            "late failure after shader/blend acquisition released all partial Get refs");

        // 8. Scope constructed on overflowing fake context: never restores partial state on destruction
        {
            FakeContext fScope{};
            fScope.PsFillOverride = 999;
            fScope.Vtable = g_fakeVtable;
            fScope.Real = r.Context;
            D3D11StateScope scope(FakePtr(fScope));
            Expect(!scope.IsCaptured() && scope.GetStatus() == D3D11StateStatus::CapacityExceeded, "overflow scope uncaptured status");
            ApplyStateB(r, r.Context);
            Expect(fScope.SetCalls == 0, "incomplete scope performed zero Sets before destruction");
        }
        Expect(refA.Compare(r.Context) == false, "incomplete scope destructor did not restore partial state over B");
        // Restore A explicitly for following tests
        (void)refA.Restore(r.Context);
        Expect(refA.Compare(r.Context), "refA restore back to A works after negative scope test");
        Expect(RefCount(r.VsClass) == vsShaderRef && RefCount(r.PsClass) == psShaderRef && RefCount(r.BlendA) == blendRef,
            "all ref counts match pre-failure baseline");

        refA.Release();
    }

    bool EarlyReturnScope(Resources& r, bool doEarlyReturn)
    {
        D3D11StateScope scope(r.Context);
        ApplyStateB(r, r.Context);
        if (doEarlyReturn)
        {
            return scope.IsCaptured();
        }
        return false;
    }

    void ThrowingScope(Resources& r)
    {
        D3D11StateScope scope(r.Context);
        ApplyStateB(r, r.Context);
        throw 42;
    }

    struct CustomError { int Code; };

    void ThrowingStructScope(Resources& r)
    {
        D3D11StateScope scope(r.Context);
        ApplyStateB(r, r.Context);
        throw CustomError{ 7 };
    }

    void TestExceptionEarlyExitNested(Resources& r)
    {
        ++g_cases;
        ApplyStateA(r, r.Context);
        D3D11StateSnapshot refA{};
        (void)refA.Capture(r.Context);
        const ULONG psCiRef = RefCount(r.PsCi1);

        Expect(EarlyReturnScope(r, true), "early-return helper scope captured");
        Expect(refA.Compare(r.Context), "early return restored all state");
        Expect(!EarlyReturnScope(r, false), "normal-return helper returned false branch");
        Expect(refA.Compare(r.Context), "normal function return restored all state");

        bool caughtInt = false;
        try { ThrowingScope(r); } catch (int value) { caughtInt = (value == 42); }
        Expect(caughtInt, "caught int exception from scope body");
        Expect(refA.Compare(r.Context), "exception unwinding restored all state");

        bool caughtStruct = false;
        try { ThrowingStructScope(r); } catch (const CustomError& e) { caughtStruct = (e.Code == 7); }
        Expect(caughtStruct, "caught custom struct exception from scope body");
        Expect(refA.Compare(r.Context), "struct exception unwinding restored all state");

        {
            D3D11StateScope outer(r.Context);
            ApplyStateB(r, r.Context);
            D3D11StateSnapshot refB{};
            (void)refB.Capture(r.Context);
            {
                D3D11StateScope inner(r.Context);
                ApplyVsInstOnly(r, r.Context, r.VsCi2, r.VsCi1);
                ApplyStateA(r, r.Context); // note full A differs from B
                ApplyStateB(r, r.Context);
                ApplyVsInstOnly(r, r.Context, r.VsCi2, r.VsCi1);
                Expect(!refB.Compare(r.Context), "inner mutated away from B");
            }
            Expect(refB.Compare(r.Context), "inner scope restored B inside outer B scope");
            refB.Release();
        }
        Expect(refA.Compare(r.Context), "nested scopes restore outer A state");
        Expect(RefCount(r.PsCi1) == psCiRef, "nested/exception scopes left zero net ref change");
        refA.Release();
    }

    void TestReaderPassThrough(Resources& r)
    {
        ++g_cases;
        using namespace RE::BSGraphics;
        ApplyStateA(r, r.Context);

        alignas(16) std::array<std::byte, 0x120> geometry{};
        const std::array<float, 16> world{
            1.0F, 0.0F, 0.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F,
            0.0F, 0.0F, 1.0F, 0.0F, 10.0F, 20.0F, 30.0F, 1.0F
        };
        const std::array<float, 16> prevWorld{
            1.0F, 0.0F, 0.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F,
            0.0F, 0.0F, 1.0F, 0.0F, 9.0F, 19.0F, 29.0F, 1.0F
        };
        std::memcpy(geometry.data() + EngineFrameReader::WorldTransformOffset, world.data(), sizeof(world));
        std::memcpy(geometry.data() + EngineFrameReader::PreviousWorldTransformOffset, prevWorld.data(), sizeof(prevWorld));

        RendererShadowState shadow{};
        shadow.viewport.topLeftX = 2.0F;
        shadow.viewport.topLeftY = 3.0F;
        shadow.viewport.width = 1280.0F;
        shadow.viewport.height = 720.0F;
        shadow.viewport.minDepth = 0.0F;
        shadow.viewport.maxDepth = 1.0F;

        RendererData rd{};
        RenderTargetManager mgr{};
        rd.shadowState = &shadow;

        // Use real WARP views as non-owning borrowed pointers (never AddRef/Release by reader or snapshot beyond its own Gets).
        constexpr std::size_t scenePhysical = 7;
        constexpr std::size_t motionPhysical = 11;
        constexpr std::size_t depthPhysical = 5;
        mgr.renderTargetIDs[EngineFrameReader::SceneColorLogicalId] = static_cast<std::uint32_t>(scenePhysical);
        rd.renderTargets[scenePhysical].rtView = reinterpret_cast<REX::W32::ID3D11RenderTargetView*>(r.Rtvs[0]);
        mgr.renderTargetIDs[EngineFrameReader::MotionLogicalId] = static_cast<std::uint32_t>(motionPhysical);
        rd.renderTargets[motionPhysical].rtView = reinterpret_cast<REX::W32::ID3D11RenderTargetView*>(r.Rtvs[1]);
        mgr.depthStencilTargetIDs[EngineFrameReader::DepthLogicalId] = static_cast<std::uint32_t>(depthPhysical);
        rd.depthStencilTargets[depthPhysical].dsView[0] = reinterpret_cast<REX::W32::ID3D11DepthStencilView*>(r.DsvA);

        std::array<std::byte, 0xB0> property{};
        const std::array<float, 4> fade{ 1.0F, 1.0F, 1.0F, 1.0F };
        std::memcpy(property.data() + 0x70, fade.data(), fade.size() * sizeof(float));
        StarRenderPassContext pass{};
        pass.Pass = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x10000));
        pass.Shader = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x20000));
        pass.Property = property.data();
        pass.Geometry = geometry.data();
        pass.Technique = StarRenderHook::SkyTechnique;
        pass.SkyObjectType = StarRenderHook::SkyObjectTypeValue;
        pass.FrameSequence = 987654;
        pass.IsSkyShaderProperty = true;

        D3D11StateSnapshot refState{};
        D3D11StateSnapshot before{};
        D3D11StateSnapshot after{};
        const ULONG ciRefBeforeReader = RefCount(r.PsCi1);
        (void)refState.Capture(r.Context);
        (void)before.Capture(r.Context);

        const EngineFrame frame = EngineFrameReader::Read(pass, &rd, &mgr, &shadow);

        (void)after.Capture(r.Context);
        Expect(before.Compare(after), "reader before/after snapshots compare equal (pipeline state unchanged)");
        Expect(before.Compare(r.Context), "before snapshot live Compare unchanged after reader");
        Expect(frame.IsValid, "reader produced valid frame from fixture");
        Expect(frame.Sequence == 987654 && frame.Targets.SceneColorRtv == r.Rtvs[0] && frame.Targets.MotionRtv == r.Rtvs[1]
            && frame.Targets.DepthDsv == r.DsvA, "reader returned expected target pointers and sequence");

        before.Release();
        after.Release();
        Expect(refState.Compare(r.Context), "capture/compare/explicit release left pipeline unchanged");
        Expect(RefCount(r.PsCi1) == ciRefBeforeReader + 1, "explicit before/after Release leaves only refState class instance ref");

        // Negative control: state pollution between before and after snapshots must be detected without restoring.
        (void)before.Capture(r.Context);
        r.Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
        (void)after.Capture(r.Context);
        Expect(!before.Compare(after), "pass-through comparison detects injected topology pollution");
        Expect(!before.Compare(r.Context), "live Compare also detects injected topology pollution");
        before.Release();
        after.Release();
        (void)refState.Restore(r.Context);
        Expect(refState.Compare(r.Context), "negative control restored back to A via snapshot Restore");
        refState.Release();
        Expect(RefCount(r.PsCi1) == ciRefBeforeReader, "all reader test snapshot refs released to baseline");
    }

    void TestZeroAllocation(Resources& r)
    {
        ++g_cases;
        ApplyStateA(r, r.Context);
        D3D11StateSnapshot reference{};
        (void)reference.Capture(r.Context); // warm up D3D Get paths

        std::size_t heapCalls = 0;
        {
            D3D11StateSnapshot snap{};
            (void)reference.Compare(snap); // uncaptured compare path warm-up
            (void)snap.Capture(r.Context);
            snap.Release();

            g_newCalls = 0;
            g_countNew = true;
            for (int i = 0; i < 100; ++i)
            {
                D3D11StateSnapshot local{};
                (void)local.Capture(r.Context);
                (void)local.Compare(reference);
                (void)local.Compare(r.Context);
                (void)local.Restore(r.Context);
                local.Release();
            }
            for (int i = 0; i < 100; ++i)
            {
                D3D11StateScope scope(r.Context);
                ApplyStateB(r, r.Context);
                (void)scope.IsCaptured();
            }
            g_countNew = false;
            heapCalls = g_newCalls;
        }

        std::printf("STEADY_STATE_NEW_CALLS=%llu\n", static_cast<unsigned long long>(heapCalls));
        Expect(heapCalls == 0, "zero operator new calls across 100 snapshot and 100 scope cycles");
        Expect(reference.Compare(r.Context), "allocation test left pipeline equal to State A after scope restores");
        reference.Release();
    }
}

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    InitFakeVtable();

    std::printf("SNAPSHOT_SIZE_BYTES=%llu\n", static_cast<unsigned long long>(sizeof(D3D11StateSnapshot)));
    std::printf("LIMITS VB=%llu CB=%llu SRV=%llu SAMP=%llu RTV=%llu VP=%llu SC=%llu CLASS=%llu\n",
        static_cast<unsigned long long>(D3D11StateSnapshot::VertexBufferSlotCount),
        static_cast<unsigned long long>(D3D11StateSnapshot::ConstantBufferSlotCount),
        static_cast<unsigned long long>(D3D11StateSnapshot::ShaderResourceSlotCount),
        static_cast<unsigned long long>(D3D11StateSnapshot::SamplerSlotCount),
        static_cast<unsigned long long>(D3D11StateSnapshot::RenderTargetSlotCount),
        static_cast<unsigned long long>(D3D11StateSnapshot::ViewportSlotCount),
        static_cast<unsigned long long>(D3D11StateSnapshot::ScissorSlotCount),
        static_cast<unsigned long long>(D3D11StateSnapshot::MaxClassInstancesPerStage));

    Resources r{};
    if (!InitResources(r))
    {
        std::printf("INIT_FAILED\n");
        r.ReleaseAll();
        return 2;
    }

    TestNonRestoringAndEquality(r);
    TestScopeAllStateClassesAndRefs(r);
    TestCompareAllMutations(r);
    TestClassInstanceTransitions(r);
    TestSingleQueryShaderCapture(r);
    TestNullAndReuse(r);
    TestFakeFailurePaths(r);
    TestExceptionEarlyExitNested(r);
    TestReaderPassThrough(r);
    TestZeroAllocation(r);

    r.Context->ClearState();
    std::size_t refMismatches = 0;
    long long totalRefDelta = 0;
    for (std::size_t i = 0; i < r.TrackedCount; ++i)
    {
        const ULONG now = RefCount(r.Tracked[i]);
        const long long delta = static_cast<long long>(now) - static_cast<long long>(r.BaseRefs[i]);
        if (delta != 0) ++refMismatches;
        totalRefDelta += delta;
    }
    Expect(refMismatches == 0, "all tracked child D3D object reference counts match post-creation baseline");
    Expect(RefCount(r.Context) == 1, "immediate context reference count unchanged (1) after all tests");

    std::printf("REF_BALANCE_TRACKED_OBJECTS=%llu REF_MISMATCHES=%llu TOTAL_REF_DELTA=%lld CONTEXT_REFCOUNT_NOW=%lu DEVICE_REFCOUNT_NOW=%lu\n",
        static_cast<unsigned long long>(r.TrackedCount),
        static_cast<unsigned long long>(refMismatches),
        totalRefDelta,
        static_cast<unsigned long>(RefCount(r.Context)),
        static_cast<unsigned long>(RefCount(r.Device)));
    std::printf("SUMMARY cases=%llu checks=%llu failures=%llu snapshot_size=%llu\n",
        static_cast<unsigned long long>(g_cases),
        static_cast<unsigned long long>(g_checks),
        static_cast<unsigned long long>(g_failures),
        static_cast<unsigned long long>(sizeof(D3D11StateSnapshot)));

    r.ReleaseAll();
    return g_failures == 0 ? 0 : 1;
}
