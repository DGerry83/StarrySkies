#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <d3d11.h>
#include <d3d11shader.h>
#include <d3d11sdklayers.h>
#include <d3dcompiler.h>
#include <dxgi.h>

#include "Infrastructure/Rendering/D3D11SmoothBloomPipeline.h"
#include "Infrastructure/Rendering/D3D11StateScope.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#include <vector>

using BYTE = unsigned char;
#include "SmoothFullscreenVert.fxc.h"
#include "SmoothDownsample.fxc.h"
#include "SmoothUpsample.fxc.h"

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
    using Microsoft::WRL::ComPtr;
    using namespace StarrySkies;

    static_assert(sizeof(SmoothDownsampleConstantsData) == 32);
    static_assert(alignof(SmoothDownsampleConstantsData) == 16);
    static_assert(offsetof(SmoothDownsampleConstantsData, InvSourceSize) == 0);
    static_assert(offsetof(SmoothDownsampleConstantsData, InvDestSize) == 8);
    static_assert(offsetof(SmoothDownsampleConstantsData, Threshold) == 16);
    static_assert(offsetof(SmoothDownsampleConstantsData, Reserved) == 20);

    static_assert(sizeof(SmoothUpsampleConstantsData) == 32);
    static_assert(alignof(SmoothUpsampleConstantsData) == 16);
    static_assert(offsetof(SmoothUpsampleConstantsData, InvCoarserSize) == 0);
    static_assert(offsetof(SmoothUpsampleConstantsData, InvDestSize) == 8);
    static_assert(offsetof(SmoothUpsampleConstantsData, OriginalWeight) == 16);
    static_assert(offsetof(SmoothUpsampleConstantsData, CoarseWeight) == 20);
    static_assert(offsetof(SmoothUpsampleConstantsData, Reserved) == 24);

    static_assert(!std::is_copy_constructible_v<D3D11SmoothBloomPipeline>);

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

    template <typename T>
    ULONG RefCount(T* object)
    {
        if (object == nullptr) return 0;
        const ULONG count = object->AddRef();
        object->Release();
        return count - 1;
    }

    float DecodeUnsignedFloat(std::uint32_t bits, std::uint32_t mantissaBits)
    {
        const std::uint32_t expMask = 0x1Fu;
        const std::uint32_t mantMask = (1u << mantissaBits) - 1u;
        const std::uint32_t exp = (bits >> mantissaBits) & expMask;
        const std::uint32_t mant = bits & mantMask;
        const double unit = static_cast<double>(1u << mantissaBits);
        if (exp == 0u)
        {
            return static_cast<float>(std::ldexp(static_cast<double>(mant) / unit, -14));
        }
        if (exp == 31u)
        {
            return mant == 0u ? std::numeric_limits<float>::infinity() : std::numeric_limits<float>::quiet_NaN();
        }
        return static_cast<float>(std::ldexp(1.0 + static_cast<double>(mant) / unit, static_cast<int>(exp) - 15));
    }

    struct Pixel3
    {
        float R = 0.0F;
        float G = 0.0F;
        float B = 0.0F;
    };

    Pixel3 DecodeR11G11B10(std::uint32_t packed)
    {
        return Pixel3{
            DecodeUnsignedFloat(packed & 0x7FFu, 6),
            DecodeUnsignedFloat((packed >> 11) & 0x7FFu, 6),
            DecodeUnsignedFloat((packed >> 22) & 0x3FFu, 5)};
    }

    std::uint32_t EncodeComponent(float value, std::uint32_t mantissaBits)
    {
        if (!(value > 0.0F))
        {
            return 0u;
        }
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));
        const std::uint32_t exp = (bits >> 23) & 0xFFu;
        const std::uint32_t mant = bits & 0x7FFFFFu;
        if (exp == 0xFFu)
        {
            return (31u << mantissaBits) | (mant != 0u ? 1u : 0u);
        }
        int e = static_cast<int>(exp) - 127 + 15;
        if (e >= 31) return (31u << mantissaBits);
        if (e < 1) return 0u;
        const std::uint32_t shift = 23u - mantissaBits;
        std::uint32_t m = mant >> shift;
        const std::uint32_t rem = mant & ((1u << shift) - 1u);
        const std::uint32_t half = 1u << (shift - 1u);
        if (rem > half || (rem == half && (m & 1u) != 0u)) ++m;
        if (m >= (1u << mantissaBits))
        {
            m = 0u;
            ++e;
            if (e >= 31) return (31u << mantissaBits);
        }
        return (static_cast<std::uint32_t>(e) << mantissaBits) | m;
    }

    std::uint32_t EncodeComponentTrunc(float value, std::uint32_t mantissaBits)
    {
        if (!(value > 0.0F)) return 0u;
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));
        const int e = static_cast<int>((bits >> 23) & 0xFFu) - 127 + 15;
        if (e < 1 || e >= 31) return 0u;
        const std::uint32_t m = (bits & 0x7FFFFFu) >> (23u - mantissaBits);
        return (static_cast<std::uint32_t>(e) << mantissaBits) | m;
    }

    float QuantizeR11Expected(float value)
    {
        const std::uint32_t packed = EncodeComponentTrunc(value, 6);
        return DecodeR11G11B10(packed).R;
    }

    std::uint32_t PackR11G11B10(float r, float g, float b)
    {
        const std::uint32_t ri = EncodeComponent(r, 6);
        const std::uint32_t gi = EncodeComponent(g, 6);
        const std::uint32_t bi = EncodeComponent(b, 5);
        return ri | (gi << 11) | (bi << 22);
    }

    struct Rig
    {
        ComPtr<ID3D11Device> Device;
        ComPtr<ID3D11DeviceContext> Context;

        bool DebugLayerEnabled = false;

        bool Init()
        {
            if (SUCCEEDED(D3D11CreateDevice(
                nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_DEBUG, nullptr, 0, D3D11_SDK_VERSION,
                Device.GetAddressOf(), nullptr, Context.GetAddressOf())))
            {
                DebugLayerEnabled = true;
            }
            else if (FAILED(D3D11CreateDevice(
                nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
                Device.GetAddressOf(), nullptr, Context.GetAddressOf())))
            {
                return false;
            }
            return Device != nullptr && Context != nullptr
                && Device->GetDeviceRemovedReason() == S_OK;
        }
    };

    struct ColorTarget
    {
        ComPtr<ID3D11Texture2D> Tex;
        ComPtr<ID3D11RenderTargetView> Rtv;
        ComPtr<ID3D11ShaderResourceView> Srv;
        UINT Width = 0;
        UINT Height = 0;

        bool InitRtv(ID3D11Device* device, UINT w, UINT h, bool withSrv)
        {
            Width = w;
            Height = h;
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = w;
            desc.Height = h;
            desc.MipLevels = 1;
            desc.ArraySize = 1;
            desc.Format = DXGI_FORMAT_R11G11B10_FLOAT;
            desc.SampleDesc.Count = 1;
            desc.SampleDesc.Quality = 0;
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = D3D11_BIND_RENDER_TARGET | (withSrv ? D3D11_BIND_SHADER_RESOURCE : 0);
            if (FAILED(device->CreateTexture2D(&desc, nullptr, Tex.GetAddressOf()))) return false;
            if (FAILED(device->CreateRenderTargetView(Tex.Get(), nullptr, Rtv.GetAddressOf()))) return false;
            if (withSrv)
            {
                if (FAILED(device->CreateShaderResourceView(Tex.Get(), nullptr, Srv.GetAddressOf()))) return false;
            }
            return true;
        }

        bool InitDynamicSrv(ID3D11Device* device, UINT w, UINT h)
        {
            Width = w;
            Height = h;
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = w;
            desc.Height = h;
            desc.MipLevels = 1;
            desc.ArraySize = 1;
            desc.Format = DXGI_FORMAT_R11G11B10_FLOAT;
            desc.SampleDesc.Count = 1;
            desc.SampleDesc.Quality = 0;
            desc.Usage = D3D11_USAGE_DYNAMIC;
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            return SUCCEEDED(device->CreateTexture2D(&desc, nullptr, Tex.GetAddressOf()))
                && SUCCEEDED(device->CreateShaderResourceView(Tex.Get(), nullptr, Srv.GetAddressOf()));
        }

        void Clear(ID3D11DeviceContext* ctx, float r, float g, float b) const
        {
            const float values[4] = { r, g, b, 1.0F };
            ctx->ClearRenderTargetView(Rtv.Get(), values);
        }

        bool WritePacked(ID3D11DeviceContext* ctx, const std::vector<std::uint32_t>& pixels) const
        {
            if (pixels.size() != static_cast<std::size_t>(Width) * Height) return false;
            D3D11_MAPPED_SUBRESOURCE mapped{};
            if (FAILED(ctx->Map(Tex.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return false;
            if (mapped.pData == nullptr)
            {
                ctx->Unmap(Tex.Get(), 0);
                return false;
            }
            for (UINT y = 0; y < Height; ++y)
            {
                std::memcpy(
                    static_cast<std::byte*>(mapped.pData) + static_cast<std::size_t>(y) * mapped.RowPitch,
                    pixels.data() + static_cast<std::size_t>(y) * Width,
                    static_cast<std::size_t>(Width) * sizeof(std::uint32_t));
            }
            ctx->Unmap(Tex.Get(), 0);
            return true;
        }
    };

    bool ReadRtvPixels(
        ID3D11Device* device,
        ID3D11DeviceContext* ctx,
        ID3D11RenderTargetView* rtv,
        std::vector<Pixel3>& out,
        UINT& outW,
        UINT& outH)
    {
        out.clear();
        if (rtv == nullptr) return false;
        ComPtr<ID3D11Resource> res;
        rtv->GetResource(res.GetAddressOf());
        ComPtr<ID3D11Texture2D> tex;
        if (!res || FAILED(res.As(&tex)) || !tex) return false;
        D3D11_TEXTURE2D_DESC desc{};
        tex->GetDesc(&desc);
        if (desc.Format != DXGI_FORMAT_R11G11B10_FLOAT || desc.Width == 0 || desc.Height == 0) return false;
        outW = desc.Width;
        outH = desc.Height;

        D3D11_TEXTURE2D_DESC sdesc = desc;
        sdesc.Usage = D3D11_USAGE_STAGING;
        sdesc.BindFlags = 0;
        sdesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> staging;
        if (FAILED(device->CreateTexture2D(&sdesc, nullptr, staging.GetAddressOf()))) return false;
        ctx->CopyResource(staging.Get(), tex.Get());

        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(ctx->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return false;
        out.resize(static_cast<std::size_t>(outW) * outH);
        for (UINT y = 0; y < outH; ++y)
        {
            const auto* row = reinterpret_cast<const std::uint32_t*>(
                static_cast<const std::byte*>(mapped.pData) + static_cast<std::size_t>(y) * mapped.RowPitch);
            for (UINT x = 0; x < outW; ++x)
            {
                out[static_cast<std::size_t>(y) * outW + x] = DecodeR11G11B10(row[x]);
            }
        }
        ctx->Unmap(staging.Get(), 0);
        return true;
    }

    bool ReadRawRtvBytes(
        ID3D11Device* device,
        ID3D11DeviceContext* ctx,
        ID3D11RenderTargetView* rtv,
        std::vector<std::uint32_t>& out)
    {
        out.clear();
        if (rtv == nullptr) return false;
        ComPtr<ID3D11Resource> res;
        rtv->GetResource(res.GetAddressOf());
        ComPtr<ID3D11Texture2D> tex;
        if (!res || FAILED(res.As(&tex)) || !tex) return false;
        D3D11_TEXTURE2D_DESC desc{};
        tex->GetDesc(&desc);
        D3D11_TEXTURE2D_DESC sdesc = desc;
        sdesc.Usage = D3D11_USAGE_STAGING;
        sdesc.BindFlags = 0;
        sdesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> staging;
        if (FAILED(device->CreateTexture2D(&sdesc, nullptr, staging.GetAddressOf()))) return false;
        ctx->CopyResource(staging.Get(), tex.Get());

        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(ctx->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return false;
        out.resize(static_cast<std::size_t>(desc.Width) * desc.Height);
        for (UINT y = 0; y < desc.Height; ++y)
        {
            std::memcpy(
                out.data() + static_cast<std::size_t>(y) * desc.Width,
                static_cast<const std::byte*>(mapped.pData) + static_cast<std::size_t>(y) * mapped.RowPitch,
                static_cast<std::size_t>(desc.Width) * sizeof(std::uint32_t));
        }
        ctx->Unmap(staging.Get(), 0);
        return true;
    }

    D3D11SmoothBloomShaderBytecode ShaderBytecode()
    {
        return D3D11SmoothBloomShaderBytecode{
            kSmoothFullscreenVertexShader, sizeof(kSmoothFullscreenVertexShader),
            kSmoothDownsamplePixelShader, sizeof(kSmoothDownsamplePixelShader),
            kSmoothUpsamplePixelShader, sizeof(kSmoothUpsamplePixelShader)};
    }

    bool CompileBlob(const char* source, const char* profile, ID3DBlob** blob)
    {
        ID3DBlob* errors = nullptr;
        const HRESULT hr = D3DCompile(source, std::strlen(source), nullptr, nullptr, nullptr, "main", profile, 0, 0, blob, &errors);
        if (FAILED(hr) && errors != nullptr)
        {
            std::printf("D3DCompile failed (%s): %s\n", profile, static_cast<const char*>(errors->GetBufferPointer()));
        }
        if (errors != nullptr) errors->Release();
        return SUCCEEDED(hr);
    }

    bool AllFinite(const std::vector<Pixel3>& pixels)
    {
        for (const Pixel3& p : pixels)
        {
            if (!std::isfinite(p.R) || !std::isfinite(p.G) || !std::isfinite(p.B)) return false;
        }
        return true;
    }

    bool NearUniformValue(const std::vector<Pixel3>& pixels, float expected, float tolerance)
    {
        for (const Pixel3& p : pixels)
        {
            if (!std::isfinite(p.R) || std::fabs(p.R - expected) > tolerance
                || std::fabs(p.G - expected) > tolerance || std::fabs(p.B - expected) > tolerance)
            {
                return false;
            }
        }
        return true;
    }

    bool CheckRtvFormatAndDims(ID3D11RenderTargetView* rtv, UINT w, UINT h)
    {
        if (rtv == nullptr) return false;
        ComPtr<ID3D11Resource> res;
        rtv->GetResource(res.GetAddressOf());
        ComPtr<ID3D11Texture2D> tex;
        if (!res || FAILED(res.As(&tex)) || !tex) return false;
        D3D11_TEXTURE2D_DESC desc{};
        tex->GetDesc(&desc);
        return desc.Format == DXGI_FORMAT_R11G11B10_FLOAT && desc.Width == w && desc.Height == h
            && desc.MipLevels == 1 && desc.SampleDesc.Count == 1;
    }

    bool CheckSrvFormatAndDims(ID3D11ShaderResourceView* srv, UINT w, UINT h)
    {
        if (srv == nullptr) return false;
        ComPtr<ID3D11Resource> res;
        srv->GetResource(res.GetAddressOf());
        ComPtr<ID3D11Texture2D> tex;
        if (!res || FAILED(res.As(&tex)) || !tex) return false;
        D3D11_TEXTURE2D_DESC desc{};
        tex->GetDesc(&desc);
        return desc.Format == DXGI_FORMAT_R11G11B10_FLOAT && desc.Width == w && desc.Height == h;
    }

    void ExpectWeightsNormalized(D3D11SmoothBloomPipeline& pipeline, std::uint32_t levels)
    {
        double sum = 0.0;
        double expectedSum = 0.0;
        double expectedWeight = 1.0;
        for (std::uint32_t i = levels; i-- > 1U;)
        {
            expectedSum += expectedWeight;
            expectedWeight *= 1.5;
        }
        bool geometricWeights = pipeline.GetLevelWeight(0) == 0.0F;
        expectedWeight = 1.0;
        for (std::uint32_t i = levels; i-- > 1U;)
        {
            const float w = pipeline.GetLevelWeight(i);
            const float expected = static_cast<float>(expectedWeight / expectedSum);
            if (std::fabs(w - expected) > 1e-5F) geometricWeights = false;
            expectedWeight *= 1.5;
        }
        for (std::uint32_t i = 0; i < levels; ++i)
        {
            sum += static_cast<double>(pipeline.GetLevelWeight(i));
        }
        Expect(std::fabs(sum - 1.0) < 1e-5, "level weights sum to 1.0");
        Expect(geometricWeights, "level 0 is excluded and blurred levels use 1.5x geometric falloff");
        Expect(pipeline.GetLevelWeight(levels) == 0.0F, "out-of-range level weight is zero");
    }

    void TestShaderReflection()
    {
        ++g_cases;
        ComPtr<ID3D11ShaderReflection> vsRefl;
        ComPtr<ID3D11ShaderReflection> downRefl;
        ComPtr<ID3D11ShaderReflection> upRefl;

        Expect(SUCCEEDED(D3DReflect(
            kSmoothFullscreenVertexShader, sizeof(kSmoothFullscreenVertexShader),
            __uuidof(ID3D11ShaderReflection), reinterpret_cast<void**>(vsRefl.GetAddressOf()))),
            "reflect fullscreen VS");
        Expect(SUCCEEDED(D3DReflect(
            kSmoothDownsamplePixelShader, sizeof(kSmoothDownsamplePixelShader),
            __uuidof(ID3D11ShaderReflection), reinterpret_cast<void**>(downRefl.GetAddressOf()))),
            "reflect downsample PS");
        Expect(SUCCEEDED(D3DReflect(
            kSmoothUpsamplePixelShader, sizeof(kSmoothUpsamplePixelShader),
            __uuidof(ID3D11ShaderReflection), reinterpret_cast<void**>(upRefl.GetAddressOf()))),
            "reflect upsample PS");
        if (!vsRefl || !downRefl || !upRefl) return;

        D3D11_SHADER_DESC vsDesc{};
        Expect(SUCCEEDED(vsRefl->GetDesc(&vsDesc)) && vsDesc.OutputParameters == 1, "VS one output parameter (SV_POSITION)");
        Expect(vsDesc.ConstantBuffers == 0, "VS uses zero constant buffers");

        D3D11_SHADER_DESC downDesc{};
        Expect(SUCCEEDED(downRefl->GetDesc(&downDesc)) && downDesc.OutputParameters == 1, "Down PS one SV_Target output");
        UINT downSrvCount = 0, downT0Count = 0, downT1Count = 0, downCbCount = 0, downSamplerCount = 0;
        for (UINT i = 0; i < downDesc.BoundResources; ++i)
        {
            D3D11_SHADER_INPUT_BIND_DESC rb{};
            if (FAILED(downRefl->GetResourceBindingDesc(i, &rb))) continue;
            if (rb.Type == D3D_SIT_TEXTURE)
            {
                ++downSrvCount;
                if (rb.BindPoint == 0) ++downT0Count;
                if (rb.BindPoint == 1) ++downT1Count;
            }
            else if (rb.Type == D3D_SIT_CBUFFER && rb.BindPoint == 0)
            {
                ++downCbCount;
            }
            else if (rb.Type == D3D_SIT_SAMPLER && rb.BindPoint == 0)
            {
                ++downSamplerCount;
            }
        }
        Expect(downSrvCount == 1 && downT0Count == 1 && downT1Count == 0, "Down PS binds exactly one SRV at t0");
        Expect(downCbCount == 1 && downSamplerCount == 1, "Down PS binds one CB at b0 and sampler at s0");

        ID3D11ShaderReflectionConstantBuffer* downCb = downRefl->GetConstantBufferByName("SmoothDownsampleConstants");
        Expect(downCb != nullptr, "Down CB SmoothDownsampleConstants found");
        if (downCb != nullptr)
        {
            D3D11_SHADER_BUFFER_DESC bd{};
            downCb->GetDesc(&bd);
            Expect(bd.Size == 32, "Down CB reflected size is 32 bytes");
            D3D11_SHADER_VARIABLE_DESC vd{};
            Expect(downCb->GetVariableByName("InvSourceSize") != nullptr
                && SUCCEEDED(downCb->GetVariableByName("InvSourceSize")->GetDesc(&vd)) && vd.StartOffset == 0, "Down InvSourceSize offset 0");
            Expect(downCb->GetVariableByName("InvDestSize") != nullptr
                && SUCCEEDED(downCb->GetVariableByName("InvDestSize")->GetDesc(&vd)) && vd.StartOffset == 8, "Down InvDestSize offset 8");
            Expect(downCb->GetVariableByName("Threshold") != nullptr
                && SUCCEEDED(downCb->GetVariableByName("Threshold")->GetDesc(&vd)) && vd.StartOffset == 16, "Down Threshold offset 16");
        }

        D3D11_SHADER_DESC upDesc{};
        Expect(SUCCEEDED(upRefl->GetDesc(&upDesc)) && upDesc.OutputParameters == 1, "Up PS one SV_Target output");
        UINT upSrvCount = 0, upT0 = 0, upT1 = 0, upCbCount = 0, upSamplerCount = 0;
        for (UINT i = 0; i < upDesc.BoundResources; ++i)
        {
            D3D11_SHADER_INPUT_BIND_DESC rb{};
            if (FAILED(upRefl->GetResourceBindingDesc(i, &rb))) continue;
            if (rb.Type == D3D_SIT_TEXTURE)
            {
                ++upSrvCount;
                if (rb.BindPoint == 0) ++upT0;
                if (rb.BindPoint == 1) ++upT1;
            }
            else if (rb.Type == D3D_SIT_CBUFFER && rb.BindPoint == 0)
            {
                ++upCbCount;
            }
            else if (rb.Type == D3D_SIT_SAMPLER && rb.BindPoint == 0)
            {
                ++upSamplerCount;
            }
        }
        Expect(upSrvCount == 2 && upT0 == 1 && upT1 == 1, "Up PS binds exactly t0 original and t1 coarser SRVs");
        Expect(upCbCount == 1 && upSamplerCount == 1, "Up PS binds one CB at b0 and sampler at s0");

        ID3D11ShaderReflectionConstantBuffer* upCb = upRefl->GetConstantBufferByName("SmoothUpsampleConstants");
        Expect(upCb != nullptr, "Up CB SmoothUpsampleConstants found");
        if (upCb != nullptr)
        {
            D3D11_SHADER_BUFFER_DESC bd{};
            upCb->GetDesc(&bd);
            Expect(bd.Size == 32, "Up CB reflected size is 32 bytes");
            D3D11_SHADER_VARIABLE_DESC vd{};
            Expect(upCb->GetVariableByName("InvCoarserSize") != nullptr
                && SUCCEEDED(upCb->GetVariableByName("InvCoarserSize")->GetDesc(&vd)) && vd.StartOffset == 0, "Up InvCoarserSize offset 0");
            Expect(upCb->GetVariableByName("InvDestSize") != nullptr
                && SUCCEEDED(upCb->GetVariableByName("InvDestSize")->GetDesc(&vd)) && vd.StartOffset == 8, "Up InvDestSize offset 8");
            Expect(upCb->GetVariableByName("OriginalWeight") != nullptr
                && SUCCEEDED(upCb->GetVariableByName("OriginalWeight")->GetDesc(&vd)) && vd.StartOffset == 16, "Up OriginalWeight offset 16");
            Expect(upCb->GetVariableByName("CoarseWeight") != nullptr
                && SUCCEEDED(upCb->GetVariableByName("CoarseWeight")->GetDesc(&vd)) && vd.StartOffset == 20, "Up CoarseWeight offset 20");
        }

        std::printf("REFLECTION downSrv=%u upSrv=%u downCbSize=%u upCbSize=%u\n",
            downSrvCount, upSrvCount, downCb ? 32U : 0U, upCb ? 32U : 0U);
    }

    void TestInitializeAndPartialFaults(Rig& rig)
    {
        ++g_cases;
        D3D11SmoothBloomPipeline pipeline;
        const auto bc = ShaderBytecode();
        const ULONG devRef = RefCount(rig.Device.Get());
        const ULONG ctxRef = RefCount(rig.Context.Get());

        Expect(pipeline.Initialize(nullptr, rig.Context.Get(), bc).HasError(), "null device rejected");
        Expect(pipeline.Initialize(rig.Device.Get(), nullptr, bc).HasError(), "null context rejected");
        Expect(!pipeline.IsInitialized(), "invalid init leaves uninitialized");

        ComPtr<ID3D11DeviceContext> deferred;
        Expect(SUCCEEDED(rig.Device->CreateDeferredContext(0, deferred.GetAddressOf())) && deferred != nullptr,
            "create deferred context for rejection test");
        Expect(pipeline.Initialize(rig.Device.Get(), deferred.Get(), bc).HasError(), "deferred context rejected");
        deferred.Reset();

        auto partialBc = bc;
        partialBc.UpsamplePixelData = nullptr;
        Expect(pipeline.Initialize(rig.Device.Get(), rig.Context.Get(), partialBc).HasError(), "missing upsample PS bytecode rejected");
        partialBc = bc;
        partialBc.FullscreenVertexSize = 0;
        Expect(pipeline.Initialize(rig.Device.Get(), rig.Context.Get(), partialBc).HasError(), "zero fullscreen VS size rejected");

        std::size_t initFailures = 0;
        for (std::uint32_t step = 1; step <= 20U; ++step)
        {
            D3D11SmoothBloomFaultConfig fault{};
            fault.FailInitResourceIndex = step;
            pipeline.SetFaultConfigForTesting(fault);
            const ULONG refBefore = RefCount(rig.Device.Get());
            const auto result = pipeline.Initialize(rig.Device.Get(), rig.Context.Get(), bc);
            if (result.HasError() && !pipeline.IsInitialized() && RefCount(rig.Device.Get()) == refBefore
                && pipeline.GetDownsampleRtv(0) == nullptr && pipeline.GetFinalOutputSrv() == nullptr)
            {
                ++initFailures;
            }
            Expect(!pipeline.IsDeviceLost(), "simulated E_FAIL init fault does not latch device lost");
        }
        pipeline.SetFaultConfigForTesting(D3D11SmoothBloomFaultConfig{});
        Expect(initFailures == 20U, "all 20 init fault steps clean up and restore device refcount");

        Expect(pipeline.Initialize(rig.Device.Get(), rig.Context.Get(), bc).HasValue(), "clean Initialize succeeds after faults");
        Expect(pipeline.Initialize(rig.Device.Get(), rig.Context.Get(), bc).HasValue(), "re-Initialize idempotent");
        Expect(pipeline.GetLevelCount() == 0U && pipeline.GetDownsampleRtv(0) == nullptr, "Initialize allocates no private targets");
        Expect(RefCount(rig.Context.Get()) == ctxRef, "pipeline holds no extra context ref after init");

        Expect(pipeline.Shutdown().HasValue() && pipeline.Shutdown().HasValue(), "Shutdown idempotent");
        Expect(!pipeline.IsInitialized() && RefCount(rig.Device.Get()) == devRef, "Shutdown restores device ref baseline");
    }

    void TestTargetDimsLevelsAndWeights(Rig& rig)
    {
        ++g_cases;
        D3D11SmoothBloomPipeline pipeline;
        rig.Context->Flush();
        const ULONG devRef = RefCount(rig.Device.Get());
        Expect(pipeline.Initialize(rig.Device.Get(), rig.Context.Get(), ShaderBytecode()).HasValue(), "target test init");

        Expect(pipeline.EnsureTargets(640, 360).HasValue(), "EnsureTargets 640x360");
        Expect(pipeline.GetBaseWidth() == 640U && pipeline.GetBaseHeight() == 360U, "base 640x360 getters");
        Expect(pipeline.GetLevelCount() == 6U, "quarter 640x360 chooses 6 levels");
        const std::uint32_t expected6W[6] = { 640U, 320U, 160U, 80U, 40U, 20U };
        const std::uint32_t expected6H[6] = { 360U, 180U, 90U, 45U, 22U, 11U };
        for (std::uint32_t i = 0; i < 6U; ++i)
        {
            Expect(pipeline.GetLevelWidth(i) == expected6W[i] && pipeline.GetLevelHeight(i) == expected6H[i],
                "quarter pyramid level dimensions match integer halving");
            Expect(CheckRtvFormatAndDims(pipeline.GetDownsampleRtv(i), expected6W[i], expected6H[i]),
                "Chain A level RTV dims and R11G11B10_FLOAT format");
            if (i < 5U)
            {
                Expect(CheckRtvFormatAndDims(pipeline.GetUpsampleRtv(i), expected6W[i], expected6H[i]),
                    "Chain B level RTV dims and R11G11B10_FLOAT format");
            }
            else
            {
                Expect(pipeline.GetUpsampleRtv(i) == nullptr, "Chain B has N-1 targets");
            }
        }
        ExpectWeightsNormalized(pipeline, 6U);

        const std::uint64_t texCreations = pipeline.GetTargetTextureCreationCount();
        ID3D11RenderTargetView* const l0Rtv = pipeline.GetDownsampleRtv(0);
        Expect(pipeline.EnsureTargets(640, 360).HasValue(), "repeat EnsureTargets same dims");
        Expect(pipeline.GetTargetTextureCreationCount() == texCreations && pipeline.GetDownsampleRtv(0) == l0Rtv,
            "same-dims EnsureTargets allocates nothing");

        const std::uint64_t countBeforeBad = pipeline.GetTargetTextureCreationCount();
        Expect(pipeline.EnsureTargets(0, 360).HasError(), "zero base width rejected");
        Expect(pipeline.GetBaseWidth() == 640U && pipeline.GetTargetTextureCreationCount() == countBeforeBad
            && pipeline.GetDownsampleRtv(0) == l0Rtv, "invalid resize preserves previous targets");

        std::size_t resizeFailures = 0;
        for (std::uint32_t faultStep = 1; faultStep <= 33U; ++faultStep)
        {
            D3D11SmoothBloomFaultConfig fault{};
            fault.FailTargetResourceIndex = faultStep;
            pipeline.SetFaultConfigForTesting(fault);
            rig.Context->Flush();
            const ULONG refBefore = RefCount(rig.Device.Get());
            const auto r = pipeline.EnsureTargets(1280, 720);
            if (r.HasError() && pipeline.GetBaseWidth() == 640U && pipeline.GetBaseHeight() == 360U
                && pipeline.GetLevelCount() == 6U && pipeline.GetDownsampleRtv(0) == l0Rtv
                && RefCount(rig.Device.Get()) == refBefore)
            {
                ++resizeFailures;
            }
        }
        pipeline.SetFaultConfigForTesting(D3D11SmoothBloomFaultConfig{});
        Expect(resizeFailures == 33U, "all 33 resize target fault steps preserve last-good 6-level targets and device ref");
        Expect(pipeline.GetTargetTextureCreationCount() == countBeforeBad
            || pipeline.GetDownsampleRtv(0) == l0Rtv, "failed resize candidates do not replace live RTV");

        Expect(pipeline.EnsureTargets(1280, 720).HasValue(), "EnsureTargets 1280x720 succeeds after cleared faults");
        Expect(pipeline.GetLevelCount() == 7U, "half 1280x720 chooses 7 levels");
        for (std::uint32_t i = 0; i < 7U; ++i)
        {
            Expect(CheckRtvFormatAndDims(pipeline.GetDownsampleRtv(i), pipeline.GetLevelWidth(i), pipeline.GetLevelHeight(i)),
                "half Chain A RTV dims match getters");
            if (i < 6U) Expect(pipeline.GetUpsampleRtv(i) != nullptr, "half Chain B target present");
            else Expect(pipeline.GetUpsampleRtv(i) == nullptr, "half Chain B last index absent");
        }
        ExpectWeightsNormalized(pipeline, 7U);
        Expect(pipeline.GetLevelWidth(5) == 40U && pipeline.GetLevelHeight(5) == 22U
            && pipeline.GetLevelWidth(6) == 20U && pipeline.GetLevelHeight(6) == 11U, "half level 5/6 dims 40x22 and 20x11");

        Expect(pipeline.EnsureTargets(16, 16).HasValue() && pipeline.GetLevelCount() == 5U, "tiny base clamps to minimum 5 levels");
        Expect(pipeline.EnsureTargets(4096, 4096).HasValue() && pipeline.GetLevelCount() == 7U, "huge base clamps to maximum 7 levels");
        pipeline.Shutdown();
        rig.Context->Flush();
        std::printf("SHUTDOWN_REFS beforeInit=%lu afterShutdown=%lu\n", devRef, RefCount(rig.Device.Get()));
        Expect(RefCount(rig.Device.Get()) == devRef, "target test Shutdown device refcount baseline equals pre-init");
    }

    void TestQuarterUniformWeightsAndThresholdOnce(Rig& rig)
    {
        ++g_cases;
        D3D11SmoothBloomPipeline pipeline;
        Expect(pipeline.Initialize(rig.Device.Get(), rig.Context.Get(), ShaderBytecode()).HasValue(), "quarter uniform init");

        ColorTarget input, output;
        Expect(input.InitRtv(rig.Device.Get(), 640U, 360U, true), "input 375 stand-in created");
        Expect(output.InitRtv(rig.Device.Get(), 640U, 360U, true), "output 163 stand-in created");
        input.Clear(rig.Context.Get(), 1.0F, 1.0F, 1.0F);
        output.Clear(rig.Context.Get(), 9.0F, 9.0F, 9.0F);

        const auto r = pipeline.RenderQuarter(input.Srv.Get(), output.Rtv.Get());
        Expect(r.HasValue(), "RenderQuarter uniform 1.0 succeeds");
        Expect(pipeline.GetBaseWidth() == 640U && pipeline.GetBaseHeight() == 360U && pipeline.GetLevelCount() == 6U,
            "Quarter base auto-sized from 375 input dims (640x360, 6 levels)");

        std::vector<Pixel3> pixels;
        UINT w = 0, h = 0;
        Expect(ReadRtvPixels(rig.Device.Get(), rig.Context.Get(), output.Rtv.Get(), pixels, w, h) && w == 640U && h == 360U,
            "read Quarter output game RTV");
        Expect(AllFinite(pixels) && NearUniformValue(pixels, 0.8F, 0.02F),
            "Quarter output equals input minus single 0.2 threshold (1.0 -> 0.8) proving normalized weights/filters");

        bool chainAUniform = true;
        bool chainBUniform = true;
        for (std::uint32_t i = 0; i < pipeline.GetLevelCount(); ++i)
        {
            std::vector<Pixel3> levelPixels;
            UINT lw = 0, lh = 0;
            if (!ReadRtvPixels(rig.Device.Get(), rig.Context.Get(), pipeline.GetDownsampleRtv(i), levelPixels, lw, lh)
                || !NearUniformValue(levelPixels, 0.8F, 0.025F))
            {
                chainAUniform = false;
            }
            if (i >= 1U && i + 1U < pipeline.GetLevelCount())
            {
                double tailWeight = 0.0;
                for (std::uint32_t k = i; k < pipeline.GetLevelCount(); ++k)
                {
                    tailWeight += static_cast<double>(pipeline.GetLevelWeight(k));
                }
                const float expectedPartial = 0.8F * static_cast<float>(tailWeight);
                std::vector<Pixel3> bPixels;
                if (!ReadRtvPixels(rig.Device.Get(), rig.Context.Get(), pipeline.GetUpsampleRtv(i), bPixels, lw, lh)
                    || !NearUniformValue(bPixels, expectedPartial, 0.04F))
                {
                    chainBUniform = false;
                    std::printf("CHAINB_MISMATCH level=%u expected=%f actualR=%f actualG=%f actualB=%f\n",
                        i, expectedPartial, bPixels.empty() ? -1.0F : bPixels[0].R,
                        bPixels.empty() ? -1.0F : bPixels[0].G, bPixels.empty() ? -1.0F : bPixels[0].B);
                }
            }
        }
        Expect(chainAUniform, "Chain A all levels = 0.8 (bright-pass threshold 0.2 applied ONLY at base)");
        Expect(chainBUniform, "Quarter Chain B[1..N-2] partial sums match 0.8 * sum_{k>=j} w_k (ChainB[0] unused in Quarter)");
        Expect(pipeline.GetUpsampleRtv(0) != nullptr, "Chain B[0] storage allocated even though Quarter final writes directly to output RTV");
        Expect(pipeline.GetSceneSrvCreationCount() == 0U, "Quarter creates zero scene SRVs");

        input.Clear(rig.Context.Get(), 0.1F, 0.1F, 0.1F);
        Expect(pipeline.RenderQuarter(input.Srv.Get(), output.Rtv.Get()).HasValue(), "RenderQuarter below-threshold input");
        Expect(ReadRtvPixels(rig.Device.Get(), rig.Context.Get(), output.Rtv.Get(), pixels, w, h)
            && NearUniformValue(pixels, 0.0F, 1e-4F), "input 0.1 below 0.2 threshold yields zero output");

        input.Clear(rig.Context.Get(), 0.8F, 0.8F, 0.8F);
        output.Clear(rig.Context.Get(), 9.0F, 9.0F, 9.0F);
        const float levelZeroSentinel[4] = { 9.0F, 9.0F, 9.0F, 9.0F };
        rig.Context->ClearRenderTargetView(pipeline.GetDownsampleRtv(0), levelZeroSentinel);
        ID3D11ShaderResourceView* privateOutput = nullptr;
        Expect(pipeline.RenderQuarterToTexture(input.Srv.Get(), &privateOutput).HasValue(),
            "RenderQuarterToTexture succeeds without a game output target");
        Expect(ReadRtvPixels(rig.Device.Get(), rig.Context.Get(), pipeline.GetDownsampleRtv(0), pixels, w, h)
            && NearUniformValue(pixels, 9.0F, 1e-4F),
            "Private quarter path skips the zero-weight 1:1 level-0 draw");
        Expect(privateOutput != nullptr && privateOutput == pipeline.GetFinalOutputSrv()
            && CheckSrvFormatAndDims(privateOutput, 640U, 360U),
            "Quarter private output is the final 640x360 pyramid SRV");
        Expect(ReadRtvPixels(rig.Device.Get(), rig.Context.Get(), output.Rtv.Get(), pixels, w, h)
            && NearUniformValue(pixels, 9.0F, 1e-4F),
            "Quarter private rendering preserves the original game bloom target");

        ComPtr<ID3D11Resource> privateResource;
        privateOutput->GetResource(privateResource.GetAddressOf());
        ComPtr<ID3D11Texture2D> privateTexture;
        ComPtr<ID3D11RenderTargetView> privateRtv;
        Expect(privateResource && SUCCEEDED(privateResource.As(&privateTexture))
            && SUCCEEDED(rig.Device->CreateRenderTargetView(privateTexture.Get(), nullptr, privateRtv.GetAddressOf())),
            "Quarter private output readback RTV created");
        Expect(ReadRtvPixels(rig.Device.Get(), rig.Context.Get(), privateRtv.Get(), pixels, w, h)
            && NearUniformValue(pixels, 0.8F, 0.02F),
            "Quarter private output contains the normalized pyramid result");

        ID3D11ShaderResourceView* privateFromRtv = nullptr;
        Expect(pipeline.RenderQuarterRtvToTexture(input.Rtv.Get(), &privateFromRtv).HasValue()
            && privateFromRtv == privateOutput,
            "Quarter logical-target RTV creates a cached input SRV and renders the same private output");
        D3D11StateSnapshot resolveBefore;
        Expect(resolveBefore.Capture(rig.Context.Get()) == D3D11StateStatus::Success,
            "Quarter resolve state baseline captured");
        Expect(pipeline.ResolveToGameRtv(privateFromRtv, output.Rtv.Get()).HasValue(),
            "Quarter private output resolves into the game bloom RTV");
        Expect(resolveBefore.Compare(rig.Context.Get()), "Quarter resolve restores the complete D3D state");
        std::vector<std::uint32_t> privateBytes, resolvedBytes;
        Expect(ReadRawRtvBytes(rig.Device.Get(), rig.Context.Get(), privateRtv.Get(), privateBytes)
            && ReadRawRtvBytes(rig.Device.Get(), rig.Context.Get(), output.Rtv.Get(), resolvedBytes)
            && privateBytes == resolvedBytes,
            "Same-size quarter resolve copies the private texture byte-for-byte");
        Expect(ReadRtvPixels(rig.Device.Get(), rig.Context.Get(), output.Rtv.Get(), pixels, w, h)
            && NearUniformValue(pixels, 0.8F, 0.02F),
            "Quarter resolved game target contains the smooth result without another threshold");
        pipeline.Shutdown();
    }

    void TestHalfUniformCacheAndPrivateSrv(Rig& rig)
    {
        ++g_cases;
        D3D11SmoothBloomPipeline pipeline;
        Expect(pipeline.Initialize(rig.Device.Get(), rig.Context.Get(), ShaderBytecode()).HasValue(), "half uniform init");

        ColorTarget scene, otherScene, game163;
        Expect(scene.InitRtv(rig.Device.Get(), 2560U, 1440U, true), "full 2560x1440 scene RTV created");
        Expect(otherScene.InitRtv(rig.Device.Get(), 2560U, 1440U, true), "second full scene RTV created");
        Expect(game163.InitRtv(rig.Device.Get(), 640U, 360U, true), "game 163 sentinel RTV created");
        scene.Clear(rig.Context.Get(), 1.0F, 1.0F, 1.0F);
        otherScene.Clear(rig.Context.Get(), 0.5F, 0.5F, 0.5F);
        game163.Clear(rig.Context.Get(), 3.0F, 4.0F, 5.0F);

        ID3D11ShaderResourceView* outSrv = nullptr;
        Expect(pipeline.RenderHalf(scene.Rtv.Get(), &outSrv).HasValue(), "RenderHalf 2560x1440 scene succeeds");
        Expect(outSrv != nullptr && outSrv == pipeline.GetFinalOutputSrv(), "RenderHalf returns final private SRV matching getter");
        Expect(pipeline.GetBaseWidth() == 1280U && pipeline.GetBaseHeight() == 720U && pipeline.GetLevelCount() == 7U,
            "Half base auto-sized to 1280x720 with 7 levels");
        Expect(CheckSrvFormatAndDims(pipeline.GetFinalOutputSrv(), 1280U, 720U),
            "Half final private SRV is 1280x720 R11G11B10_FLOAT");

        ComPtr<ID3D11Resource> finalRes;
        pipeline.GetFinalOutputSrv()->GetResource(finalRes.GetAddressOf());
        ComPtr<ID3D11Texture2D> finalTex;
        Expect(finalRes && SUCCEEDED(finalRes.As(&finalTex)) && finalTex != nullptr, "final SRV resource queryable");
        ComPtr<ID3D11RenderTargetView> finalRtv;
        Expect(SUCCEEDED(rig.Device->CreateRenderTargetView(finalTex.Get(), nullptr, finalRtv.GetAddressOf())),
            "temporary RTV on private final texture for readback");

        std::vector<Pixel3> pixels;
        UINT w = 0, h = 0;
        Expect(ReadRtvPixels(rig.Device.Get(), rig.Context.Get(), finalRtv.Get(), pixels, w, h) && w == 1280U && h == 720U,
            "read Half final private output");
        {
            float mnR = 1e9f, mxR = -1e9f, mnG = 1e9f, mxG = -1e9f, mnB = 1e9f, mxB = -1e9f;
            for (const auto& p : pixels)
            {
                mnR = std::min(mnR, p.R); mxR = std::max(mxR, p.R);
                mnG = std::min(mnG, p.G); mxG = std::max(mxG, p.G);
                mnB = std::min(mnB, p.B); mxB = std::max(mxB, p.B);
            }
            std::printf("HALF_UNIFORM R=[%f,%f] G=[%f,%f] B=[%f,%f]\n", mnR, mxR, mnG, mxG, mnB, mxB);
            Expect(mxR - mnR < 1e-4F && mxG - mnG < 1e-4F && mxB - mnB < 1e-4F, "Half uniform input gives spatially uniform output");
        }
        Expect(AllFinite(pixels) && NearUniformValue(pixels, 0.8F, 0.05F),
            "Half output uniform 1.0 scene -> ~0.8 within R11G11B10 re-quantization tolerance");
        Expect(pipeline.RenderHalf(scene.Rtv.Get(), &outSrv, 0.6F, 0.5F).HasValue(),
            "Half accepts the game's runtime BrightPass threshold and scale");
        Expect(ReadRtvPixels(rig.Device.Get(), rig.Context.Get(), finalRtv.Get(), pixels, w, h)
            && NearUniformValue(pixels, 0.2F, 0.02F),
            "Half applies (1.0 - 0.6) * 0.5 = 0.2 at level 0 only");

        Expect(pipeline.GetSceneSrvCreationCount() == 1U, "first Half render created exactly one scene SRV");
        ID3D11ShaderResourceView* outSrv2 = nullptr;
        Expect(pipeline.RenderHalf(scene.Rtv.Get(), &outSrv2).HasValue() && outSrv2 == outSrv,
            "second Half render reuses final target SRV pointer");
        Expect(pipeline.RenderHalf(scene.Rtv.Get(), nullptr).HasValue(), "RenderHalf accepts null out pointer");

        ComPtr<ID3D11RenderTargetView> secondWrapper;
        Expect(SUCCEEDED(rig.Device->CreateRenderTargetView(scene.Tex.Get(), nullptr, secondWrapper.GetAddressOf())),
            "create second RTV wrapper for same scene texture");
        Expect(pipeline.RenderHalf(secondWrapper.Get(), &outSrv2).HasValue(),
            "RenderHalf with alternate RTV wrapper for same resource succeeds");
        Expect(pipeline.GetSceneSrvCreationCount() == 1U,
            "Half scene SRV cached by underlying texture resource identity (3 renders, 1 new RTV wrapper -> 1 SRV)");

        otherScene.Clear(rig.Context.Get(), 1.0F, 1.0F, 1.0F);
        Expect(pipeline.RenderHalf(otherScene.Rtv.Get(), &outSrv2).HasValue(), "Half with different scene texture");
        Expect(pipeline.GetSceneSrvCreationCount() == 2U, "changed scene texture identity creates exactly one new SRV");

        std::vector<Pixel3> gamePixels;
        Expect(ReadRtvPixels(rig.Device.Get(), rig.Context.Get(), game163.Rtv.Get(), gamePixels, w, h) && w == 640U && h == 360U,
            "read game 163 sentinel after Half renders");
        if (gamePixels.empty())
        {
            ++g_checks;
            ++g_failures;
        }
        bool allSentinel = true;
        for (const Pixel3& p : gamePixels)
        {
            if (std::fabs(p.R - 3.0F) > 1e-3F || std::fabs(p.G - 4.0F) > 1e-3F || std::fabs(p.B - 5.0F) > 1e-3F)
            {
                allSentinel = false;
            }
        }
        Expect(allSentinel, "every game 163 pixel preserved byte-for-byte by Half");

        D3D11StateSnapshot resolveBefore;
        Expect(resolveBefore.Capture(rig.Context.Get()) == D3D11StateStatus::Success,
            "Half resolve state baseline captured");
        Expect(pipeline.ResolveToGameRtv(outSrv, game163.Rtv.Get()).HasValue(),
            "Half private output resolves into quarter-sized game bloom RTV");
        Expect(resolveBefore.Compare(rig.Context.Get()), "Half resolve restores the complete D3D state");
        Expect(ReadRtvPixels(rig.Device.Get(), rig.Context.Get(), game163.Rtv.Get(), gamePixels, w, h)
            && NearUniformValue(gamePixels, 0.8F, 0.05F),
            "Half resolved game target contains the smooth result without another threshold");
        pipeline.Shutdown();
    }

    void TestBrightOnlyAtBaseAndNonUniformInput(Rig& rig)
    {
        ++g_cases;
        D3D11SmoothBloomPipeline pipeline;
        Expect(pipeline.Initialize(rig.Device.Get(), rig.Context.Get(), ShaderBytecode()).HasValue(), "base threshold test init");

        ColorTarget input, output;
        Expect(input.InitDynamicSrv(rig.Device.Get(), 64U, 64U), "64x64 dynamic input SRV");
        Expect(output.InitRtv(rig.Device.Get(), 64U, 64U, true), "64x64 output RTV");
        std::vector<std::uint32_t> raw(64U * 64U, PackR11G11B10(0.8F, 0.8F, 0.8F));
        for (UINT y = 28U; y < 36U; ++y)
        {
            for (UINT x = 28U; x < 36U; ++x)
            {
                raw[static_cast<std::size_t>(y) * 64U + x] = PackR11G11B10(5.0F, 2.5F, 1.0F);
            }
        }
        Expect(input.WritePacked(rig.Context.Get(), raw), "write non-uniform background + bright patch input");
        Expect(pipeline.RenderQuarter(input.Srv.Get(), output.Rtv.Get()).HasValue(), "RenderQuarter on 64x64 non-uniform input");
        Expect(pipeline.GetLevelCount() == 5U, "64x64 base uses minimum 5 levels");

        std::vector<Pixel3> pixels;
        UINT w = 0, h = 0;
        Expect(ReadRtvPixels(rig.Device.Get(), rig.Context.Get(), output.Rtv.Get(), pixels, w, h) && AllFinite(pixels),
            "non-uniform output readback finite");
        bool bgPositive = pixels[0].R > 0.0F;
        Expect(bgPositive, "0.8 background survives 0.2 threshold as ~0.6");
        Expect(std::fabs(pixels[0].R - 0.6F) < 0.03F, "background pixel close to 0.8 - 0.2 = 0.6");
        Expect(pixels[32U * 64U + 32U].R > pixels[0].R + 1.0F, "bright patch produces higher bloom peak than background");

        std::vector<Pixel3> l0Pixels, l1Pixels;
        UINT l0w = 0, l0h = 0, l1w = 0, l1h = 0;
        Expect(ReadRtvPixels(rig.Device.Get(), rig.Context.Get(), pipeline.GetDownsampleRtv(0), l0Pixels, l0w, l0h), "read Chain A level 0");
        Expect(ReadRtvPixels(rig.Device.Get(), rig.Context.Get(), pipeline.GetDownsampleRtv(1), l1Pixels, l1w, l1h), "read Chain A level 1");
        bool l0BackgroundNear06 = true;
        bool l1BackgroundNear06 = true;
        for (UINT y = 0; y < l0h; ++y)
        {
            for (UINT x = 0; x < l0w; ++x)
            {
                if (x < 16U || x >= l0w - 16U)
                {
                    if (std::fabs(l0Pixels[static_cast<std::size_t>(y) * l0w + x].R - 0.6F) > 0.04F) l0BackgroundNear06 = false;
                }
            }
        }
        for (UINT y = 0; y < l1h; ++y)
        {
            for (UINT x = 0; x < l1w; ++x)
            {
                if (x < 6U || x >= l1w - 6U)
                {
                    if (std::fabs(l1Pixels[static_cast<std::size_t>(y) * l1w + x].R - 0.6F) > 0.04F) l1BackgroundNear06 = false;
                }
            }
        }
        Expect(l0BackgroundNear06, "level 0 background = 0.6 after 0.2 threshold");
        Expect(l1BackgroundNear06, "level 1 background stays 0.6 (no second threshold subtraction)");
        pipeline.Shutdown();
    }

    void TestHdrFiniteImpulseAndTinyEnergy(Rig& rig)
    {
        ++g_cases;
        D3D11SmoothBloomPipeline pipeline;
        Expect(pipeline.Initialize(rig.Device.Get(), rig.Context.Get(), ShaderBytecode()).HasValue(), "HDR test init");

        ColorTarget input, output;
        Expect(input.InitDynamicSrv(rig.Device.Get(), 640U, 360U), "impulse dynamic input");
        Expect(output.InitRtv(rig.Device.Get(), 640U, 360U, true), "impulse output RTV");

        const std::uint32_t zero = PackR11G11B10(0.0F, 0.0F, 0.0F);
        std::vector<std::uint32_t> raw(640U * 360U, zero);
        for (UINT y = 178U; y < 182U; ++y)
        {
            for (UINT x = 318U; x < 322U; ++x)
            {
                raw[static_cast<std::size_t>(y) * 640U + x] = PackR11G11B10(40.0F, 20.0F, 10.0F);
            }
        }
        const UINT tinyX = 120U, tinyY = 80U;
        for (UINT y = tinyY; y < tinyY + 4U; ++y)
        {
            for (UINT x = tinyX; x < tinyX + 4U; ++x)
            {
                raw[static_cast<std::size_t>(y) * 640U + x] = PackR11G11B10(0.30F, 0.30F, 0.30F);
            }
        }
        const std::uint32_t nanInfPacked = 0x7C1u | (0x7C0u << 11) | (0x3E1u << 22);
        for (UINT y = 200U; y < 210U; ++y)
        {
            for (UINT x = 500U; x < 510U; ++x)
            {
                raw[static_cast<std::size_t>(y) * 640U + x] = nanInfPacked;
            }
        }

        Expect(input.WritePacked(rig.Context.Get(), raw), "write impulse + tiny star + NaN/Inf input");
        Expect(pipeline.RenderQuarter(input.Srv.Get(), output.Rtv.Get()).HasValue(), "Quarter HDR/NaN input render succeeds");

        std::vector<Pixel3> pixels;
        UINT w = 0, h = 0;
        Expect(ReadRtvPixels(rig.Device.Get(), rig.Context.Get(), output.Rtv.Get(), pixels, w, h) && AllFinite(pixels),
            "output contains no NaN or Inf despite NaN/Inf input region");

        double sumBright = 0.0, sumFar = 0.0, sumTinyRegion = 0.0;
        float maxVal = 0.0F;
        bool nonNegative = true;
        for (UINT y = 0; y < h; ++y)
        {
            for (UINT x = 0; x < w; ++x)
            {
                const float v = pixels[static_cast<std::size_t>(y) * w + x].R;
                if (!(v >= 0.0F)) nonNegative = false;
                if (v > maxVal) maxVal = v;
                const double dx = static_cast<double>(x) - 320.0;
                const double dy = static_cast<double>(y) - 180.0;
                const double r2 = dx * dx + dy * dy;
                sumBright += static_cast<double>(v);
                if (r2 > 40.0 * 40.0 && r2 < 80.0 * 80.0)
                {
                    sumFar += static_cast<double>(v);
                }
                if (x >= tinyX - 6U && x < tinyX + 10U && y >= tinyY - 6U && y < tinyY + 10U)
                {
                    sumTinyRegion += static_cast<double>(v);
                }
            }
        }
        std::printf("HDR_IMPULSE sumTotal=%.3f sumFarRing40to80=%.3f sumTinyRegion=%.4f peakR=%.4f\n",
            sumBright, sumFar, sumTinyRegion, maxVal);
        Expect(nonNegative, "all output R channels non-negative");
        Expect(sumBright > 1.0 && std::isfinite(sumBright), "integrated bloom energy finite and positive");
        Expect(sumFar > 0.0, "bloom support extends well beyond 15x15 kernel (energy at radius 40..80 px)");
        Expect(sumTinyRegion > 0.001, "tiny above-threshold star energy preserved in non-overlapping region");

        ColorTarget scene;
        Expect(scene.InitRtv(rig.Device.Get(), 2560U, 1440U, true), "Half HDR scene RTV");
        scene.Clear(rig.Context.Get(), 0.0F, 0.0F, 0.0F);
        ID3D11ShaderResourceView* outHalf = nullptr;
        Expect(pipeline.RenderHalf(scene.Rtv.Get(), &outHalf).HasValue() && outHalf != nullptr,
            "Half render after Quarter reallocates base to half-res and succeeds");
    }

    void TestStateAndRefRestoration(Rig& rig)
    {
        ++g_cases;
        D3D11SmoothBloomPipeline pipeline;
        const ULONG ctxRefBase = RefCount(rig.Context.Get());


        ColorTarget input, output, scene, sentinelTex;
        Expect(input.InitRtv(rig.Device.Get(), 640U, 360U, true), "state input init");
        Expect(output.InitRtv(rig.Device.Get(), 640U, 360U, true), "state output init");
        Expect(scene.InitRtv(rig.Device.Get(), 512U, 288U, true), "state scene init");
        Expect(sentinelTex.InitRtv(rig.Device.Get(), 32U, 32U, true), "state sentinel texture init");
        input.Clear(rig.Context.Get(), 1.5F, 1.5F, 1.5F);
        scene.Clear(rig.Context.Get(), 1.2F, 1.2F, 1.2F);

        ColorTarget rtTarget;
        Expect(rtTarget.InitRtv(rig.Device.Get(), 32U, 32U, false), "sentinel bound RTV init");
        ComPtr<ID3D11Texture2D> dsvTex;
        D3D11_TEXTURE2D_DESC ddesc{};
        ddesc.Width = 32U;
        ddesc.Height = 32U;
        ddesc.MipLevels = 1;
        ddesc.ArraySize = 1;
        ddesc.Format = DXGI_FORMAT_D32_FLOAT;
        ddesc.SampleDesc.Count = 1;
        ddesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        Expect(SUCCEEDED(rig.Device->CreateTexture2D(&ddesc, nullptr, dsvTex.GetAddressOf())), "sentinel DSV texture");
        ComPtr<ID3D11DepthStencilView> dsv;
        Expect(SUCCEEDED(rig.Device->CreateDepthStencilView(dsvTex.Get(), nullptr, dsv.GetAddressOf())), "sentinel DSV create");

        ComPtr<ID3D11Buffer> preCb;
        D3D11_BUFFER_DESC cbd{};
        cbd.ByteWidth = 16;
        cbd.Usage = D3D11_USAGE_DYNAMIC;
        cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        Expect(SUCCEEDED(rig.Device->CreateBuffer(&cbd, nullptr, preCb.GetAddressOf())), "sentinel PS CB");

        ComPtr<ID3D11SamplerState> preSampler;
        D3D11_SAMPLER_DESC sd{};
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
        sd.MaxLOD = D3D11_FLOAT32_MAX;
        Expect(SUCCEEDED(rig.Device->CreateSamplerState(&sd, preSampler.GetAddressOf())), "sentinel PS sampler");

        ComPtr<ID3DBlob> vsBlob, psBlob;
        Expect(CompileBlob("float4 main(uint id : SV_VertexID) : SV_Position { return float4(0,0,0,1); }", "vs_5_0", vsBlob.GetAddressOf()),
            "compile sentinel VS");
        Expect(CompileBlob("float4 main() : SV_Target { return float4(0.25,0.5,0.75,1); }", "ps_5_0", psBlob.GetAddressOf()),
            "compile sentinel PS");
        ComPtr<ID3D11VertexShader> preVs;
        ComPtr<ID3D11PixelShader> prePs;
        Expect(SUCCEEDED(rig.Device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, preVs.GetAddressOf())),
            "create sentinel VS");
        Expect(SUCCEEDED(rig.Device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, prePs.GetAddressOf())),
            "create sentinel PS");

        auto* ctx = rig.Context.Get();
        ctx->Flush();
        const ULONG devRefPreInit = RefCount(rig.Device.Get());
        Expect(pipeline.Initialize(rig.Device.Get(), rig.Context.Get(), ShaderBytecode()).HasValue(), "state test init");
        ID3D11RenderTargetView* rtvs[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
        rtvs[0] = rtTarget.Rtv.Get();
        ctx->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rtvs, dsv.Get());
        ID3D11ShaderResourceView* preSrvs[2] = { sentinelTex.Srv.Get(), input.Srv.Get() };
        ctx->PSSetShaderResources(0, 2, preSrvs);
        ctx->PSSetConstantBuffers(0, 1, preCb.GetAddressOf());
        ctx->PSSetSamplers(0, 1, preSampler.GetAddressOf());
        ctx->VSSetShader(preVs.Get(), nullptr, 0);
        ctx->PSSetShader(prePs.Get(), nullptr, 0);
        D3D11_VIEWPORT preVp{};
        preVp.TopLeftX = 3.0F;
        preVp.TopLeftY = 4.0F;
        preVp.Width = 20.0F;
        preVp.Height = 12.0F;
        preVp.MinDepth = 0.2F;
        preVp.MaxDepth = 0.8F;
        ctx->RSSetViewports(1, &preVp);
        D3D11_RECT preScissor{ 1, 2, 21, 13 };
        ctx->RSSetScissorRects(1, &preScissor);

        D3D11StateSnapshot before;
        Expect(before.Capture(ctx) == D3D11StateStatus::Success, "baseline D3D11StateSnapshot captured");
        const ULONG inSrvRef = RefCount(input.Srv.Get());
        const ULONG outRtvRef = RefCount(output.Rtv.Get());
        const ULONG sceneRtvRef = RefCount(scene.Rtv.Get());
        const ULONG preSrvRef = RefCount(sentinelTex.Srv.Get());
        const ULONG preCbRef = RefCount(preCb.Get());
        const ULONG ctxRefBound = RefCount(ctx);

        Expect(pipeline.RenderQuarter(input.Srv.Get(), output.Rtv.Get()).HasValue(), "state test Quarter warm render");
        ID3D11ShaderResourceView* finalSrv = nullptr;
        Expect(pipeline.RenderHalf(scene.Rtv.Get(), &finalSrv).HasValue(), "state test Half warm render");
        ctx->Flush();
        const ULONG devWarm = RefCount(rig.Device.Get());
        Expect(pipeline.RenderQuarter(input.Srv.Get(), output.Rtv.Get()).HasValue(), "state test Quarter render");
        Expect(before.Compare(ctx), "Quarter restores full C15-covered context state");
        Expect(pipeline.RenderHalf(scene.Rtv.Get(), &finalSrv).HasValue(), "state test Half render");
        Expect(before.Compare(ctx), "Half restores full C15-covered context state");
        ctx->Flush();
        Expect(RefCount(rig.Device.Get()) == devWarm, "steady Quarter/Half renders add zero net device refs");
        Expect(RefCount(input.Srv.Get()) == inSrvRef, "input SRV ref unchanged");
        Expect(RefCount(output.Rtv.Get()) == outRtvRef, "output RTV ref unchanged");
        Expect(RefCount(scene.Rtv.Get()) == sceneRtvRef, "scene RTV ref unchanged");
        Expect(RefCount(sentinelTex.Srv.Get()) == preSrvRef, "sentinel SRV ref unchanged");
        Expect(RefCount(preCb.Get()) == preCbRef, "pre CB ref unchanged");
        Expect(RefCount(ctx) == ctxRefBound, "context refcount unchanged");
        Expect(pipeline.GetFinalOutputSrv() == finalSrv, "Half final SRV getter stable after Half renders");

        ID3D11RenderTargetView* boundRtv = nullptr;
        ctx->OMGetRenderTargets(1, &boundRtv, nullptr);
        Expect(boundRtv == rtTarget.Rtv.Get(), "original RTV0 binding restored");
        if (boundRtv != nullptr) boundRtv->Release();

        before.Release();
        pipeline.Shutdown();
        rig.Context->Flush();
        Expect(RefCount(rig.Device.Get()) == devRefPreInit && RefCount(ctx) == ctxRefBase,
            "device/context refs after Shutdown+Flush equal pre-init baseline");
        ctx->OMSetRenderTargets(0, nullptr, nullptr);
        ID3D11ShaderResourceView* nullSrvs[2] = { nullptr, nullptr };
        ctx->PSSetShaderResources(0, 2, nullSrvs);
        ID3D11Buffer* nullCb = nullptr;
        ctx->PSSetConstantBuffers(0, 1, &nullCb);
        ID3D11SamplerState* nullSampler = nullptr;
        ctx->PSSetSamplers(0, 1, &nullSampler);
        ctx->VSSetShader(nullptr, nullptr, 0);
        ctx->PSSetShader(nullptr, nullptr, 0);
        ctx->RSSetViewports(0, nullptr);
        ctx->RSSetScissorRects(0, nullptr);
        Expect(RefCount(rig.Device.Get()) == devRefPreInit && RefCount(rig.Context.Get()) == ctxRefBase,
            "device/context refs unchanged after cleanup");
    }

    void TestSameSizeFourTapKernelExact(Rig& rig)
    {
        ++g_cases;
        D3D11SmoothBloomPipeline pipeline;
        Expect(pipeline.Initialize(rig.Device.Get(), rig.Context.Get(), ShaderBytecode()).HasValue(), "13tap kernel init");
        ColorTarget input, output;
        Expect(input.InitDynamicSrv(rig.Device.Get(), 64U, 64U), "13tap input");
        Expect(output.InitRtv(rig.Device.Get(), 64U, 64U, true), "13tap output");

        std::vector<std::uint32_t> raw(64U * 64U, 0U);
        raw[32U * 64U + 32U] = PackR11G11B10(80.0F, 80.0F, 80.0F);
        Expect(input.WritePacked(rig.Context.Get(), raw), "13tap impulse write");
        Expect(pipeline.RenderQuarter(input.Srv.Get(), output.Rtv.Get()).HasValue(), "13tap Quarter render");

        std::vector<Pixel3> l0;
        UINT w = 0, h = 0;
        Expect(ReadRtvPixels(rig.Device.Get(), rig.Context.Get(), pipeline.GetDownsampleRtv(0), l0, w, h) && w == 64U && h == 64U,
            "read level 0 kernel output");

        UINT nonzeroCount = 0;
        bool allMatch = true;
        for (UINT y = 0; y < h; ++y)
        {
            for (UINT x = 0; x < w; ++x)
            {
                const float v = l0[static_cast<std::size_t>(y) * w + x].R;
                float expected = 0.0F;
                const int dx = static_cast<int>(x) - 32;
                const int dy = static_cast<int>(y) - 32;
                const int ax = dx < 0 ? -dx : dx;
                const int ay = dy < 0 ? -dy : dy;
                if (ax <= 1 && ay <= 1)
                {
                    const float weightX = ax == 0 ? 2.0F : 1.0F;
                    const float weightY = ay == 0 ? 2.0F : 1.0F;
                    expected = 80.0F * weightX * weightY / 16.0F - 0.2F;
                }
                if (v != 0.0F) ++nonzeroCount;
                const float quantizedExpected = QuantizeR11Expected(expected);
                if (std::fabs(v - quantizedExpected) > 1e-4F)
                {
                    if (allMatch) std::printf("K13_FIRST_MISMATCH dx=%d dy=%d actual=%f expected=%f\n", dx, dy, v, quantizedExpected);
                    allMatch = false;
                }
            }
        }
        std::printf("KERNEL1TO1 level0_nonzero=%u expected_nonzero=9 center=%f axis1=%f diagonal1=%f match=%d\n",
            nonzeroCount, l0[32U * 64U + 32U].R, l0[32U * 64U + 31U].R, l0[31U * 64U + 31U].R, allMatch ? 1 : 0);
        Expect(nonzeroCount == 9U, "1:1 four-tap filter produces a gap-free 3x3 tent");
        Expect(allMatch, "1:1 tent weights (1/4 center, 1/8 axis, 1/16 diagonal) minus one threshold match exactly");

        pipeline.Shutdown();
    }

    void TestStageShaderFallback(Rig& rig)
    {
        ++g_cases;
        const char* gsSrc =
            "struct GsIn { float4 pos : POSITION; };\n"
            "[maxvertexcount(3)] void main(triangle GsIn input[3], inout TriangleStream<GsIn> stream) { stream.Append(input[0]); stream.Append(input[1]); stream.Append(input[2]); stream.RestartStrip(); }";
        const char* hsSrc =
            "struct HsCp { float4 pos : POSITION; };\n"
            "struct HsConst { float edges[3] : SV_TessFactor; float inside : SV_InsideTessFactor; };\n"
            "HsConst PatchConst(InputPatch<HsCp, 3> patch) { HsConst o; o.edges[0]=1; o.edges[1]=1; o.edges[2]=1; o.inside=1; return o; }\n"
            "[domain(\"tri\")] [partitioning(\"integer\")] [outputtopology(\"triangle_cw\")] [outputcontrolpoints(3)] [patchconstantfunc(\"PatchConst\")]\n"
            "HsCp main(InputPatch<HsCp, 3> patch, uint i : SV_OutputControlPointID) { return patch[i]; }";
        const char* dsSrc =
            "struct DsCp { float4 pos : POSITION; };\n"
            "struct DsTess { float edges[3] : SV_TessFactor; float inside : SV_InsideTessFactor; };\n"
            "[domain(\"tri\")] float4 main(DsTess tess, const OutputPatch<DsCp, 3> patch, float3 bary : SV_DomainLocation) : SV_Position { return patch[0].pos; }";

        ComPtr<ID3DBlob> gsBlob, hsBlob, dsBlob;
        Expect(CompileBlob(gsSrc, "gs_5_0", gsBlob.GetAddressOf()), "compile GS");
        Expect(CompileBlob(hsSrc, "hs_5_0", hsBlob.GetAddressOf()), "compile HS");
        Expect(CompileBlob(dsSrc, "ds_5_0", dsBlob.GetAddressOf()), "compile DS");
        ComPtr<ID3D11GeometryShader> gs;
        ComPtr<ID3D11HullShader> hs;
        ComPtr<ID3D11DomainShader> ds;
        Expect(SUCCEEDED(rig.Device->CreateGeometryShader(gsBlob->GetBufferPointer(), gsBlob->GetBufferSize(), nullptr, gs.GetAddressOf())), "create GS");
        Expect(SUCCEEDED(rig.Device->CreateHullShader(hsBlob->GetBufferPointer(), hsBlob->GetBufferSize(), nullptr, hs.GetAddressOf())), "create HS");
        Expect(SUCCEEDED(rig.Device->CreateDomainShader(dsBlob->GetBufferPointer(), dsBlob->GetBufferSize(), nullptr, ds.GetAddressOf())), "create DS");

        ColorTarget input, output, scene;
        Expect(input.InitRtv(rig.Device.Get(), 64U, 64U, true), "stage input init");
        Expect(output.InitRtv(rig.Device.Get(), 64U, 64U, true), "stage output init");
        Expect(scene.InitRtv(rig.Device.Get(), 128U, 128U, true), "stage scene init");
        output.Clear(rig.Context.Get(), 4.0F, 5.0F, 6.0F);
        auto* ctx = rig.Context.Get();

        D3D11SmoothBloomPipeline pipeline;
        Expect(pipeline.Initialize(rig.Device.Get(), rig.Context.Get(), ShaderBytecode()).HasValue(), "stage pipeline init");
        Expect(pipeline.RenderQuarter(input.Srv.Get(), output.Rtv.Get()).HasValue(), "stage warmup Quarter");
        Expect(pipeline.RenderHalf(scene.Rtv.Get(), nullptr).HasValue(), "stage warmup Half");
        output.Clear(ctx, 4.0F, 5.0F, 6.0F);
        ctx->Flush();

        for (int stage = 0; stage < 4; ++stage)
        {
            const bool bindGs = stage == 0 || stage == 3;
            const bool bindHs = stage == 1 || stage == 3;
            const bool bindDs = stage == 2 || stage == 3;
            ctx->GSSetShader(bindGs ? gs.Get() : nullptr, nullptr, 0);
            ctx->HSSetShader(bindHs ? hs.Get() : nullptr, nullptr, 0);
            ctx->DSSetShader(bindDs ? ds.Get() : nullptr, nullptr, 0);

            ctx->Flush();
            const ULONG gsRef = RefCount(gs.Get()), hsRef = RefCount(hs.Get()), dsRef = RefCount(ds.Get());
            const ULONG devRef = RefCount(rig.Device.Get());
            D3D11StateSnapshot before;
            Expect(before.Capture(ctx) == D3D11StateStatus::Success, "stage baseline snapshot");
            std::vector<std::uint32_t> rawBefore, rawAfter;
            Expect(ReadRawRtvBytes(rig.Device.Get(), ctx, output.Rtv.Get(), rawBefore), "stage RTV bytes before");
            Expect(pipeline.RenderQuarter(input.Srv.Get(), output.Rtv.Get()).HasError(), "Quarter rejects non-null GS/HS/DS");
            ID3D11ShaderResourceView* outSrv = nullptr;
            Expect(pipeline.RenderHalf(scene.Rtv.Get(), &outSrv).HasError(), "Half rejects non-null GS/HS/DS");

            Expect(before.Compare(ctx), "GS/HS/DS fallback context state unchanged");
            Expect(ReadRawRtvBytes(rig.Device.Get(), ctx, output.Rtv.Get(), rawAfter) && rawBefore == rawAfter,
                "GS/HS/DS fallback leaves output RTV bytes identical");
            ctx->Flush();
            std::printf("STAGE_REFS step=%d dev=%lu/%lu gs=%lu/%lu hs=%lu/%lu ds=%lu/%lu\n",
                stage, RefCount(rig.Device.Get()), devRef, RefCount(gs.Get()), gsRef, RefCount(hs.Get()), hsRef, RefCount(ds.Get()), dsRef);
            Expect(RefCount(gs.Get()) == gsRef && RefCount(hs.Get()) == hsRef && RefCount(ds.Get()) == dsRef
                && RefCount(rig.Device.Get()) == devRef, "GS/HS/DS and device refcounts neutral");
            before.Release();

            ctx->GSSetShader(nullptr, nullptr, 0);
            ctx->HSSetShader(nullptr, nullptr, 0);
            ctx->DSSetShader(nullptr, nullptr, 0);
        }
        pipeline.Shutdown();
    }

    void TestFailureSafetyAndCaches(Rig& rig)
    {
        ++g_cases;
        D3D11SmoothBloomPipeline pipeline;

        ColorTarget input, output, scene, newScene, game163;
        Expect(input.InitRtv(rig.Device.Get(), 640U, 360U, true), "fault input init");
        Expect(output.InitRtv(rig.Device.Get(), 640U, 360U, true), "fault Quarter output init");
        Expect(scene.InitRtv(rig.Device.Get(), 2560U, 1440U, true), "fault scene init");
        Expect(newScene.InitRtv(rig.Device.Get(), 2048U, 1024U, true), "fault new-size scene init");
        Expect(game163.InitRtv(rig.Device.Get(), 640U, 360U, true), "fault game 163 init");
        input.Clear(rig.Context.Get(), 1.0F, 1.0F, 1.0F);
        scene.Clear(rig.Context.Get(), 1.0F, 1.0F, 1.0F);
        newScene.Clear(rig.Context.Get(), 1.0F, 1.0F, 1.0F);
        game163.Clear(rig.Context.Get(), 7.0F, 8.0F, 9.0F);
        auto* ctx = rig.Context.Get();
        ctx->Flush();
        const ULONG devRefPreInit = RefCount(rig.Device.Get());
        Expect(pipeline.Initialize(rig.Device.Get(), rig.Context.Get(), ShaderBytecode()).HasValue(), "failure test init");

        Expect(pipeline.RenderQuarter(input.Srv.Get(), output.Rtv.Get()).HasValue(), "warm Quarter before Map faults");
        const std::uint32_t quarterN = pipeline.GetLevelCount();
        rig.Context->Flush();
        const ULONG devRef = RefCount(rig.Device.Get());
        std::size_t quarterMapFaults = 0, quarterBytesExact = 0, quarterStateExact = 0;
        for (std::uint32_t k = 1; k <= 2U * quarterN - 1U; ++k)
        {
            output.Clear(ctx, 7.0F, 8.0F, 9.0F);
            std::vector<std::uint32_t> beforeRaw, afterRaw;
            Expect(ReadRawRtvBytes(rig.Device.Get(), ctx, output.Rtv.Get(), beforeRaw), "pre-fault RTV raw bytes");
            D3D11StateSnapshot before;
            Expect(before.Capture(ctx) == D3D11StateStatus::Success, "pre-fault snapshot");

            D3D11SmoothBloomFaultConfig fault{};
            fault.FailMapCallIndex = k;
            pipeline.SetFaultConfigForTesting(fault);
            const auto r = pipeline.RenderQuarter(input.Srv.Get(), output.Rtv.Get());
            if (r.HasError() && !pipeline.IsDeviceLost()) ++quarterMapFaults;
            if (ReadRawRtvBytes(rig.Device.Get(), ctx, output.Rtv.Get(), afterRaw) && beforeRaw == afterRaw) ++quarterBytesExact;
            rig.Context->Flush();
            if (before.Compare(ctx) && RefCount(rig.Device.Get()) == devRef) ++quarterStateExact;
            before.Release();
        }
        pipeline.SetFaultConfigForTesting(D3D11SmoothBloomFaultConfig{});
        Expect(quarterMapFaults == 2U * quarterN - 1U, "all Quarter Map fault steps return Failure without device-lost latch");
        Expect(quarterBytesExact == 2U * quarterN - 1U, "Quarter Map faults leave game RTV byte-exact for original second-blur fallback");
        Expect(quarterStateExact == 2U * quarterN - 1U, "Quarter Map faults restore exact state and device ref");
        output.Clear(ctx, 7.0F, 8.0F, 9.0F);
        Expect(pipeline.RenderQuarter(input.Srv.Get(), output.Rtv.Get()).HasValue(), "Quarter recovers after Map faults cleared");

        ID3D11ShaderResourceView* halfOut = nullptr;
        Expect(pipeline.RenderHalf(scene.Rtv.Get(), &halfOut).HasValue(), "warm Half before Map faults");
        const std::uint32_t halfN = pipeline.GetLevelCount();
        ID3D11ShaderResourceView* const sentinelSrv = input.Srv.Get();
        const std::uint64_t sceneSrvCreationsBefore = pipeline.GetSceneSrvCreationCount();
        std::size_t halfMapFaults = 0, game163Exact = 0, halfOutUnchanged = 0;
        for (std::uint32_t k = 1; k <= 2U * halfN - 1U; ++k)
        {
            std::vector<std::uint32_t> beforeRaw, afterRaw;
            Expect(ReadRawRtvBytes(rig.Device.Get(), ctx, game163.Rtv.Get(), beforeRaw), "game 163 bytes before Half fault");
            D3D11StateSnapshot before;
            Expect(before.Capture(ctx) == D3D11StateStatus::Success, "Half pre-fault snapshot");
            ID3D11ShaderResourceView* outParam = sentinelSrv;

            D3D11SmoothBloomFaultConfig fault{};
            fault.FailMapCallIndex = k;
            pipeline.SetFaultConfigForTesting(fault);
            const auto r = pipeline.RenderHalf(scene.Rtv.Get(), &outParam);
            if (r.HasError() && !pipeline.IsDeviceLost()) ++halfMapFaults;
            if (ReadRawRtvBytes(rig.Device.Get(), ctx, game163.Rtv.Get(), afterRaw) && beforeRaw == afterRaw) ++game163Exact;
            if (outParam == sentinelSrv && before.Compare(ctx)) ++halfOutUnchanged;
            before.Release();
        }
        pipeline.SetFaultConfigForTesting(D3D11SmoothBloomFaultConfig{});
        Expect(halfMapFaults == 2U * halfN - 1U, "all Half Map fault steps return Failure");
        Expect(game163Exact == 2U * halfN - 1U && halfOutUnchanged == 2U * halfN - 1U,
            "Half Map faults leave game 163 bytes and caller out-SRV untouched");

        const ULONG prevDown0Ref = RefCount(pipeline.GetDownsampleRtv(0));
        ID3D11RenderTargetView* const prevDown0 = pipeline.GetDownsampleRtv(0);
        {
            D3D11SmoothBloomFaultConfig fault{};
            fault.FailTargetResourceIndex = 5;
            pipeline.SetFaultConfigForTesting(fault);
            Expect(pipeline.RenderHalf(newScene.Rtv.Get(), nullptr).HasError(),
                "Half scene-SRV candidate succeeds then target resize fails -> returns Failure");
            Expect(pipeline.GetBaseWidth() == 1280U && pipeline.GetBaseHeight() == 720U
                && pipeline.GetDownsampleRtv(0) == prevDown0 && RefCount(prevDown0) == prevDown0Ref
                && pipeline.GetSceneSrvCreationCount() == sceneSrvCreationsBefore,
                "coupled Half failure preserves previous targets and cached scene SRV count");
            pipeline.SetFaultConfigForTesting(D3D11SmoothBloomFaultConfig{});
        }

        const std::uint64_t srvCountBeforeFault = pipeline.GetSceneSrvCreationCount();
        ID3D11ShaderResourceView* const prevFinalSrv = pipeline.GetFinalOutputSrv();
        {
            D3D11SmoothBloomFaultConfig fault{};
            fault.FailSceneSrvCallIndex = 1;
            pipeline.SetFaultConfigForTesting(fault);
            Expect(pipeline.RenderHalf(newScene.Rtv.Get(), nullptr).HasError(), "scene SRV cache-miss fault fails Half");
            Expect(pipeline.GetSceneSrvCreationCount() == srvCountBeforeFault
                && pipeline.GetFinalOutputSrv() == prevFinalSrv, "scene SRV fault preserves previous SRV cache and counters");
            Expect(pipeline.RenderHalf(scene.Rtv.Get(), nullptr).HasValue(),
                "scene SRV cache HIT bypasses SRV creation fault injection (zero CreateSRV calls)");
            pipeline.SetFaultConfigForTesting(D3D11SmoothBloomFaultConfig{});
        }

        output.Clear(ctx, 7.0F, 8.0F, 9.0F);
        ctx->Flush();
        const ULONG devRefNeg = RefCount(rig.Device.Get());
        std::vector<std::uint32_t> rawBefore, rawAfter;
        Expect(ReadRawRtvBytes(rig.Device.Get(), ctx, output.Rtv.Get(), rawBefore), "negative Quarter pre bytes");
        Expect(pipeline.RenderQuarter(nullptr, output.Rtv.Get()).HasError(), "null Quarter input SRV rejected");
        Expect(pipeline.RenderQuarter(input.Srv.Get(), nullptr).HasError(), "null Quarter output RTV rejected");

        {
            ComPtr<ID3D11Device> otherDev;
            ComPtr<ID3D11DeviceContext> otherCtx;
            Expect(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
                otherDev.GetAddressOf(), nullptr, otherCtx.GetAddressOf())), "create temporary second WARP device for ownership test");
            ColorTarget otherTex;
            Expect(otherTex.InitRtv(otherDev.Get(), 64U, 64U, true), "other-device texture created");
            Expect(pipeline.RenderQuarter(otherTex.Srv.Get(), output.Rtv.Get()).HasError(), "foreign-device input SRV rejected");
            Expect(pipeline.RenderQuarter(input.Srv.Get(), otherTex.Rtv.Get()).HasError(), "foreign-device output RTV rejected");
            Expect(pipeline.RenderHalf(otherTex.Rtv.Get(), nullptr).HasError(), "foreign-device scene RTV rejected for Half");
        }
        Expect(pipeline.RenderHalf(nullptr, nullptr).HasError(), "null Half scene RTV rejected");
        ctx->Flush();
        Expect(ReadRawRtvBytes(rig.Device.Get(), ctx, output.Rtv.Get(), rawAfter) && rawBefore == rawAfter,
            "negative Quarter arguments leave output RTV bytes unchanged");
        Expect(RefCount(rig.Device.Get()) == devRefNeg, "negative Quarter arguments leave device ref unchanged");

        D3D11SmoothBloomPipeline lostPipeline;
        Expect(lostPipeline.Initialize(rig.Device.Get(), rig.Context.Get(), ShaderBytecode()).HasValue(), "device-lost test pipeline init");
        {
            D3D11SmoothBloomFaultConfig fault{};
            fault.FailMapCallIndex = 1;
            fault.SimulatedFailureHresult = static_cast<long>(DXGI_ERROR_DEVICE_REMOVED);
            lostPipeline.SetFaultConfigForTesting(fault);
            Expect(lostPipeline.RenderQuarter(input.Srv.Get(), output.Rtv.Get()).HasError() && lostPipeline.IsDeviceLost(),
                "simulated DXGI_ERROR_DEVICE_REMOVED latches DeviceLost");
            lostPipeline.SetFaultConfigForTesting(D3D11SmoothBloomFaultConfig{});
            Expect(lostPipeline.RenderQuarter(input.Srv.Get(), output.Rtv.Get()).HasError(),
                "latched device-lost pipeline rejects further renders");
            Expect(lostPipeline.Shutdown().HasValue() && !lostPipeline.IsInitialized(), "device-lost pipeline shutdown clean");
        }
        Expect(rig.Device->GetDeviceRemovedReason() == S_OK, "physical WARP device healthy after simulated removal latch");
        pipeline.Shutdown();
        rig.Context->Flush();
        Expect(RefCount(rig.Device.Get()) == devRefPreInit, "failure test device refcount baseline after Shutdown");
    }

    void TestZeroSteadyStateAllocation(Rig& rig)
    {
        ++g_cases;
        D3D11SmoothBloomPipeline pipeline;

        ColorTarget qInA, qInB, qOutA, qOutB, scene;
        Expect(qInA.InitRtv(rig.Device.Get(), 640U, 360U, true), "qInA");
        Expect(qInB.InitRtv(rig.Device.Get(), 640U, 360U, true), "qInB");
        Expect(qOutA.InitRtv(rig.Device.Get(), 640U, 360U, true), "qOutA");
        Expect(qOutB.InitRtv(rig.Device.Get(), 640U, 360U, true), "qOutB");
        Expect(scene.InitRtv(rig.Device.Get(), 512U, 288U, true), "alloc Half scene");
        qInA.Clear(rig.Context.Get(), 1.0F, 1.0F, 1.0F);
        qInB.Clear(rig.Context.Get(), 1.5F, 1.5F, 1.5F);
        scene.Clear(rig.Context.Get(), 1.0F, 1.0F, 1.0F);
        rig.Context->Flush();
        const ULONG devRefPreInit = RefCount(rig.Device.Get());
        Expect(pipeline.Initialize(rig.Device.Get(), rig.Context.Get(), ShaderBytecode()).HasValue(), "alloc test init");

        for (int i = 0; i < 10; ++i)
        {
            Expect(pipeline.RenderQuarter(qInA.Srv.Get(), qOutA.Rtv.Get()).HasValue(), "Quarter warmup");
        }
        const std::uint64_t qTexCreations = pipeline.GetTargetTextureCreationCount();
        const std::uint64_t qSrvCreations = pipeline.GetSceneSrvCreationCount();
        const ULONG devRef = RefCount(rig.Device.Get());

        std::size_t qBad = 0;
        g_countNew = true;
        g_newCalls = 0;
        for (int i = 0; i < 100; ++i)
        {
            ID3D11ShaderResourceView* in = (i & 1) != 0 ? qInB.Srv.Get() : qInA.Srv.Get();
            ID3D11RenderTargetView* out = (i & 2) != 0 ? qOutB.Rtv.Get() : qOutA.Rtv.Get();
            if (pipeline.RenderQuarter(in, out).HasError()) ++qBad;
        }
        const std::size_t qNewCalls = g_newCalls;
        g_countNew = false;
        Expect(pipeline.GetSceneSrvCreationCount() == qSrvCreations, "Quarter steady loop creates zero scene SRVs");
        rig.Context->Flush();
        Expect(RefCount(rig.Device.Get()) == devRef, "Quarter steady batch adds zero net device refs");

        for (int i = 0; i < 10; ++i)
        {
            Expect(pipeline.RenderHalf(scene.Rtv.Get(), nullptr).HasValue(), "Half warmup after Quarter");
        }
        const std::uint64_t hTexCreations = pipeline.GetTargetTextureCreationCount();
        const std::uint64_t hSrvCreations = pipeline.GetSceneSrvCreationCount();
        rig.Context->Flush();
        const ULONG hDevRef = RefCount(rig.Device.Get());
        std::size_t hBad = 0;
        g_newCalls = 0;
        g_countNew = true;
        for (int i = 0; i < 100; ++i)
        {
            ID3D11ShaderResourceView* outSrv = nullptr;
            if (pipeline.RenderHalf(scene.Rtv.Get(), (i & 1) != 0 ? &outSrv : nullptr).HasError()) ++hBad;
            if ((i & 1) != 0 && outSrv == nullptr) ++hBad;
        }
        const std::size_t hNewCalls = g_newCalls;
        g_countNew = false;

        std::printf("STEADY_ALLOC quarterNew=%zu halfNew=%zu quarterBad=%zu halfBad=%zu qTexDelta=%llu hTexDelta=%llu hSrvDelta=%llu\n",
            qNewCalls, hNewCalls, qBad, hBad,
            static_cast<unsigned long long>(pipeline.GetTargetTextureCreationCount() - hTexCreations),
            static_cast<unsigned long long>(hTexCreations - qTexCreations),
            static_cast<unsigned long long>(pipeline.GetSceneSrvCreationCount() - hSrvCreations));

        Expect(qNewCalls == 0U && qBad == 0U, "100 steady-state Quarter renders perform zero heap allocations and all succeed");
        Expect(hNewCalls == 0U && hBad == 0U, "100 steady-state Half renders perform zero heap allocations and all succeed");
        Expect(pipeline.GetTargetTextureCreationCount() - hTexCreations == 0U, "Half steady loop creates zero targets");
        Expect(hTexCreations - qTexCreations == (2U * 5U - 1U) * 1U, "Half warm-up allocated exactly one 5-level target set (256x144 base -> N=5)");
        Expect(pipeline.GetSceneSrvCreationCount() - hSrvCreations == 0U, "Half steady loop creates zero scene SRVs");
        rig.Context->Flush();
        Expect(RefCount(rig.Device.Get()) == hDevRef, "Half steady render batch keeps exact device refcount");

        pipeline.Shutdown();
        rig.Context->Flush();
        Expect(RefCount(rig.Device.Get()) == devRefPreInit, "Shutdown after steady batches returns device ref to pre-init baseline");
    }
}

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    Rig rig;
    if (!rig.Init())
    {
        std::printf("FATAL: WARP D3D11CreateDevice failed\n");
        return 2;
    }
    std::printf("WARP featureLevel=0x%x debugLayer=%d\n", static_cast<unsigned>(rig.Device->GetFeatureLevel()),
        rig.DebugLayerEnabled ? 1 : 0);
    if (rig.DebugLayerEnabled)
    {
        ComPtr<ID3D11InfoQueue> iq;
        if (SUCCEEDED(rig.Device->QueryInterface(__uuidof(ID3D11InfoQueue), reinterpret_cast<void**>(iq.GetAddressOf()))))
        {
            iq->ClearStoredMessages();
        }
    }

    try
    {
        TestShaderReflection();
        TestInitializeAndPartialFaults(rig);
        TestTargetDimsLevelsAndWeights(rig);
        TestQuarterUniformWeightsAndThresholdOnce(rig);
        TestHalfUniformCacheAndPrivateSrv(rig);
        TestBrightOnlyAtBaseAndNonUniformInput(rig);
        TestSameSizeFourTapKernelExact(rig);
        TestHdrFiniteImpulseAndTinyEnergy(rig);
        TestStateAndRefRestoration(rig);
        TestStageShaderFallback(rig);
        // moved
        TestFailureSafetyAndCaches(rig);
        TestZeroSteadyStateAllocation(rig);
    }
    catch (const std::exception& e)
    {
        g_countNew = false;
        ++g_failures;
        std::printf("EXCEPTION: %s\n", e.what());
    }

    rig.Context->Flush();
    if (rig.DebugLayerEnabled)
    {
        ComPtr<ID3D11InfoQueue> iq;
        if (SUCCEEDED(rig.Device.Get()->QueryInterface(__uuidof(ID3D11InfoQueue), reinterpret_cast<void**>(iq.GetAddressOf()))))
        {
            const UINT64 count = iq->GetNumStoredMessages();
            UINT errOrCorrupt = 0;
            for (UINT64 i = 0; i < count; ++i)
            {
                SIZE_T len = 0;
                if (SUCCEEDED(iq->GetMessage(i, nullptr, &len)) && len > 0)
                {
                    std::vector<std::byte> buf(len);
                    D3D11_MESSAGE* msg = reinterpret_cast<D3D11_MESSAGE*>(buf.data());
                    if (SUCCEEDED(iq->GetMessage(i, msg, &len)))
                    {
                        if (msg->Severity == D3D11_MESSAGE_SEVERITY_ERROR || msg->Severity == D3D11_MESSAGE_SEVERITY_CORRUPTION)
                        {
                            ++errOrCorrupt;
                            std::printf("D3D_DEBUG_MSG[%llu] sev=%d id=%lld: %s\n",
                                static_cast<unsigned long long>(i), static_cast<int>(msg->Severity),
                                static_cast<long long>(msg->ID), msg->pDescription != nullptr ? msg->pDescription : "");
                        }
                    }
                }
            }
            std::printf("D3D_INFOQUEUE total=%llu errors=%u\n", static_cast<unsigned long long>(count), errOrCorrupt);
            if (errOrCorrupt != 0) ++g_failures;
        }
    }
    std::printf("D3D11SmoothBloomPipelineTests cases=%zu checks=%zu failures=%zu\n", g_cases, g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
