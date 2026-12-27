#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <d3d11.h>
#include <d3d11shader.h>
#include <d3dcompiler.h>
#include <dxgi.h>

#include "Core/Catalog/CatalogRotation.h"
#include "Core/Rendering/RenderSettingsValidator.h"
#include "Infrastructure/Rendering/D3D11BloomPipeline.h"
#include "Infrastructure/Rendering/D3D11StarRenderer.h"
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
#include <numbers>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

using BYTE = unsigned char;
#include "StarSplatVert.fxc.h"
#include "StarSplatPixel.fxc.h"
#include "Fullscreen.fxc.h"
#include "ClassicComposite.fxc.h"
#include "SoftPrefilter.fxc.h"
#include "BlurX.fxc.h"
#include "BlurY.fxc.h"
#include "SoftComposite.fxc.h"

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

    static_assert(sizeof(BloomCompositeConstantsData) == 48 && alignof(BloomCompositeConstantsData) == 16);
    static_assert(offsetof(BloomCompositeConstantsData, ScreenSize) == 0);
    static_assert(offsetof(BloomCompositeConstantsData, InvScreenSize) == 8);
    static_assert(offsetof(BloomCompositeConstantsData, BloomThreshold) == 16);
    static_assert(offsetof(BloomCompositeConstantsData, BloomIntensity) == 20);
    static_assert(offsetof(BloomCompositeConstantsData, ExtinctionPreview) == 24);
    static_assert(offsetof(BloomCompositeConstantsData, DimmingPreview) == 28);
    static_assert(offsetof(BloomCompositeConstantsData, EnableTonemapping) == 32);
    static_assert(offsetof(BloomCompositeConstantsData, OutputSrgb) == 36);
    static_assert(offsetof(BloomCompositeConstantsData, ReservedPad) == 40);

    static_assert(sizeof(SoftPrefilterConstantsData) == 48 && alignof(SoftPrefilterConstantsData) == 16);
    static_assert(offsetof(SoftPrefilterConstantsData, SourceSize) == 0);
    static_assert(offsetof(SoftPrefilterConstantsData, InvSourceSize) == 8);
    static_assert(offsetof(SoftPrefilterConstantsData, BloomThreshold) == 16);
    static_assert(offsetof(SoftPrefilterConstantsData, BloomKnee) == 20);
    static_assert(offsetof(SoftPrefilterConstantsData, OutputSize) == 24);
    static_assert(offsetof(SoftPrefilterConstantsData, InvOutputSize) == 32);
    static_assert(offsetof(SoftPrefilterConstantsData, ReservedPad) == 40);

    static_assert(sizeof(SoftBlurConstantsData) == 16 && alignof(SoftBlurConstantsData) == 16);
    static_assert(offsetof(SoftBlurConstantsData, TexelSize) == 0);
    static_assert(offsetof(SoftBlurConstantsData, BloomSpread) == 8);
    static_assert(offsetof(SoftBlurConstantsData, Pad) == 12);

    static_assert(!std::is_copy_constructible_v<D3D11BloomPipeline>);
    static_assert(!std::is_copy_constructible_v<D3D11StarRenderer>);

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

    float HalfToFloat(std::uint16_t h)
    {
        const std::uint32_t sign = static_cast<std::uint32_t>(h & 0x8000u) << 16;
        const std::uint32_t exp = (h >> 10) & 0x1Fu;
        const std::uint32_t mant = h & 0x3FFu;
        std::uint32_t bits = 0;
        if (exp == 0)
        {
            if (mant == 0) bits = sign;
            else
            {
                std::uint32_t m = mant;
                std::uint32_t e = 0;
                while ((m & 0x400u) == 0) { m <<= 1; ++e; }
                m &= 0x3FFu;
                bits = sign | ((113u - e) << 23) | (m << 13);
            }
        }
        else if (exp == 31u) bits = sign | 0x7F800000u | (mant << 13);
        else bits = sign | ((exp + 112u) << 23) | (mant << 13);
        float out = 0.0F;
        std::memcpy(&out, &bits, sizeof(out));
        return out;
    }

    float DecodeUnsignedFloat(std::uint32_t bits, std::uint32_t mantissaBits)
    {
        const std::uint32_t exp = (bits >> mantissaBits) & 0x1Fu;
        const std::uint32_t mant = bits & ((1u << mantissaBits) - 1u);
        const double unit = static_cast<double>(1u << mantissaBits);
        if (exp == 0u) return static_cast<float>(std::ldexp(static_cast<double>(mant) / unit, -14));
        if (exp == 31u) return mant == 0u ? std::numeric_limits<float>::infinity() : std::numeric_limits<float>::quiet_NaN();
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

    struct TargetSurface
    {
        ComPtr<ID3D11Texture2D> Tex;
        ComPtr<ID3D11RenderTargetView> Rtv;
        ComPtr<ID3D11DepthStencilView> Dsv;
        ComPtr<ID3D11Texture2D> Staging;
        UINT Width = 0;
        UINT Height = 0;

        bool InitColor(ID3D11Device* device, UINT w, UINT h, DXGI_FORMAT fmt)
        {
            Width = w;
            Height = h;
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = w;
            desc.Height = h;
            desc.MipLevels = 1;
            desc.ArraySize = 1;
            desc.Format = fmt;
            desc.SampleDesc.Count = 1;
            desc.SampleDesc.Quality = 0;
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
            if (FAILED(device->CreateTexture2D(&desc, nullptr, Tex.GetAddressOf()))) return false;
            if (FAILED(device->CreateRenderTargetView(Tex.Get(), nullptr, Rtv.GetAddressOf()))) return false;
            D3D11_TEXTURE2D_DESC sdesc = desc;
            sdesc.Usage = D3D11_USAGE_STAGING;
            sdesc.BindFlags = 0;
            sdesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            return SUCCEEDED(device->CreateTexture2D(&sdesc, nullptr, Staging.GetAddressOf()));
        }

        bool InitDepth(ID3D11Device* device, UINT w, UINT h)
        {
            Width = w;
            Height = h;
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = w;
            desc.Height = h;
            desc.MipLevels = 1;
            desc.ArraySize = 1;
            desc.Format = DXGI_FORMAT_D32_FLOAT;
            desc.SampleDesc.Count = 1;
            desc.SampleDesc.Quality = 0;
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
            if (FAILED(device->CreateTexture2D(&desc, nullptr, Tex.GetAddressOf()))) return false;
            D3D11_DEPTH_STENCIL_VIEW_DESC ddesc{};
            ddesc.Format = DXGI_FORMAT_D32_FLOAT;
            ddesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
            if (FAILED(device->CreateDepthStencilView(Tex.Get(), &ddesc, Dsv.GetAddressOf()))) return false;
            D3D11_TEXTURE2D_DESC sdesc = desc;
            sdesc.Usage = D3D11_USAGE_STAGING;
            sdesc.BindFlags = 0;
            sdesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            return SUCCEEDED(device->CreateTexture2D(&sdesc, nullptr, Staging.GetAddressOf()));
        }

        bool ReadColor(ID3D11DeviceContext* ctx, std::vector<Pixel3>& out) const
        {
            ctx->CopyResource(Staging.Get(), Tex.Get());
            D3D11_MAPPED_SUBRESOURCE mapped{};
            if (FAILED(ctx->Map(Staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return false;
            out.resize(static_cast<std::size_t>(Width) * Height);
            for (UINT y = 0; y < Height; ++y)
            {
                const auto* row = reinterpret_cast<const std::uint32_t*>(
                    static_cast<const std::byte*>(mapped.pData) + static_cast<std::size_t>(y) * mapped.RowPitch);
                for (UINT x = 0; x < Width; ++x) out[static_cast<std::size_t>(y) * Width + x] = DecodeR11G11B10(row[x]);
            }
            ctx->Unmap(Staging.Get(), 0);
            return true;
        }

        bool ReadMotion(ID3D11DeviceContext* ctx, std::vector<std::array<float, 2>>& out) const
        {
            ctx->CopyResource(Staging.Get(), Tex.Get());
            D3D11_MAPPED_SUBRESOURCE mapped{};
            if (FAILED(ctx->Map(Staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return false;
            out.resize(static_cast<std::size_t>(Width) * Height);
            for (UINT y = 0; y < Height; ++y)
            {
                const auto* row = reinterpret_cast<const std::uint16_t*>(
                    static_cast<const std::byte*>(mapped.pData) + static_cast<std::size_t>(y) * mapped.RowPitch);
                for (UINT x = 0; x < Width; ++x)
                {
                    out[static_cast<std::size_t>(y) * Width + x] = {HalfToFloat(row[2 * x]), HalfToFloat(row[2 * x + 1])};
                }
            }
            ctx->Unmap(Staging.Get(), 0);
            return true;
        }

        bool ReadDepthBytes(ID3D11DeviceContext* ctx, std::vector<std::byte>& out) const
        {
            ctx->CopySubresourceRegion(Staging.Get(), 0, 0, 0, 0, Tex.Get(), 0, nullptr);
            D3D11_MAPPED_SUBRESOURCE mapped{};
            if (FAILED(ctx->Map(Staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return false;
            out.resize(static_cast<std::size_t>(Width) * Height * 4);
            for (UINT y = 0; y < Height; ++y)
            {
                std::memcpy(out.data() + static_cast<std::size_t>(y) * Width * 4,
                    static_cast<const std::byte*>(mapped.pData) + static_cast<std::size_t>(y) * mapped.RowPitch,
                    static_cast<std::size_t>(Width) * 4);
            }
            ctx->Unmap(Staging.Get(), 0);
            return true;
        }
    };

    struct RenderTargets
    {
        TargetSurface Scene;
        TargetSurface Motion;
        TargetSurface Depth;

        bool Init(ID3D11Device* device, UINT w, UINT h)
        {
            return Scene.InitColor(device, w, h, DXGI_FORMAT_R11G11B10_FLOAT)
                && Motion.InitColor(device, w, h, DXGI_FORMAT_R16G16_FLOAT)
                && Depth.InitDepth(device, w, h);
        }

        void Clear(ID3D11DeviceContext* ctx, float bg = 0.0F, float depthVal = 1.0F,
            float motionX = 0.0F, float motionY = 0.0F) const
        {
            const float sc[4] = {bg, bg, bg, 0.0F};
            const float mc[4] = {motionX, motionY, 0.0F, 0.0F};
            ctx->ClearRenderTargetView(Scene.Rtv.Get(), sc);
            ctx->ClearRenderTargetView(Motion.Rtv.Get(), mc);
            ctx->ClearDepthStencilView(Depth.Dsv.Get(), D3D11_CLEAR_DEPTH, depthVal, 0);
        }

        bool SnapshotAll(ID3D11DeviceContext* ctx, std::vector<Pixel3>& scene,
            std::vector<std::array<float, 2>>& motion, std::vector<std::byte>& depth) const
        {
            return Scene.ReadColor(ctx, scene) && Motion.ReadMotion(ctx, motion) && Depth.ReadDepthBytes(ctx, depth);
        }
    };

    bool PixelVectorsExact(const std::vector<Pixel3>& a, const std::vector<Pixel3>& b)
    {
        return a.size() == b.size()
            && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(Pixel3)) == 0);
    }

    bool MotionVectorsExact(const std::vector<std::array<float, 2>>& a, const std::vector<std::array<float, 2>>& b)
    {
        return a.size() == b.size()
            && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(std::array<float, 2>)) == 0);
    }

    double SumScene(const std::vector<Pixel3>& p)
    {
        double s = 0.0;
        for (const auto& v : p) s += static_cast<double>(v.R) + v.G + v.B;
        return s;
    }

    float TotalBloomDelta(const std::vector<Pixel3>& withBloom, const std::vector<Pixel3>& zeroBloom)
    {
        double s = 0.0;
        for (std::size_t i = 0; i < withBloom.size() && i < zeroBloom.size(); ++i)
        {
            const float d = (withBloom[i].R - zeroBloom[i].R)
                + (withBloom[i].G - zeroBloom[i].G)
                + (withBloom[i].B - zeroBloom[i].B);
            if (d > 0.0F) s += static_cast<double>(d);
        }
        return static_cast<float>(s);
    }

    bool SameFloatArrays(const std::vector<Pixel3>& a, const std::vector<Pixel3>& b, float tol)
    {
        if (a.size() != b.size()) return false;
        for (std::size_t i = 0; i < a.size(); ++i)
        {
            if (std::abs(a[i].R - b[i].R) > tol || std::abs(a[i].G - b[i].G) > tol || std::abs(a[i].B - b[i].B) > tol)
            {
                return false;
            }
        }
        return true;
    }

    Mat4 MakeViewMatrix(float yawRad, float pitchRad, float tx, float ty, float tz)
    {
        const float cy = std::cos(yawRad), sy = std::sin(yawRad);
        const float cp = std::cos(pitchRad), sp = std::sin(pitchRad);
        const Vector3 fwd{sy * cp, sp, cy * cp};
        const Vector3 r0{fwd.Z, 0.0F, -fwd.X};
        const float rl = r0.Length();
        const Vector3 r{r0.X / rl, r0.Y / rl, r0.Z / rl};
        const Vector3 up{fwd.Y * r.Z - fwd.Z * r.Y, fwd.Z * r.X - fwd.X * r.Z, fwd.X * r.Y - fwd.Y * r.X};
        Mat4 v{};
        v[0] = r.X; v[1] = up.X; v[2] = fwd.X; v[3] = 0.0F;
        v[4] = r.Y; v[5] = up.Y; v[6] = fwd.Y; v[7] = 0.0F;
        v[8] = r.Z; v[9] = up.Z; v[10] = fwd.Z; v[11] = 0.0F;
        v[12] = tx; v[13] = ty; v[14] = tz; v[15] = 1.0F;
        return v;
    }

    Mat4 MakeViewProj(float fovY, float aspect, float yaw, float pitch)
    {
        const float ys = 1.0F / std::tan(fovY * 0.5F);
        const float xs = ys / aspect;
        Mat4 p{};
        p[0] = xs; p[5] = ys; p[10] = 1.0001F; p[11] = 1.0F; p[14] = -0.10001F;
        const Mat4 v = MakeViewMatrix(yaw, pitch, 0.0F, 0.0F, 0.0F);
        Mat4 out{};
        for (std::size_t r = 0; r < 4; ++r)
        {
            for (std::size_t c = 0; c < 4; ++c)
            {
                double sum = 0.0;
                for (std::size_t k = 0; k < 4; ++k)
                    sum += static_cast<double>(v[r * 4 + k]) * static_cast<double>(p[k * 4 + c]);
                out[r * 4 + c] = static_cast<float>(sum);
            }
        }
        return out;
    }

    void SetIdentityRotation(SkyTransformSnapshot& sky)
    {
        sky.RotationRows = {};
        sky.RotationRows[0][0] = 1.0F;
        sky.RotationRows[1][1] = 1.0F;
        sky.RotationRows[2][2] = 1.0F;
        sky.Scale = 1.0F;
    }

    EngineFrame MakeFrame(UINT w, UINT h, const RenderTargets& targets, float yaw = 0.0F)
    {
        EngineFrame frame{};
        frame.Sequence = 1;
        frame.IsValid = true;
        frame.HasTransforms = true;
        frame.HasProjection = true;
        frame.HasViewport = true;
        SetIdentityRotation(frame.CurrentSkyTransform);
        SetIdentityRotation(frame.PreviousSkyTransform);
        frame.CurrentViewProjection = MakeViewProj(1.1F, static_cast<float>(w) / static_cast<float>(h), yaw, 0.0F);
        frame.PreviousViewProjection = frame.CurrentViewProjection;
        frame.Viewport = {0.0F, 0.0F, static_cast<float>(w), static_cast<float>(h), 0.0F, 1.0F};
        frame.Targets.SceneColorRtv = targets.Scene.Rtv.Get();
        frame.Targets.MotionRtv = targets.Motion.Rtv.Get();
        frame.Targets.DepthDsv = targets.Depth.Dsv.Get();
        frame.Targets.Width = w;
        frame.Targets.Height = h;
        frame.Targets.HasSceneColor = true;
        frame.Targets.HasMotion = true;
        frame.Targets.HasDepth = true;
        frame.SkyColorFade = {1.0F, 1.0F, 1.0F, 1.0F};
        return frame;
    }

    Vector3 MakeUnit(float x, float y, float z)
    {
        Vector3 v{x, y, z};
        return v / v.Length();
    }

    StarRecord MakeStar(std::uint64_t id, const Vector3& dir, float mag, Color3 color)
    {
        StarRecord star{};
        star.Id.Origin = CatalogOrigin::Hyg;
        star.Id.Value = id;
        star.Direction = dir;
        star.ApparentMagnitude = mag;
        star.Color = color;
        star.TemperatureK = 6500.0F;
        star.DistancePc = 100.0F;
        star.Spectral = 2;
        star.Hero = false;
        return star;
    }

    Catalog MakeCatalog(const std::vector<StarRecord>& stars)
    {
        Catalog catalog{};
        catalog.Metadata.DisplayName = "C22 Bloom Test";
        catalog.Metadata.Origin = CatalogOrigin::Hyg;
        catalog.Stars = stars;
        return catalog;
    }

    D3D11StarShaderBytecode FullBytecode()
    {
        D3D11StarShaderBytecode b{};
        b.VertexData = kStarSplatVertexShader; b.VertexSize = sizeof(kStarSplatVertexShader);
        b.PixelData = kStarSplatPixelShader; b.PixelSize = sizeof(kStarSplatPixelShader);
        b.FullscreenVertexData = kFullscreenVertexShader; b.FullscreenVertexSize = sizeof(kFullscreenVertexShader);
        b.ClassicCompositePixelData = kClassicCompositePixelShader; b.ClassicCompositePixelSize = sizeof(kClassicCompositePixelShader);
        b.SoftPrefilterPixelData = kSoftPrefilterPixelShader; b.SoftPrefilterPixelSize = sizeof(kSoftPrefilterPixelShader);
        b.BlurXPixelData = kBlurXPixelShader; b.BlurXPixelSize = sizeof(kBlurXPixelShader);
        b.BlurYPixelData = kBlurYPixelShader; b.BlurYPixelSize = sizeof(kBlurYPixelShader);
        b.SoftCompositePixelData = kSoftCompositePixelShader; b.SoftCompositePixelSize = sizeof(kSoftCompositePixelShader);
        return b;
    }

    D3D11BloomShaderBytecode BloomBytecodeOnly()
    {
        D3D11BloomShaderBytecode b{};
        b.FullscreenVertexData = kFullscreenVertexShader; b.FullscreenVertexSize = sizeof(kFullscreenVertexShader);
        b.ClassicCompositePixelData = kClassicCompositePixelShader; b.ClassicCompositePixelSize = sizeof(kClassicCompositePixelShader);
        b.SoftPrefilterPixelData = kSoftPrefilterPixelShader; b.SoftPrefilterPixelSize = sizeof(kSoftPrefilterPixelShader);
        b.BlurXPixelData = kBlurXPixelShader; b.BlurXPixelSize = sizeof(kBlurXPixelShader);
        b.BlurYPixelData = kBlurYPixelShader; b.BlurYPixelSize = sizeof(kBlurYPixelShader);
        b.SoftCompositePixelData = kSoftCompositePixelShader; b.SoftCompositePixelSize = sizeof(kSoftCompositePixelShader);
        return b;
    }

    struct Rig
    {
        ComPtr<ID3D11Device> Device;
        ComPtr<ID3D11DeviceContext> Context;

        bool Init()
        {
            return SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                D3D11_SDK_VERSION, Device.GetAddressOf(), nullptr, Context.GetAddressOf()));
        }
    };

    RenderSettings MakeSettings(BloomMode mode, CustomBloomPipeline pipeline = CustomBloomPipeline::SoftHdr)
    {
        RenderSettings s{};
        s.BloomMode = mode;
        s.BloomPipeline = pipeline;
        s.Exposure = 3.0F;
        s.SizeMode = StarSizeMode::Legacy;
        s.LegacyPixelSigma = 2.0F;
        s.BloomThreshold = 0.02F;
        s.BloomIntensity = 0.5F;
        return s;
    }

    void CheckCbufferLayout(ID3D11ShaderReflection* refl, const char* name, unsigned int expectedSize,
        const std::vector<std::pair<const char*, unsigned int>>& vars)
    {
        Expect(refl != nullptr, name);
        if (refl == nullptr) return;
        D3D11_SHADER_BUFFER_DESC bd{};
        Expect(SUCCEEDED(refl->GetConstantBufferByIndex(0)->GetDesc(&bd)) && bd.Size == expectedSize, name);
        for (const auto& v : vars)
        {
            D3D11_SHADER_VARIABLE_DESC vd{};
            Expect(SUCCEEDED(refl->GetVariableByName(v.first)->GetDesc(&vd)) && vd.StartOffset == v.second, v.first);
        }
    }

    void TestLayoutsAndReflection()
    {
        ++g_cases;
        ID3D11ShaderReflection* classic = nullptr;
        ID3D11ShaderReflection* softComp = nullptr;
        ID3D11ShaderReflection* pre = nullptr;
        ID3D11ShaderReflection* bx = nullptr;
        ID3D11ShaderReflection* by = nullptr;
        ID3D11ShaderReflection* fsVs = nullptr;
        Expect(SUCCEEDED(D3DReflect(kClassicCompositePixelShader, sizeof(kClassicCompositePixelShader), __uuidof(ID3D11ShaderReflection), reinterpret_cast<void**>(&classic))), "reflect classic");
        Expect(SUCCEEDED(D3DReflect(kSoftCompositePixelShader, sizeof(kSoftCompositePixelShader), __uuidof(ID3D11ShaderReflection), reinterpret_cast<void**>(&softComp))), "reflect softComp");
        Expect(SUCCEEDED(D3DReflect(kSoftPrefilterPixelShader, sizeof(kSoftPrefilterPixelShader), __uuidof(ID3D11ShaderReflection), reinterpret_cast<void**>(&pre))), "reflect pre");
        Expect(SUCCEEDED(D3DReflect(kBlurXPixelShader, sizeof(kBlurXPixelShader), __uuidof(ID3D11ShaderReflection), reinterpret_cast<void**>(&bx))), "reflect bx");
        Expect(SUCCEEDED(D3DReflect(kBlurYPixelShader, sizeof(kBlurYPixelShader), __uuidof(ID3D11ShaderReflection), reinterpret_cast<void**>(&by))), "reflect by");
        Expect(SUCCEEDED(D3DReflect(kFullscreenVertexShader, sizeof(kFullscreenVertexShader), __uuidof(ID3D11ShaderReflection), reinterpret_cast<void**>(&fsVs))), "reflect fsVs");

        const std::vector<std::pair<const char*, unsigned int>> compVars{
            {"ScreenSize", 0u}, {"InvScreenSize", 8u}, {"BloomThreshold", 16u}, {"BloomIntensity", 20u},
            {"ExtinctionPreview", 24u}, {"DimmingPreview", 28u}, {"EnableTonemapping", 32u}, {"OutputSrgb", 36u}};
        CheckCbufferLayout(classic, "classic cb 48", 48, compVars);
        CheckCbufferLayout(softComp, "softComp cb 48", 48, compVars);
        CheckCbufferLayout(pre, "prefilter cb 48", 48,
            {{"SourceSize", 0u}, {"InvSourceSize", 8u}, {"BloomThreshold", 16u}, {"BloomKnee", 20u}, {"OutputSize", 24u}, {"InvOutputSize", 32u}});
        CheckCbufferLayout(bx, "blurX cb 16", 16, {{"TexelSize", 0u}, {"BloomSpread", 8u}, {"Pad", 12u}});
        CheckCbufferLayout(by, "blurY cb 16", 16, {{"TexelSize", 0u}, {"BloomSpread", 8u}, {"Pad", 12u}});

        ID3D11ShaderReflection* allPs[5] = {classic, softComp, pre, bx, by};
        for (ID3D11ShaderReflection* r : allPs)
        {
            if (r == nullptr) continue;
            D3D11_SHADER_DESC sd{};
            Expect(SUCCEEDED(r->GetDesc(&sd)) && sd.OutputParameters == 1, "bloom/composite PS outputs only SV_Target0 (no motion output)");

        }
        if (fsVs != nullptr)
        {
            D3D11_SHADER_DESC sd{};
            Expect(SUCCEEDED(fsVs->GetDesc(&sd)) && sd.OutputParameters == 1, "fullscreen VS only SV_POSITION output");
        }

        if (classic) classic->Release();
        if (softComp) softComp->Release();
        if (pre) pre->Release();
        if (bx) bx->Release();
        if (by) by->Release();
        if (fsVs) fsVs->Release();
    }

    void TestBytecodeModesAndBackwardCompatibility(Rig& rig)
    {
        ++g_cases;
        constexpr UINT W = 64, H = 64;
        RenderTargets targets;
        Expect(targets.Init(rig.Device.Get(), W, H), "compat targets init");
        const Catalog catalog = MakeCatalog({MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 1.5F, Color3{1.0F, 0.9F, 0.8F})});
        const auto fullBc = FullBytecode();

        {
            D3D11StarRenderer gameOnly;
            D3D11StarShaderBytecode twoField{};
            twoField.VertexData = fullBc.VertexData; twoField.VertexSize = fullBc.VertexSize;
            twoField.PixelData = fullBc.PixelData; twoField.PixelSize = fullBc.PixelSize;
            Expect(gameOnly.Initialize(rig.Device.Get(), rig.Context.Get(), twoField).HasValue(), "2-field Game-only bytecode init succeeds");
            Expect(!gameOnly.GetBloomPipeline().IsInitialized(), "2-field init leaves bloom pipeline uninitialized");
            RenderSettings gameS = MakeSettings(BloomMode::Game);
            EngineFrame frame = MakeFrame(W, H, targets);
            targets.Clear(rig.Context.Get());
            Expect(gameOnly.Render(catalog, gameS, frame).HasValue(), "Game Render works with 2-field bytecode");
            RenderSettings customS = MakeSettings(BloomMode::Custom);
            Expect(gameOnly.Render(catalog, customS, frame).HasError(), "IRenderBackend Render still rejects Custom (Game unchanged)");
            Expect(gameOnly.RenderPostExtraction(catalog, customS, frame).HasError(), "Custom RenderPostExtraction fails cleanly without bloom shaders");
            RenderSettings offS = MakeSettings(BloomMode::Off);
            targets.Clear(rig.Context.Get());
            Expect(gameOnly.RenderPostExtraction(catalog, offS, frame).HasValue(), "Off direct RenderPostExtraction works without bloom shaders");
            Expect(!gameOnly.GetBloomPipeline().HasPrivateTargets(), "Off with 2-field init allocates no private targets");
            gameOnly.Shutdown();
        }

        const ULONG baseDevRef = RefCount(rig.Device.Get());
        for (int field = 0; field < 6; ++field)
        {
            D3D11StarShaderBytecode partial = fullBc;
            const void* nullPtr = nullptr;
            switch (field)
            {
            case 0: partial.FullscreenVertexData = nullPtr; break;
            case 1: partial.ClassicCompositePixelSize = 0; break;
            case 2: partial.SoftPrefilterPixelData = nullPtr; break;
            case 3: partial.BlurXPixelData = nullPtr; partial.BlurXPixelSize = 0; break;
            case 4: partial.BlurYPixelSize = 3; break;
            case 5: partial.SoftCompositePixelData = nullPtr; break;
            }
            D3D11StarRenderer r;
            const auto init = r.Initialize(rig.Device.Get(), rig.Context.Get(), partial);
            const bool cleaned = r.Shutdown().HasValue() && RefCount(rig.Device.Get()) == baseDevRef;
            Expect(init.HasError() && cleaned, "partial bloom bytecode subset rejected and cleaned");
        }

        D3D11StarRenderer r;
        Expect(r.Initialize(rig.Device.Get(), rig.Context.Get(), fullBc).HasValue(), "all-present 8 shader bytecode init succeeds");
        Expect(r.GetBloomPipeline().IsInitialized(), "bloom pipeline initialized with all 8 bytecodes");
        Expect(r.RenderPostExtraction(catalog, MakeSettings(BloomMode::Game), MakeFrame(W, H, targets)).HasError(),
            "RenderPostExtraction rejects Game mode per contract");
        r.Shutdown();
        Expect(RefCount(rig.Device.Get()) == baseDevRef, "device ref baseline after backward tests");
    }

    void TestGameUnchanged(Rig& rig)
    {
        ++g_cases;
        constexpr UINT W = 64, H = 64;
        RenderTargets targets;
        Expect(targets.Init(rig.Device.Get(), W, H), "game unchanged targets init");
        D3D11StarRenderer r;
        Expect(r.Initialize(rig.Device.Get(), rig.Context.Get(), FullBytecode()).HasValue(), "game unchanged init");
        const Catalog catalog = MakeCatalog({MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 2.0F, Color3{1.0F, 0.8F, 0.6F})});
        RenderSettings gameS = MakeSettings(BloomMode::Game);
        EngineFrame frame = MakeFrame(W, H, targets);
        frame.PreviousViewProjection = MakeViewProj(1.1F, 1.0F, -0.1F, 0.0F);
        targets.Clear(rig.Context.Get(), 0.1F, 1.0F, 0.0F, 0.0F);
        const auto res = r.Render(catalog, gameS, frame);
        Expect(res.HasValue() && res.Value().DidDraw && res.Value().DrawnInstanceCount == 1, "Game IRenderBackend Render draws normally");
        Expect(!r.GetBloomPipeline().HasPrivateTargets() && r.GetBloomPipeline().AllocatedWidth() == 0,
            "Game Render does not allocate private bloom targets");
        std::vector<Pixel3> scene;
        std::vector<std::array<float, 2>> motion;
        std::vector<std::byte> depth, depthBefore;
        (void)targets.Scene.ReadColor(rig.Context.Get(), scene);
        (void)targets.Motion.ReadMotion(rig.Context.Get(), motion);
        targets.Clear(rig.Context.Get(), 0.1F, 1.0F, 0.0F, 0.0F);
        (void)targets.Depth.ReadDepthBytes(rig.Context.Get(), depthBefore);
        (void)depth;
        Expect(SumScene(scene) > 1.0, "Game scene has star contribution");
        r.Shutdown();
    }

    void TestClassicOutputThresholdAndFactors(Rig& rig)
    {
        ++g_cases;
        constexpr UINT W = 96, H = 96;
        RenderTargets gameTargets, customTargets;
        Expect(gameTargets.Init(rig.Device.Get(), W, H) && customTargets.Init(rig.Device.Get(), W, H), "classic targets init");
        D3D11StarRenderer r;
        Expect(r.Initialize(rig.Device.Get(), rig.Context.Get(), FullBytecode()).HasValue(), "classic renderer init");

        const Catalog catalog = MakeCatalog({MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 2.0F, Color3{1.0F, 0.85F, 0.7F})});
        EngineFrame frame = MakeFrame(W, H, gameTargets);
        EngineFrame frameC = MakeFrame(W, H, customTargets);

        RenderSettings gameS = MakeSettings(BloomMode::Game);
        gameTargets.Clear(rig.Context.Get(), 0.0F);
        Expect(r.Render(catalog, gameS, frame).HasValue(), "reference Game splat draw");
        std::vector<Pixel3> gamePixels;
        (void)gameTargets.Scene.ReadColor(rig.Context.Get(), gamePixels);

        RenderSettings classic = MakeSettings(BloomMode::Custom, CustomBloomPipeline::Classic);
        classic.BloomIntensity = 0.0F;
        customTargets.Clear(rig.Context.Get(), 0.0F);
        Expect(r.RenderPostExtraction(catalog, classic, frameC).HasValue(), "Classic intensity=0 render");
        std::vector<Pixel3> c0, c05, c1;
        (void)customTargets.Scene.ReadColor(rig.Context.Get(), c0);

        classic.BloomIntensity = 0.5F;
        customTargets.Clear(rig.Context.Get(), 0.0F);
        Expect(r.RenderPostExtraction(catalog, classic, frameC).HasValue(), "Classic intensity=0.5 render");
        (void)customTargets.Scene.ReadColor(rig.Context.Get(), c05);

        classic.BloomIntensity = 1.0F;
        customTargets.Clear(rig.Context.Get(), 0.0F);
        Expect(r.RenderPostExtraction(catalog, classic, frameC).HasValue(), "Classic intensity=1.0 render");
        (void)customTargets.Scene.ReadColor(rig.Context.Get(), c1);

        float maxZeroVsGameErr = 0.0F;
        float maxLinearityErr = 0.0F;
        float sumC0 = 0.0F, sumC05 = 0.0F, sumC1 = 0.0F;
        for (std::size_t i = 0; i < c0.size(); ++i)
        {
            maxZeroVsGameErr = std::max(maxZeroVsGameErr, std::abs(c0[i].R - gamePixels[i].R));
            const float d05 = c05[i].R - c0[i].R;
            const float d1 = c1[i].R - c0[i].R;
            if (c0[i].R < 0.002F && std::abs(d05) > 0.01F)
            {
                maxLinearityErr = std::max(maxLinearityErr, std::abs(d1 - 2.0F * d05));
            }
            sumC0 += c0[i].R;
            sumC05 += c05[i].R;
            sumC1 += c1[i].R;
        }
        std::printf("CLASSIC zeroVsGameMaxDiff=%.5f sums=(%.3f,%.3f,%.3f) maxLinearityDiff=%.4f\n",
            static_cast<double>(maxZeroVsGameErr), static_cast<double>(sumC0), static_cast<double>(sumC05),
            static_cast<double>(sumC1), static_cast<double>(maxLinearityErr));
        Expect(SameFloatArrays(c0, gamePixels, 0.01F), "Classic intensity=0 equals direct splat HDR on black (no double scale)");
        Expect(sumC05 > sumC0 + 0.05F && sumC1 > sumC05 + 0.05F, "Classic positive bloom adds halo energy");
        Expect(maxLinearityErr < 0.02F, "Classic bloom term scales linearly with BloomIntensity (pinned formula)");

        // In-range threshold behavior on bright star.
        classic.BloomIntensity = 1.0F;
        classic.BloomThreshold = 0.0F;
        customTargets.Clear(rig.Context.Get(), 0.0F);
        Expect(r.RenderPostExtraction(catalog, classic, frameC).HasValue(), "threshold 0 render");
        std::vector<Pixel3> t0, t10;
        (void)customTargets.Scene.ReadColor(rig.Context.Get(), t0);
        classic.BloomThreshold = 0.1F;
        customTargets.Clear(rig.Context.Get(), 0.0F);
        Expect(r.RenderPostExtraction(catalog, classic, frameC).HasValue(), "threshold 0.1 render");
        (void)customTargets.Scene.ReadColor(rig.Context.Get(), t10);
        const float bloomT0 = static_cast<float>(TotalBloomDelta(t0, c0));
        const float bloomT10 = static_cast<float>(TotalBloomDelta(t10, c0));
        std::printf("CLASSIC_THRESHOLD bloomT0=%.4f bloomT0.1=%.4f\n", static_cast<double>(bloomT0), static_cast<double>(bloomT10));
        Expect(bloomT0 > 0.1F && bloomT10 < bloomT0, "higher Classic threshold rejects more bloom taps");

        // Sub-threshold star peak rejected completely in Classic bloom term.
        const Catalog dimCat = MakeCatalog({MakeStar(2, Vector3{0.0F, 0.0F, 1.0F}, 2.0F, Color3{1.0F, 1.0F, 1.0F})});
        RenderSettings dimS = MakeSettings(BloomMode::Custom, CustomBloomPipeline::Classic);
        dimS.Exposure = 0.0F;
        dimS.LegacyPixelSigma = 1.0F;
        dimS.BloomIntensity = 0.0F;
        dimS.BloomThreshold = 0.1F;
        customTargets.Clear(rig.Context.Get(), 0.0F);
        Expect(r.RenderPostExtraction(dimCat, dimS, frameC).HasValue(), "dim star threshold=0.1 intensity=0");
        std::vector<Pixel3> dimZero, dimAtThresh, dimAtZero;
        (void)customTargets.Scene.ReadColor(rig.Context.Get(), dimZero);
        dimS.BloomIntensity = 1.0F;
        customTargets.Clear(rig.Context.Get(), 0.0F);
        Expect(r.RenderPostExtraction(dimCat, dimS, frameC).HasValue(), "dim star threshold=0.1 intensity=1");
        (void)customTargets.Scene.ReadColor(rig.Context.Get(), dimAtThresh);
        dimS.BloomThreshold = 0.0F;
        customTargets.Clear(rig.Context.Get(), 0.0F);
        Expect(r.RenderPostExtraction(dimCat, dimS, frameC).HasValue(), "dim star threshold=0 intensity=1");
        (void)customTargets.Scene.ReadColor(rig.Context.Get(), dimAtZero);
        const double dimBloomRejected = TotalBloomDelta(dimAtThresh, dimZero);
        const double dimBloomPresent = TotalBloomDelta(dimAtZero, dimZero);
        std::printf("CLASSIC_DIM_REJECT bloomAtThresh0.1=%.6f bloomAtThresh0=%.6f\n",
            dimBloomRejected, dimBloomPresent);
        Expect(dimBloomPresent > 0.05, "dim star produces bloom below threshold=0");
        Expect(dimBloomRejected < dimBloomPresent * 0.05, "dim star bloom rejected above threshold=0.1");

        // Extinction and dimming apply 1/(1+s) multipliers to composite sum.
        classic.BloomThreshold = 0.02F;
        classic.BloomIntensity = 0.5F;
        classic.Extinction = 0.0F;
        classic.Dimming = 0.0F;
        customTargets.Clear(rig.Context.Get(), 0.0F);
        Expect(r.RenderPostExtraction(catalog, classic, frameC).HasValue(), "classic no factors render");
        std::vector<Pixel3> baseFactors, scaledFactors;
        (void)customTargets.Scene.ReadColor(rig.Context.Get(), baseFactors);
        classic.Extinction = 1.0F;
        classic.Dimming = 0.5F;
        customTargets.Clear(rig.Context.Get(), 0.0F);
        Expect(r.RenderPostExtraction(catalog, classic, frameC).HasValue(), "classic factors render");
        (void)customTargets.Scene.ReadColor(rig.Context.Get(), scaledFactors);
        const float expectedFactor = (1.0F / (1.0F + 1.0F)) * (1.0F / (1.0F + 0.5F));
        const float ratio = static_cast<float>(SumScene(scaledFactors) / std::max(SumScene(baseFactors), 1e-6));
        std::printf("CLASSIC_FACTORS expectedRatio=%.5f measuredRatio=%.5f\n", static_cast<double>(expectedFactor), static_cast<double>(ratio));
        Expect(std::abs(ratio - expectedFactor) < 0.02F, "Classic extinction/dimming factor matches pinned 1/(1+s) formula");

        // Additive background preservation on scene.
        customTargets.Clear(rig.Context.Get(), 0.0625F);
        classic.Extinction = 0.0F; classic.Dimming = 0.0F;
        Expect(r.RenderPostExtraction(catalog, classic, frameC).HasValue(), "classic over background render");
        std::vector<Pixel3> bgPixels;
        (void)customTargets.Scene.ReadColor(rig.Context.Get(), bgPixels);
        Expect(std::abs(bgPixels[0].R - 0.0625F) < 0.001F && std::abs(bgPixels[W * H - 1].R - 0.0625F) < 0.001F,
            "Classic composite does not clear borrowed scene and preserves background");

        r.Shutdown();
    }

    void TestSoftOutputThresholdAndFactors(Rig& rig)
    {
        ++g_cases;
        constexpr UINT W = 96, H = 96;
        RenderTargets customTargets, gameTargets;
        Expect(customTargets.Init(rig.Device.Get(), W, H) && gameTargets.Init(rig.Device.Get(), W, H), "soft targets init");
        D3D11StarRenderer r;
        Expect(r.Initialize(rig.Device.Get(), rig.Context.Get(), FullBytecode()).HasValue(), "soft renderer init");

        const Catalog catalog = MakeCatalog({MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 1.8F, Color3{0.9F, 1.0F, 0.8F})});
        EngineFrame frame = MakeFrame(W, H, customTargets);

        RenderSettings soft = MakeSettings(BloomMode::Custom, CustomBloomPipeline::SoftHdr);
        soft.BloomIntensity = 0.0F;
        soft.BloomThreshold = 0.02F;
        customTargets.Clear(rig.Context.Get(), 0.0F);
        Expect(r.RenderPostExtraction(catalog, soft, frame).HasValue(), "Soft intensity=0 render");
        std::vector<Pixel3> s0, s05, c0, sThreshHigh, sThreshLow;
        (void)customTargets.Scene.ReadColor(rig.Context.Get(), s0);

        RenderSettings classicZero = soft;
        classicZero.BloomPipeline = CustomBloomPipeline::Classic;
        customTargets.Clear(rig.Context.Get(), 0.0F);
        Expect(r.RenderPostExtraction(catalog, classicZero, frame).HasValue(), "Classic intensity=0 comparison render");
        (void)customTargets.Scene.ReadColor(rig.Context.Get(), c0);

        soft.BloomIntensity = 0.5F;
        customTargets.Clear(rig.Context.Get(), 0.0F);
        Expect(r.RenderPostExtraction(catalog, soft, frame).HasValue(), "Soft intensity=0.5 render");
        (void)customTargets.Scene.ReadColor(rig.Context.Get(), s05);

        soft.BloomThreshold = 0.1F;
        customTargets.Clear(rig.Context.Get(), 0.0F);
        Expect(r.RenderPostExtraction(catalog, soft, frame).HasValue(), "Soft threshold 0.1 render");
        (void)customTargets.Scene.ReadColor(rig.Context.Get(), sThreshHigh);

        soft.BloomThreshold = 0.0F;
        customTargets.Clear(rig.Context.Get(), 0.0F);
        Expect(r.RenderPostExtraction(catalog, soft, frame).HasValue(), "Soft threshold 0.0 render");
        (void)customTargets.Scene.ReadColor(rig.Context.Get(), sThreshLow);

        const float softBloomLowThresh = static_cast<float>(TotalBloomDelta(sThreshLow, s0));
        const float softBloomHighThresh = static_cast<float>(TotalBloomDelta(sThreshHigh, s0));
        std::printf("SOFT sums zero=%.3f half=%.3f bloomLowThresh=%.4f bloomHighThresh=%.4f\n",
            static_cast<double>(SumScene(s0)), static_cast<double>(SumScene(s05)),
            static_cast<double>(softBloomLowThresh), static_cast<double>(softBloomHighThresh));
        Expect(SameFloatArrays(s0, c0, 0.01F), "Soft zero intensity output equals Classic zero intensity HDR composite");
        Expect(SumScene(s05) > SumScene(s0) + 0.5, "Soft positive intensity runs prefilter/blur and adds bloom energy");
        Expect(softBloomLowThresh > 0.1F && softBloomHighThresh < softBloomLowThresh, "higher Soft threshold reduces bloom contribution");

        // Linear (non-sRGB, non-ACES) verification: 0.02 HDR background stays near 0.02 (sRGB would map ~0.15, ACES would alter curve).
        RenderSettings lin = soft;
        lin.BloomIntensity = 0.0F;
        lin.Extinction = 0.0F;
        lin.Dimming = 0.0F;
        customTargets.Clear(rig.Context.Get(), 0.02F);
        // Composite adds hdr on top of background 0.02 -> outside splat hdr=0 so pixel stays 0.02. Use Off-like background check via far pixel and also check a star center linear ratio with exposure.
        Expect(r.RenderPostExtraction(catalog, lin, frame).HasValue(), "linear mode check render");
        (void)customTargets.Scene.ReadColor(rig.Context.Get(), sThreshLow);
        Expect(std::abs(sThreshLow[0].R - 0.02F) < 0.002F, "no sRGB/tonemap transform on composite background additive output");

        // Extinction/dimming factors on Soft composite.
        soft.BloomThreshold = 0.02F;
        soft.BloomIntensity = 0.5F;
        soft.Extinction = 0.0F; soft.Dimming = 0.0F;
        customTargets.Clear(rig.Context.Get(), 0.0F);
        Expect(r.RenderPostExtraction(catalog, soft, frame).HasValue(), "soft factors base render");
        std::vector<Pixel3> sb0, sb1;
        (void)customTargets.Scene.ReadColor(rig.Context.Get(), sb0);
        soft.Extinction = 1.5F; soft.Dimming = 1.0F;
        customTargets.Clear(rig.Context.Get(), 0.0F);
        Expect(r.RenderPostExtraction(catalog, soft, frame).HasValue(), "soft factors applied render");
        (void)customTargets.Scene.ReadColor(rig.Context.Get(), sb1);
        const float expectedRatio = (1.0F / (1.0F + 1.5F)) * (1.0F / (1.0F + 1.0F));
        const float ratio = static_cast<float>(SumScene(sb1) / std::max(SumScene(sb0), 1e-6));
        std::printf("SOFT_FACTORS expectedRatio=%.5f measuredRatio=%.5f\n", static_cast<double>(expectedRatio), static_cast<double>(ratio));
        Expect(std::abs(ratio - expectedRatio) < 0.025F, "Soft extinction/dimming factor matches pinned formula");

        r.Shutdown();
    }
}

namespace
{
    std::array<float, 2> CentroidPx(const std::vector<Pixel3>& pixels, UINT w, UINT h)
    {
        double sw = 0.0, sx = 0.0, sy = 0.0;
        for (UINT y = 0; y < h; ++y)
        {
            for (UINT x = 0; x < w; ++x)
            {
                const float r = pixels[static_cast<std::size_t>(y) * w + x].R;
                if (r <= 0.0F) continue;
                sw += r;
                sx += static_cast<double>(r) * (static_cast<double>(x) + 0.5);
                sy += static_cast<double>(r) * (static_cast<double>(y) + 0.5);
            }
        }
        if (sw <= 0.0) return {-1.0F, -1.0F};
        return {static_cast<float>(sx / sw), static_cast<float>(sy / sw)};
    }

    void TestOffDirectAndTargetLifecycle(Rig& rig)
    {
        ++g_cases;
        constexpr UINT W = 80, H = 64;
        RenderTargets targets;
        Expect(targets.Init(rig.Device.Get(), W, H), "off targets init");
        D3D11StarRenderer r;
        Expect(r.Initialize(rig.Device.Get(), rig.Context.Get(), FullBytecode()).HasValue(), "off renderer init");

        const Catalog catalog = MakeCatalog({MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 1.5F, Color3{1.0F, 0.9F, 0.8F})});
        EngineFrame frame = MakeFrame(W, H, targets);

        RenderSettings customSoft = MakeSettings(BloomMode::Custom, CustomBloomPipeline::SoftHdr);
        targets.Clear(rig.Context.Get());
        Expect(r.RenderPostExtraction(catalog, customSoft, frame).HasValue(), "Custom Soft before Off allocates targets");
        const bool allocatedCustom = r.GetBloomPipeline().HasPrivateTargets();
        const std::uint32_t aw = r.GetBloomPipeline().AllocatedWidth(), ah = r.GetBloomPipeline().AllocatedHeight();
        ID3D11RenderTargetView* const hdrBeforeToggle = r.GetBloomPipeline().GetStarHdrRtv();
        Expect(allocatedCustom && aw == W && ah == H, "Custom allocated full-res star HDR and half-res targets");

        RenderSettings customClassic = MakeSettings(BloomMode::Custom, CustomBloomPipeline::Classic);
        targets.Clear(rig.Context.Get());
        Expect(r.RenderPostExtraction(catalog, customClassic, frame).HasValue(), "Custom Classic after Soft render");
        Expect(r.GetBloomPipeline().GetStarHdrRtv() == hdrBeforeToggle, "Classic<->Soft toggle does not reallocate private targets");

        RenderSettings off = MakeSettings(BloomMode::Off);
        EngineFrame frameMoving = MakeFrame(W, H, targets);
        frameMoving.PreviousViewProjection = MakeViewProj(1.1F, static_cast<float>(W) / static_cast<float>(H), -0.15F, 0.0F);
        const EngineFrame& frameForOff = frameMoving;
        targets.Clear(rig.Context.Get(), 0.125F, 1.0F, 0.02F, -0.01F);
        std::vector<std::byte> depthBefore, depthAfter;
        (void)targets.Depth.ReadDepthBytes(rig.Context.Get(), depthBefore);
        const auto offRes = r.RenderPostExtraction(catalog, off, frameForOff);
        (void)targets.Depth.ReadDepthBytes(rig.Context.Get(), depthAfter);
        std::vector<Pixel3> scene;
        std::vector<std::array<float, 2>> motion;
        (void)targets.Scene.ReadColor(rig.Context.Get(), scene);
        (void)targets.Motion.ReadMotion(rig.Context.Get(), motion);
        std::printf("OFF_DIRECT privateAfterOff=%d allocW=%u bgCorner=%.5f sumScene=%.3f maxMotionDiff=%.4f depthSame=%d\n",
            r.GetBloomPipeline().HasPrivateTargets() ? 1 : 0, r.GetBloomPipeline().AllocatedWidth(),
            static_cast<double>(scene[0].R), SumScene(scene), static_cast<double>(motion[0][0] - 0.02F),
            depthBefore == depthAfter ? 1 : 0);
        Expect(offRes.HasValue(), "Off RenderPostExtraction succeeds");
        Expect(!r.GetBloomPipeline().HasPrivateTargets() && r.GetBloomPipeline().AllocatedWidth() == 0,
            "Off releases private targets and uses zero private targets");
        Expect(std::abs(scene[0].R - 0.125F) < 0.001F && std::abs(scene[W * H - 1].R - 0.125F) < 0.001F,
            "Off additive draw preserves non-zero background without clearing");
        bool motionChanged = false;
        for (const auto& m : motion) if (std::abs(m[0] - 0.02F) > 0.001F || std::abs(m[1] + 0.01F) > 0.001F) motionChanged = true;
        Expect(motionChanged, "Off direct catalog draw writes motion once into borrowed motion RTV");
        Expect(depthBefore == depthAfter, "Off never modifies borrowed depth");

        // Downsample-contaminated viewport and Targets.Width metadata ignored in favor of scene GetDesc.
        EngineFrame poisonedFrame = frame;
        poisonedFrame.Viewport = {5.0F, 5.0F, std::numeric_limits<float>::quiet_NaN(), 7.0F, -1.0F, 99.0F};
        poisonedFrame.Targets.Width = 11;
        poisonedFrame.Targets.Height = 9;
        targets.Clear(rig.Context.Get());
        Expect(r.RenderPostExtraction(catalog, off, poisonedFrame).HasValue(), "Off succeeds with downsample-like poisoned viewport fields");
        (void)targets.Scene.ReadColor(rig.Context.Get(), scene);
        const auto c = CentroidPx(scene, W, H);
        std::printf("OFF_VIEWPORT_INDEPENDENT center=(%.3f,%.3f) expected=(%.2f,%.2f)\n",
            static_cast<double>(c[0]), static_cast<double>(c[1]), static_cast<double>(W * 0.5F), static_cast<double>(H * 0.5F));
        Expect(std::abs(c[0] - W * 0.5F) < 1.0F && std::abs(c[1] - H * 0.5F) < 1.0F,
            "Off renders at full-res scene dimensions ignoring poisoned viewport");

        // Explicit EnsurePrivateTargets no-op vs resize.
        r.GetBloomPipeline().EnsurePrivateTargets(128, 96);
        ID3D11RenderTargetView* const p128 = r.GetBloomPipeline().GetStarHdrRtv();
        Expect(r.GetBloomPipeline().EnsurePrivateTargets(128, 96).HasValue()
            && r.GetBloomPipeline().GetStarHdrRtv() == p128, "EnsurePrivateTargets same dims no-op");
        Expect(r.GetBloomPipeline().EnsurePrivateTargets(100, 60).HasValue()
            && r.GetBloomPipeline().GetStarHdrRtv() != p128
            && r.GetBloomPipeline().AllocatedWidth() == 100 && r.GetBloomPipeline().AllocatedHeight() == 60,
            "EnsurePrivateTargets changed dims reallocates");

        constexpr UINT OW = 65, OH = 49;
        RenderTargets oddTargets;
        Expect(oddTargets.Init(rig.Device.Get(), OW, OH), "odd targets init");
        EngineFrame oddFrame = MakeFrame(OW, OH, oddTargets);
        targets.Clear(rig.Context.Get());
        customSoft.BloomPipeline = CustomBloomPipeline::SoftHdr;
        oddTargets.Clear(rig.Context.Get());
        Expect(r.RenderPostExtraction(catalog, customSoft, oddFrame).HasValue()
            && r.GetBloomPipeline().AllocatedWidth() == OW && r.GetBloomPipeline().AllocatedHeight() == OH,
            "odd-dimension Custom Soft renders and sizes private full-res target");
        oddTargets.Clear(rig.Context.Get());
        Expect(r.RenderPostExtraction(catalog, off, oddFrame).HasValue()
            && !r.GetBloomPipeline().HasPrivateTargets(), "Off after odd Custom releases private targets");

        r.Shutdown();
    }

    void TestMotionOnceAndNoBloomMotionOrDepth(Rig& rig)
    {
        ++g_cases;
        constexpr UINT W = 80, H = 80;
        RenderTargets offTargets, cClassic, cSoft, cZero;
        Expect(offTargets.Init(rig.Device.Get(), W, H) && cClassic.Init(rig.Device.Get(), W, H)
            && cSoft.Init(rig.Device.Get(), W, H) && cZero.Init(rig.Device.Get(), W, H), "motion-once targets init");
        D3D11StarRenderer r;
        Expect(r.Initialize(rig.Device.Get(), rig.Context.Get(), FullBytecode()).HasValue(), "motion-once renderer init");

        const Catalog catalog = MakeCatalog({MakeStar(1, MakeUnit(0.14F, 0.05F, 1.0F), 1.5F, Color3{1.0F, 0.9F, 0.8F})});
        const EngineFrame frameOff = MakeFrame(W, H, offTargets, 0.0F);
        EngineFrame frameBase = MakeFrame(W, H, offTargets, 0.0F);
        frameBase.PreviousViewProjection = MakeViewProj(1.1F, 1.0F, -0.16F, -0.04F);

        auto makeWithPrev = [&](RenderTargets& t) {
            EngineFrame f = MakeFrame(W, H, t, 0.0F);
            f.PreviousViewProjection = frameBase.PreviousViewProjection;
            return f;
        };

        RenderSettings off = MakeSettings(BloomMode::Off);
        offTargets.Clear(rig.Context.Get(), 0.0F, 1.0F, 0.05F, -0.02F);
        std::vector<std::array<float, 2>> refMotion;
        Expect(r.RenderPostExtraction(catalog, off, makeWithPrev(offTargets)).HasValue(), "Off reference motion render");
        (void)offTargets.Motion.ReadMotion(rig.Context.Get(), refMotion);
        float refMaxMotion = 0.0F;
        for (const auto& m : refMotion) refMaxMotion = std::max(refMaxMotion, std::max(std::abs(m[0] - 0.05F), std::abs(m[1] + 0.02F)));

        RenderSettings c1 = MakeSettings(BloomMode::Custom, CustomBloomPipeline::Classic);
        c1.BloomIntensity = 1.0F;
        RenderSettings c2 = MakeSettings(BloomMode::Custom, CustomBloomPipeline::SoftHdr);
        c2.BloomIntensity = 1.0F;
        RenderSettings c3 = c2;
        c3.BloomIntensity = 0.0F;

        struct Item { const char* name; RenderSettings s; RenderTargets* t; } cases[3] = {
            {"custom_classic", c1, &cClassic}, {"custom_soft", c2, &cSoft}, {"custom_soft_zero", c3, &cZero}};
        for (auto& item : cases)
        {
            item.t->Clear(rig.Context.Get(), 0.0F, 1.0F, 0.05F, -0.02F);
            std::vector<std::byte> depthBefore, depthAfter;
            (void)item.t->Depth.ReadDepthBytes(rig.Context.Get(), depthBefore);
            const auto rr = r.RenderPostExtraction(catalog, item.s, makeWithPrev(*item.t));
            (void)item.t->Depth.ReadDepthBytes(rig.Context.Get(), depthAfter);
            std::vector<std::array<float, 2>> m;
            (void)item.t->Motion.ReadMotion(rig.Context.Get(), m);
            float maxDiff = 0.0F;
            for (std::size_t i = 0; i < m.size(); ++i)
            {
                maxDiff = std::max(maxDiff, std::max(std::abs(m[i][0] - refMotion[i][0]), std::abs(m[i][1] - refMotion[i][1])));
            }
            std::printf("MOTION_ONCE %s maxDiffVsOff=%.5f refMaxMotion=%.4f depthSame=%d\n",
                item.name, static_cast<double>(maxDiff), static_cast<double>(refMaxMotion), depthBefore == depthAfter ? 1 : 0);
            Expect(rr.HasValue(), "Custom motion case render success");
            Expect(refMaxMotion > 0.05F && maxDiff < 0.003F, "motion comes only from catalog draw, never bloom passes, matching alpha-weighted draw");
            Expect(depthBefore == depthAfter, "Custom catalog/bloom passes never modify depth bytes");
        }

        // Skyline depth test: depth 0.5 occludes catalog splat in private HDR so no star and no bloom appear.
        for (auto& item : cases)
        {
            item.t->Clear(rig.Context.Get(), 0.0F, 0.5F, 0.0F, 0.0F);
            std::vector<std::byte> depthBefore, depthAfter;
            (void)item.t->Depth.ReadDepthBytes(rig.Context.Get(), depthBefore);
            const auto rr = r.RenderPostExtraction(catalog, item.s, makeWithPrev(*item.t));
            (void)item.t->Depth.ReadDepthBytes(rig.Context.Get(), depthAfter);
            std::vector<Pixel3> sc;
            (void)item.t->Scene.ReadColor(rig.Context.Get(), sc);
            std::printf("CUSTOM_OCCLUSION %s sumScene=%.6f depthSame=%d\n", item.name, SumScene(sc), depthBefore == depthAfter ? 1 : 0);
            Expect(rr.HasValue() && SumScene(sc) < 1e-3 && depthBefore == depthAfter,
                "Custom skyline depth 0.5 occludes private HDR splat and bloom with depth unchanged");
        }
        r.Shutdown();
    }

    void TestStateRestorationAndPrivateViewIsolation(Rig& rig)
    {
        ++g_cases;
        constexpr UINT W = 64, H = 64;
        RenderTargets frameTargets, otherTargets;
        Expect(frameTargets.Init(rig.Device.Get(), W, H) && otherTargets.Init(rig.Device.Get(), W, H), "state targets init");

        ComPtr<ID3D11Texture2D> srvTex0, srvTex1;
        D3D11_TEXTURE2D_DESC srvTexDesc{};
        srvTexDesc.Width = 16; srvTexDesc.Height = 16; srvTexDesc.MipLevels = 1; srvTexDesc.ArraySize = 1;
        srvTexDesc.Format = DXGI_FORMAT_R11G11B10_FLOAT; srvTexDesc.SampleDesc.Count = 1;
        srvTexDesc.Usage = D3D11_USAGE_DEFAULT; srvTexDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        Expect(SUCCEEDED(rig.Device->CreateTexture2D(&srvTexDesc, nullptr, srvTex0.GetAddressOf()))
            && SUCCEEDED(rig.Device->CreateTexture2D(&srvTexDesc, nullptr, srvTex1.GetAddressOf())), "prior SRV source textures created");
        ComPtr<ID3D11ShaderResourceView> otherSrv0, otherSrv1;
        Expect(SUCCEEDED(rig.Device->CreateShaderResourceView(srvTex0.Get(), nullptr, otherSrv0.GetAddressOf()))
            && SUCCEEDED(rig.Device->CreateShaderResourceView(srvTex1.Get(), nullptr, otherSrv1.GetAddressOf())),
            "other SRVs created for prior binding test");

        const char* vsCode = "float4 main(float3 p : POSITION) : SV_Position { return float4(p, 1.0); }";
        const char* psCode = "float4 main() : SV_Target { return float4(0.25, 0.5, 0.75, 1.0); }";
        ComPtr<ID3DBlob> vsBlob, psBlob;
        Expect(SUCCEEDED(D3DCompile(vsCode, std::strlen(vsCode), nullptr, nullptr, nullptr, "main", "vs_5_0", 0, 0, vsBlob.GetAddressOf(), nullptr)), "compile prior VS");
        Expect(SUCCEEDED(D3DCompile(psCode, std::strlen(psCode), nullptr, nullptr, nullptr, "main", "ps_5_0", 0, 0, psBlob.GetAddressOf(), nullptr)), "compile prior PS");
        ComPtr<ID3D11VertexShader> vsPrior;
        ComPtr<ID3D11PixelShader> psPrior;
        Expect(SUCCEEDED(rig.Device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, vsPrior.GetAddressOf())), "create prior VS");
        Expect(SUCCEEDED(rig.Device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, psPrior.GetAddressOf())), "create prior PS");

        D3D11_INPUT_ELEMENT_DESC elem{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 };
        ComPtr<ID3D11InputLayout> layout;
        Expect(SUCCEEDED(rig.Device->CreateInputLayout(&elem, 1, vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), layout.GetAddressOf())), "create prior layout");

        D3D11_BUFFER_DESC bdesc{};
        bdesc.ByteWidth = 128; bdesc.Usage = D3D11_USAGE_DEFAULT; bdesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        ComPtr<ID3D11Buffer> vbPrior;
        Expect(SUCCEEDED(rig.Device->CreateBuffer(&bdesc, nullptr, vbPrior.GetAddressOf())), "create prior VB");
        bdesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        ComPtr<ID3D11Buffer> cbPrior;
        Expect(SUCCEEDED(rig.Device->CreateBuffer(&bdesc, nullptr, cbPrior.GetAddressOf())), "create prior CB");

        D3D11_BLEND_DESC blendD{};
        for (auto& rt : blendD.RenderTarget)
        {
            rt.BlendEnable = TRUE;
            rt.SrcBlend = D3D11_BLEND_SRC_ALPHA;
            rt.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
            rt.BlendOp = D3D11_BLEND_OP_ADD;
            rt.SrcBlendAlpha = D3D11_BLEND_ONE;
            rt.DestBlendAlpha = D3D11_BLEND_ZERO;
            rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;
            rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        }
        ComPtr<ID3D11BlendState> blendPrior;
        Expect(SUCCEEDED(rig.Device->CreateBlendState(&blendD, blendPrior.GetAddressOf())), "create prior blend");

        D3D11_DEPTH_STENCIL_DESC depthD{};
        depthD.DepthEnable = TRUE; depthD.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL; depthD.DepthFunc = D3D11_COMPARISON_GREATER;
        ComPtr<ID3D11DepthStencilState> dsPrior;
        Expect(SUCCEEDED(rig.Device->CreateDepthStencilState(&depthD, dsPrior.GetAddressOf())), "create prior depth state");

        D3D11_RASTERIZER_DESC rastD{};
        rastD.FillMode = D3D11_FILL_SOLID; rastD.CullMode = D3D11_CULL_FRONT; rastD.ScissorEnable = TRUE;
        ComPtr<ID3D11RasterizerState> rsPrior;
        Expect(SUCCEEDED(rig.Device->CreateRasterizerState(&rastD, rsPrior.GetAddressOf())), "create prior rasterizer");

        ComPtr<ID3D11SamplerState> sampPrior;
        D3D11_SAMPLER_DESC sampD{};
        sampD.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT; sampD.AddressU = sampD.AddressV = sampD.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
        sampD.ComparisonFunc = D3D11_COMPARISON_ALWAYS; sampD.MaxLOD = 5.0F;
        Expect(SUCCEEDED(rig.Device->CreateSamplerState(&sampD, sampPrior.GetAddressOf())), "create prior sampler");

        auto* ctx = rig.Context.Get();
        const UINT stride = 12, offset = 4;
        ctx->IASetInputLayout(layout.Get());
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
        ctx->IASetVertexBuffers(0, 1, vbPrior.GetAddressOf(), &stride, &offset);
        ctx->VSSetShader(vsPrior.Get(), nullptr, 0);
        ctx->PSSetShader(psPrior.Get(), nullptr, 0);
        ctx->VSSetConstantBuffers(0, 1, cbPrior.GetAddressOf());
        ctx->PSSetConstantBuffers(2, 1, cbPrior.GetAddressOf());
        ID3D11ShaderResourceView* priorSrvs[2] = {otherSrv0.Get(), otherSrv1.Get()};
        ctx->PSSetShaderResources(0, 2, priorSrvs);
        ctx->PSSetSamplers(0, 1, sampPrior.GetAddressOf());
        const float priorFactor[4] = {0.3F, 0.4F, 0.5F, 0.6F};
        ctx->OMSetBlendState(blendPrior.Get(), priorFactor, 0xABCDEF01u);
        ctx->OMSetDepthStencilState(dsPrior.Get(), 17);
        ctx->RSSetState(rsPrior.Get());
        D3D11_VIEWPORT vp0{3.0F, 4.0F, 22.0F, 23.0F, 0.1F, 0.7F}, vp1{1.0F, 1.0F, 8.0F, 8.0F, 0.2F, 0.8F};
        D3D11_VIEWPORT vps[2] = {vp0, vp1};
        ctx->RSSetViewports(2, vps);
        D3D11_RECT rc0{1, 2, 10, 11}, rc1{3, 4, 12, 13};
        D3D11_RECT rcs[2] = {rc0, rc1};
        ctx->RSSetScissorRects(2, rcs);
        ID3D11RenderTargetView* otherRtvs[2] = {otherTargets.Scene.Rtv.Get(), otherTargets.Motion.Rtv.Get()};
        ctx->OMSetRenderTargets(2, otherRtvs, otherTargets.Depth.Dsv.Get());

        const ULONG devRefBase = RefCount(rig.Device.Get());
        const ULONG fRtv0RefBase = RefCount(frameTargets.Scene.Rtv.Get());
        const ULONG fRtv1RefBase = RefCount(frameTargets.Motion.Rtv.Get());
        const ULONG fDsvRefBase = RefCount(frameTargets.Depth.Dsv.Get());
        const ULONG oRtvRefBase = RefCount(otherTargets.Scene.Rtv.Get()) + RefCount(otherTargets.Motion.Rtv.Get());
        const ULONG srvRefBase = RefCount(otherSrv0.Get()) + RefCount(otherSrv1.Get());

        bool allCompareOk = true;
        bool allTargetsPrior = true;
        bool allSrvsPrior = true;
        {
            D3D11StateSnapshot before;
            Expect(before.Capture(ctx) == D3D11StateStatus::Success, "state baseline captured");

            D3D11StarRenderer r;
            Expect(r.Initialize(rig.Device.Get(), ctx, FullBytecode()).HasValue(), "state test renderer init");
            const Catalog catalog = MakeCatalog({MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 1.5F, Color3{1.0F, 1.0F, 1.0F})});
            EngineFrame frame = MakeFrame(W, H, frameTargets);

            std::vector<RenderSettings> settingsList{
                MakeSettings(BloomMode::Custom, CustomBloomPipeline::Classic),
                MakeSettings(BloomMode::Custom, CustomBloomPipeline::SoftHdr),
                MakeSettings(BloomMode::Custom, CustomBloomPipeline::SoftHdr),
                MakeSettings(BloomMode::Off),
                MakeSettings(BloomMode::Off)};
            settingsList[2].BloomIntensity = 0.0F;

            for (std::size_t i = 0; i < settingsList.size(); ++i)
            {
                frameTargets.Clear(ctx);
                const bool ok = r.RenderPostExtraction(catalog, settingsList[i], frame).HasValue();
                allCompareOk = allCompareOk && ok && before.Compare(ctx);

                std::array<ID3D11RenderTargetView*, 8> rtvs{};
                ID3D11DepthStencilView* dsv = nullptr;
                ctx->OMGetRenderTargets(8, rtvs.data(), &dsv);
                allTargetsPrior = allTargetsPrior && rtvs[0] == otherTargets.Scene.Rtv.Get()
                    && rtvs[1] == otherTargets.Motion.Rtv.Get() && dsv == otherTargets.Depth.Dsv.Get();
                for (auto*& v : rtvs) if (v) v->Release();
                if (dsv) dsv->Release();

                ID3D11ShaderResourceView* srvs[2] = {nullptr, nullptr};
                ctx->PSGetShaderResources(0, 2, srvs);
                allSrvsPrior = allSrvsPrior && srvs[0] == otherSrv0.Get() && srvs[1] == otherSrv1.Get();
                if (srvs[0]) srvs[0]->Release();
                if (srvs[1]) srvs[1]->Release();
            }

            // Also verify failure path inside same baseline: invalid settings returns Failure and restores state.
            RenderSettings bad = MakeSettings(BloomMode::Custom);
            bad.BloomIntensity = 99.0F;
            allCompareOk = allCompareOk && r.RenderPostExtraction(catalog, bad, frame).HasError() && before.Compare(ctx);
            r.Shutdown();
            allCompareOk = allCompareOk && before.Compare(ctx);
        }

        std::printf("STATE_ISOLATION compareOk=%d priorTargets=%d priorSrvs=%d\n",
            allCompareOk ? 1 : 0, allTargetsPrior ? 1 : 0, allSrvsPrior ? 1 : 0);
        Expect(allCompareOk, "C15 state fully restored on all Custom/Off success and failure exits");
        Expect(allTargetsPrior, "no private RTVs/DSV leaked onto context; original engine targets rebound");
        Expect(allSrvsPrior, "original PS SRVs restored (no private HDR/bloom SRV leaks)");
        Expect(RefCount(frameTargets.Scene.Rtv.Get()) == fRtv0RefBase && RefCount(frameTargets.Motion.Rtv.Get()) == fRtv1RefBase
            && RefCount(frameTargets.Depth.Dsv.Get()) == fDsvRefBase, "borrowed view refcounts exactly neutral");
        Expect(RefCount(otherTargets.Scene.Rtv.Get()) + RefCount(otherTargets.Motion.Rtv.Get()) == oRtvRefBase, "prior RTV refcounts neutral");
        Expect(RefCount(otherSrv0.Get()) + RefCount(otherSrv1.Get()) == srvRefBase, "prior PS SRV refcounts neutral");

        ctx->OMSetRenderTargets(0, nullptr, nullptr);
        ctx->IASetInputLayout(nullptr);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED);
        ID3D11Buffer* nullVb = nullptr;
        ctx->IASetVertexBuffers(0, 1, &nullVb, &stride, &offset);
        ctx->VSSetShader(nullptr, nullptr, 0);
        ctx->PSSetShader(nullptr, nullptr, 0);
        ID3D11Buffer* nullCb = nullptr;
        ctx->VSSetConstantBuffers(0, 1, &nullCb);
        ctx->PSSetConstantBuffers(2, 1, &nullCb);
        ID3D11ShaderResourceView* nullSrvs[2] = {nullptr, nullptr};
        ctx->PSSetShaderResources(0, 2, nullSrvs);
        ID3D11SamplerState* nullSamp = nullptr;
        ctx->PSSetSamplers(0, 1, &nullSamp);
        ctx->OMSetBlendState(nullptr, priorFactor, 0xFFFFFFFFU);
        ctx->OMSetDepthStencilState(nullptr, 0);
        ctx->RSSetState(nullptr);
        ctx->RSSetViewports(0, nullptr);
        ctx->RSSetScissorRects(0, nullptr);
        Expect(RefCount(rig.Device.Get()) == devRefBase, "device refcount back to baseline after state test");
    }

    void TestNonNullStageFallback(Rig& rig)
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

        ComPtr<ID3DBlob> gb, hb, db;
        Expect(SUCCEEDED(D3DCompile(gsSrc, std::strlen(gsSrc), nullptr, nullptr, nullptr, "main", "gs_5_0", 0, 0, gb.GetAddressOf(), nullptr)), "compile GS");
        Expect(SUCCEEDED(D3DCompile(hsSrc, std::strlen(hsSrc), nullptr, nullptr, nullptr, "main", "hs_5_0", 0, 0, hb.GetAddressOf(), nullptr)), "compile HS");
        Expect(SUCCEEDED(D3DCompile(dsSrc, std::strlen(dsSrc), nullptr, nullptr, nullptr, "main", "ds_5_0", 0, 0, db.GetAddressOf(), nullptr)), "compile DS");
        if (!gb || !hb || !db) return;

        ComPtr<ID3D11GeometryShader> gs;
        ComPtr<ID3D11HullShader> hs;
        ComPtr<ID3D11DomainShader> ds;
        Expect(SUCCEEDED(rig.Device->CreateGeometryShader(gb->GetBufferPointer(), gb->GetBufferSize(), nullptr, gs.GetAddressOf())), "create GS");
        Expect(SUCCEEDED(rig.Device->CreateHullShader(hb->GetBufferPointer(), hb->GetBufferSize(), nullptr, hs.GetAddressOf())), "create HS");
        Expect(SUCCEEDED(rig.Device->CreateDomainShader(db->GetBufferPointer(), db->GetBufferSize(), nullptr, ds.GetAddressOf())), "create DS");

        constexpr UINT W = 64, H = 64;
        RenderTargets targets;
        Expect(targets.Init(rig.Device.Get(), W, H), "stage fallback targets init");
        D3D11StarRenderer r;
        Expect(r.Initialize(rig.Device.Get(), rig.Context.Get(), FullBytecode()).HasValue(), "stage fallback renderer init");
        const Catalog catalog = MakeCatalog({MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 1.0F, Color3{1.0F, 1.0F, 1.0F})});
        EngineFrame frame = MakeFrame(W, H, targets);
        auto* ctx = rig.Context.Get();

        for (int stage = 0; stage < 4; ++stage)
        {
            const bool bg = stage == 0 || stage == 3, bh = stage == 1 || stage == 3, bd = stage == 2 || stage == 3;
            ctx->GSSetShader(bg ? gs.Get() : nullptr, nullptr, 0);
            ctx->HSSetShader(bh ? hs.Get() : nullptr, nullptr, 0);
            ctx->DSSetShader(bd ? ds.Get() : nullptr, nullptr, 0);
            const ULONG gsRef = RefCount(gs.Get()), hsRef = RefCount(hs.Get()), dsRef = RefCount(ds.Get());
            const ULONG devRef = RefCount(rig.Device.Get());

            bool bothFailedAndRestored = true;
            bool exactPixelsUnchanged = true;
            {
                D3D11StateSnapshot before;
                (void)before.Capture(ctx);
                for (BloomMode mode : {BloomMode::Custom, BloomMode::Off})
                {
                    targets.Clear(ctx, 0.25F, 1.0F, 0.1F, -0.1F);
                    std::vector<Pixel3> s0, s1;
                    std::vector<std::array<float, 2>> m0, m1;
                    std::vector<std::byte> d0, d1;
                    Expect(targets.SnapshotAll(ctx, s0, m0, d0), "pre-stage fallback snapshot");
                    const auto rr = r.RenderPostExtraction(catalog, MakeSettings(mode, CustomBloomPipeline::SoftHdr), frame);
                    Expect(targets.SnapshotAll(ctx, s1, m1, d1), "post-stage fallback snapshot");
                    bothFailedAndRestored = bothFailedAndRestored && rr.HasError() && before.Compare(ctx);
                    exactPixelsUnchanged = exactPixelsUnchanged && PixelVectorsExact(s0, s1) && MotionVectorsExact(m0, m1) && d0 == d1;
                }
            }
            ID3D11GeometryShader* curGs = nullptr;
            UINT instCount = 0;
            ctx->GSGetShader(&curGs, nullptr, &instCount);
            const bool gsStillBound = (curGs == (bg ? gs.Get() : nullptr));
            if (curGs) curGs->Release();
            std::printf("POST_STAGE_FALLBACK stage=%d ok=%d pixelsUnchanged=%d gsStillBound=%d\n",
                stage, bothFailedAndRestored ? 1 : 0, exactPixelsUnchanged ? 1 : 0, gsStillBound ? 1 : 0);
            Expect(bothFailedAndRestored && exactPixelsUnchanged && gsStillBound,
                "non-null GS/HS/DS returns failure with zero draws, unchanged state/targets and bound stages");
            Expect(RefCount(gs.Get()) == gsRef && RefCount(hs.Get()) == hsRef && RefCount(ds.Get()) == dsRef
                && RefCount(rig.Device.Get()) == devRef, "stage Get+Release refcounts neutral");

            ctx->GSSetShader(nullptr, nullptr, 0);
            ctx->HSSetShader(nullptr, nullptr, 0);
            ctx->DSSetShader(nullptr, nullptr, 0);
        }

        // Direct pipeline ExecuteCustomPasses non-null GS check after valid PrepareFrame.
        RenderSettings cs = MakeSettings(BloomMode::Custom, CustomBloomPipeline::Classic);
        Expect(r.GetBloomPipeline().EnsurePrivateTargets(W, H).HasValue()
            && r.GetBloomPipeline().PrepareFrame(cs, W, H).HasValue(), "direct pipeline PrepareFrame valid");
        ctx->GSSetShader(gs.Get(), nullptr, 0);
        targets.Clear(ctx, 0.125F);
        std::vector<Pixel3> b0, b1;
        (void)targets.Scene.ReadColor(ctx, b0);
        const auto directExec = r.GetBloomPipeline().ExecuteCustomPasses(targets.Scene.Rtv.Get(), W, H, cs);
        (void)targets.Scene.ReadColor(ctx, b1);
        ctx->GSSetShader(nullptr, nullptr, 0);
        Expect(directExec.HasError() && PixelVectorsExact(b0, b1), "direct pipeline ExecuteCustomPasses rejects non-null GS with zero draws");

        r.Shutdown();
    }
}

namespace
{
    void TestPartialInitAndTargetFaultSymmetry(Rig& rig)
    {
        ++g_cases;
        auto* dev = rig.Device.Get();
        auto* ctx = rig.Context.Get();
        const ULONG baseDevRef = RefCount(dev);
        const auto bbc = BloomBytecodeOnly();

        for (std::uint32_t step = 1; step <= 13; ++step)
        {
            D3D11BloomPipeline p;
            D3D11BloomFaultConfig fault{};
            fault.FailInitResourceIndex = step;
            p.SetFaultConfigForTesting(fault);
            const auto init = p.Initialize(dev, ctx, bbc);
            const ULONG refAfterFail = RefCount(dev);
            p.SetFaultConfigForTesting(D3D11BloomFaultConfig{});
            const bool useBlocked = p.EnsurePrivateTargets(32, 32).HasError();
            const auto sd = p.Shutdown();
            std::printf("BLOOM_PARTIAL_INIT step=%u failed=%d refAfterFail=%lu base=%lu useBlocked=%d\n",
                step, init.HasError() ? 1 : 0, refAfterFail, baseDevRef, useBlocked ? 1 : 0);
            Expect(init.HasError() && refAfterFail == baseDevRef && !p.IsInitialized() && useBlocked
                && sd.HasValue() && RefCount(dev) == baseDevRef, "pipeline partial init cleans all acquired resources");
        }

        {
            D3D11BloomPipeline p;
            Expect(p.Initialize(dev, ctx, bbc).HasValue(), "target fault pipeline init");
            const ULONG cleanRef = RefCount(dev);
            Expect(p.EnsurePrivateTargets(64, 48).HasValue() && p.HasPrivateTargets(), "initial private targets allocated");
            ID3D11RenderTargetView* const originalHdr = p.GetStarHdrRtv();
            const ULONG refWithTargets = RefCount(dev);
            Expect(refWithTargets > cleanRef, "private targets hold device references");

            for (std::uint32_t step = 1; step <= 9; ++step)
            {
                D3D11BloomFaultConfig tf{};
                tf.FailTargetResourceIndex = step;
                p.SetFaultConfigForTesting(tf);
                const auto resize = p.EnsurePrivateTargets(128, 96);
                p.SetFaultConfigForTesting(D3D11BloomFaultConfig{});
                const bool preserved = resize.HasError()
                    && p.GetStarHdrRtv() == originalHdr
                    && p.AllocatedWidth() == 64 && p.AllocatedHeight() == 48
                    && RefCount(dev) == refWithTargets;
                if (!preserved)
                {
                    std::printf("TARGET_RESIZE_FAULT_FAIL step=%u hasErr=%d samePtr=%d dims=(%u,%u) ref=%lu expectedRef=%lu\n",
                        step, resize.HasError() ? 1 : 0, p.GetStarHdrRtv() == originalHdr ? 1 : 0,
                        p.AllocatedWidth(), p.AllocatedHeight(), RefCount(dev), refWithTargets);
                }
                Expect(preserved, "failed resize candidate preserves previous private targets, dims, and device ref");
            }

            p.ReleasePrivateTargets();
            Expect(!p.HasPrivateTargets() && p.AllocatedWidth() == 0 && RefCount(dev) == cleanRef,
                "ReleasePrivateTargets frees all private target resources");
            D3D11BloomFaultConfig tf{};
            tf.FailTargetResourceIndex = 5;
            p.SetFaultConfigForTesting(tf);
            const auto firstFail = p.EnsurePrivateTargets(128, 96);
            p.SetFaultConfigForTesting(D3D11BloomFaultConfig{});
            Expect(firstFail.HasError() && !p.HasPrivateTargets() && RefCount(dev) == cleanRef,
                "failed initial target creation leaves zero private targets and clean device ref");
            Expect(p.EnsurePrivateTargets(128, 96).HasValue() && p.AllocatedWidth() == 128, "EnsurePrivateTargets succeeds after faults cleared");
            p.Shutdown();
        }
        Expect(RefCount(dev) == baseDevRef, "device ref baseline after target fault tests");

        const auto fullBc = FullBytecode();
        for (std::uint32_t step = 1; step <= 19; ++step)
        {
            D3D11StarRenderer r;
            D3D11StarFaultConfig fault{};
            fault.FailInitResourceIndex = step;
            r.SetFaultConfigForTesting(fault);
            const auto init = r.Initialize(dev, ctx, fullBc);
            const ULONG refAfterFail = RefCount(dev);
            r.SetFaultConfigForTesting(D3D11StarFaultConfig{});
            const auto sd = r.Shutdown();
            if (!(init.HasError() && refAfterFail == baseDevRef && sd.HasValue() && RefCount(dev) == baseDevRef))
            {
                std::printf("RENDERER_COMBINED_INIT_FAIL step=%u failed=%d ref=%lu\n", step, init.HasError() ? 1 : 0, refAfterFail);
            }
            Expect(init.HasError() && refAfterFail == baseDevRef && sd.HasValue() && RefCount(dev) == baseDevRef,
                "combined renderer+bloom pipeline partial init step fails cleanly");
        }
    }

    void TestMapFailureBeforeDrawAndLastGood(Rig& rig)
    {
        ++g_cases;
        constexpr UINT W = 64, H = 64;
        RenderTargets targets;
        Expect(targets.Init(rig.Device.Get(), W, H), "map fault targets init");
        D3D11StarRenderer r;
        Expect(r.Initialize(rig.Device.Get(), rig.Context.Get(), FullBytecode()).HasValue(), "map fault renderer init");
        auto* ctx = rig.Context.Get();
        const Catalog goodCat = MakeCatalog({MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 1.5F, Color3{1.0F, 0.9F, 0.8F})});
        EngineFrame frame = MakeFrame(W, H, targets);

        RenderSettings soft = MakeSettings(BloomMode::Custom, CustomBloomPipeline::SoftHdr);
        soft.BloomIntensity = 0.8F;
        targets.Clear(ctx);
        Expect(r.RenderPostExtraction(goodCat, soft, frame).HasValue(), "warmup Custom Soft before Map faults");
        std::vector<Pixel3> goodBase;
        (void)targets.Scene.ReadColor(ctx, goodBase);

        for (std::uint32_t failIdx = 1; failIdx <= 3; ++failIdx)
        {
            D3D11BloomFaultConfig pf{};
            pf.FailMapCallIndex = failIdx;
            r.GetBloomPipeline().SetFaultConfigForTesting(pf);
            bool okCase = false;
            {
                D3D11StateSnapshot before;
                (void)before.Capture(ctx);
                targets.Clear(ctx, 0.1875F, 1.0F, 0.04F, -0.03F);
                std::vector<Pixel3> s0, s1;
                std::vector<std::array<float, 2>> m0, m1;
                std::vector<std::byte> d0, d1;
                (void)targets.SnapshotAll(ctx, s0, m0, d0);
                const auto rr = r.RenderPostExtraction(goodCat, soft, frame);
                (void)targets.SnapshotAll(ctx, s1, m1, d1);
                okCase = rr.HasError() && before.Compare(ctx) && PixelVectorsExact(s0, s1)
                    && MotionVectorsExact(m0, m1) && d0 == d1;
            }
            r.GetBloomPipeline().SetFaultConfigForTesting(D3D11BloomFaultConfig{});
            std::printf("BLOOM_MAP_FAULT failMapCallIndex=%u preDrawFailureClean=%d\n", failIdx, okCase ? 1 : 0);
            Expect(okCase, "bloom CB Map failure fails before any Clear/Draw and restores full state/targets");
        }

        // Classic CB Map failure at index 1.
        RenderSettings classic = MakeSettings(BloomMode::Custom, CustomBloomPipeline::Classic);
        {
            D3D11BloomFaultConfig pf{};
            pf.FailMapCallIndex = 1;
            r.GetBloomPipeline().SetFaultConfigForTesting(pf);
            targets.Clear(ctx, 0.125F);
            std::vector<Pixel3> s0, s1;
            (void)targets.Scene.ReadColor(ctx, s0);
            const auto rr = r.RenderPostExtraction(goodCat, classic, frame);
            (void)targets.Scene.ReadColor(ctx, s1);
            Expect(rr.HasError() && PixelVectorsExact(s0, s1), "Classic composite CB Map failure fails before draw with unchanged scene");
            r.GetBloomPipeline().SetFaultConfigForTesting(D3D11BloomFaultConfig{});
        }

        // Renderer splat CB Map failure after pipeline PrepareFrame succeeded.
        for (BloomMode mode : {BloomMode::Custom, BloomMode::Off})
        {
            D3D11StarFaultConfig rf{};
            rf.FailMapCallIndex = 1;
            r.SetFaultConfigForTesting(rf);
            targets.Clear(ctx, 0.0625F, 1.0F, 0.01F, 0.01F);
            std::vector<Pixel3> s0, s1;
            std::vector<std::array<float, 2>> m0, m1;
            (void)targets.Scene.ReadColor(ctx, s0);
            (void)targets.Motion.ReadMotion(ctx, m0);
            const auto rr = r.RenderPostExtraction(goodCat, MakeSettings(mode, CustomBloomPipeline::SoftHdr), frame);
            (void)targets.Scene.ReadColor(ctx, s1);
            (void)targets.Motion.ReadMotion(ctx, m1);
            r.SetFaultConfigForTesting(D3D11StarFaultConfig{});
            Expect(rr.HasError() && PixelVectorsExact(s0, s1) && MotionVectorsExact(m0, m1),
                "renderer splat CB Map failure fails before Clear/Draw with unchanged scene/motion");
        }

        // Pipeline PrepareFrame Map failure resets Prepared_ so direct ExecuteCustomPasses cannot run stale state.
        {
            D3D11BloomFaultConfig pf{};
            pf.FailMapCallIndex = 2;
            r.GetBloomPipeline().SetFaultConfigForTesting(pf);
            const auto prepFail = r.GetBloomPipeline().PrepareFrame(soft, W, H);
            r.GetBloomPipeline().SetFaultConfigForTesting(D3D11BloomFaultConfig{});
            targets.Clear(ctx, 0.125F);
            std::vector<Pixel3> b0, b1;
            (void)targets.Scene.ReadColor(ctx, b0);
            const auto execAfterFail = r.GetBloomPipeline().ExecuteCustomPasses(targets.Scene.Rtv.Get(), W, H, soft);
            (void)targets.Scene.ReadColor(ctx, b1);
            Expect(prepFail.HasError() && execAfterFail.HasError() && PixelVectorsExact(b0, b1),
                "failed PrepareFrame invalidates Prepared_ and ExecuteCustomPasses does not draw");
        }

        // Direct ExecuteCustomPasses without PrepareFrame fails cleanly.
        {
            D3D11BloomPipeline standalone;
            Expect(standalone.Initialize(rig.Device.Get(), ctx, BloomBytecodeOnly()).HasValue(), "standalone pipeline init");
            Expect(standalone.EnsurePrivateTargets(W, H).HasValue(), "standalone EnsurePrivateTargets");
            targets.Clear(ctx, 0.125F);
            std::vector<Pixel3> b0, b1;
            (void)targets.Scene.ReadColor(ctx, b0);
            const auto execNoPrep = standalone.ExecuteCustomPasses(targets.Scene.Rtv.Get(), W, H, classic);
            (void)targets.Scene.ReadColor(ctx, b1);
            Expect(execNoPrep.HasError() && PixelVectorsExact(b0, b1), "ExecuteCustomPasses without PrepareFrame fails without drawing");
            standalone.Shutdown();
        }

        // Last-good catalog preservation on invalid uploads and invalid changed Render catalogs.
        Catalog badCat = goodCat;
        badCat.Stars[0].Direction = Vector3{3.0F, 0.0F, 0.0F};
        Catalog badColor = goodCat;
        badColor.Stars[0].Color = Color3{std::numeric_limits<float>::quiet_NaN(), 1.0F, 1.0F};
        Expect(r.UploadCatalog(badCat).HasError() && r.UploadCatalog(badColor).HasError(), "invalid catalogs rejected by UploadCatalog");
        targets.Clear(ctx);
        Expect(r.RenderPostExtraction(badCat, soft, frame).HasError(), "RenderPostExtraction with invalid changed catalog fails (vanilla)");
        std::vector<Pixel3> afterBadScene;
        (void)targets.Scene.ReadColor(ctx, afterBadScene);
        Expect(PixelVectorsExact(afterBadScene, std::vector<Pixel3>(afterBadScene.size(), Pixel3{0.0F, 0.0F, 0.0F})), "failed changed catalog draws nothing on target");

        targets.Clear(ctx);
        Expect(r.RenderPostExtraction(goodCat, soft, frame).HasValue(), "good catalog still renders after failed uploads");
        std::vector<Pixel3> goodAfter;
        (void)targets.Scene.ReadColor(ctx, goodAfter);
        Expect(SameFloatArrays(goodAfter, goodBase, 0.01F) && SumScene(goodAfter) > 1.0,
            "last-good catalog and GPU catalog preserved across failed uploads");

        // Device loss latching on pipeline and renderer post-extraction.
        {
            D3D11BloomFaultConfig pf{};
            pf.FailMapCallIndex = 1;
            pf.SimulatedFailureHresult = static_cast<long>(0x887A0005ULL);
            r.GetBloomPipeline().SetFaultConfigForTesting(pf);
            Expect(r.GetBloomPipeline().PrepareFrame(soft, W, H).HasError() && r.GetBloomPipeline().IsDeviceLost(),
                "pipeline simulated device-removed Map latches DeviceLost");
            r.GetBloomPipeline().SetFaultConfigForTesting(D3D11BloomFaultConfig{});
            Expect(r.GetBloomPipeline().PrepareFrame(soft, W, H).HasError(), "pipeline latch persists after fault cleared");
        }

        {
            D3D11StarFaultConfig rf{};
            rf.FailMapCallIndex = 1;
            rf.SimulatedFailureHresult = static_cast<long>(0x887A0005ULL);
            r.SetFaultConfigForTesting(rf);
            targets.Clear(ctx, 0.25F);
            std::vector<Pixel3> b0, b1;
            (void)targets.Scene.ReadColor(ctx, b0);
            const auto rr = r.RenderPostExtraction(goodCat, MakeSettings(BloomMode::Off), frame);
            (void)targets.Scene.ReadColor(ctx, b1);
            r.SetFaultConfigForTesting(D3D11StarFaultConfig{});
            Expect(rr.HasError() && r.ReadStatistics().DeviceLost && PixelVectorsExact(b0, b1), "renderer post-extraction Map device removal latches vanilla fallback");
            Expect(r.RenderPostExtraction(goodCat, MakeSettings(BloomMode::Off), frame).HasError(), "latched renderer fails subsequent post-extraction calls");
        }

        Expect(r.Shutdown().HasValue() && !r.ReadStatistics().DeviceLost, "Shutdown clears device loss latch");
        Expect(r.Shutdown().HasValue(), "double Shutdown idempotent");
        Expect(r.Initialize(rig.Device.Get(), ctx, FullBytecode()).HasValue(), "re-Initialize after latch/Shutdown succeeds");
        targets.Clear(ctx);
        Expect(r.RenderPostExtraction(goodCat, MakeSettings(BloomMode::Off), frame).HasValue(), "post-extraction works after clean re-init");
        r.Shutdown();
    }

    void TestZeroSteadyStateAllocation(Rig& rig)
    {
        ++g_cases;
        constexpr UINT W = 96, H = 96;
        RenderTargets targets;
        Expect(targets.Init(rig.Device.Get(), W, H), "steady alloc targets init");
        D3D11StarRenderer r;
        Expect(r.Initialize(rig.Device.Get(), rig.Context.Get(), FullBytecode()).HasValue(), "steady alloc init");

        std::vector<StarRecord> stars;
        for (std::uint64_t i = 1; i <= 16; ++i)
        {
            stars.push_back(MakeStar(i, MakeUnit(0.02F * static_cast<float>(i - 8), 0.015F * static_cast<float>((i % 5) - 2), 1.0F),
                1.5F + 0.1F * static_cast<float>(i), Color3{0.9F, 1.0F, 0.8F}));
        }
        const Catalog catalog = MakeCatalog(stars);

        for (BloomMode mode : {BloomMode::Custom, BloomMode::Off})
        {
            for (CustomBloomPipeline pipe : {CustomBloomPipeline::SoftHdr, CustomBloomPipeline::Classic})
            {
                if (mode == BloomMode::Off && pipe == CustomBloomPipeline::Classic) continue;
                RenderSettings settings = MakeSettings(mode, pipe);
                settings.BloomIntensity = 0.6F;
                EngineFrame frame = MakeFrame(W, H, targets);
                for (int i = 0; i < 8; ++i)
                {
                    settings.Exposure = 2.5F + 0.05F * static_cast<float>(i);
                    Expect(r.RenderPostExtraction(catalog, settings, frame).HasValue(), "steady warmup render");
                }
                const bool customMode = mode == BloomMode::Custom;
                ID3D11RenderTargetView* const hdrPtr = r.GetBloomPipeline().GetStarHdrRtv();
                const std::uint32_t allocW = r.GetBloomPipeline().AllocatedWidth(), allocH = r.GetBloomPipeline().AllocatedHeight();
                const ULONG devRefBase = RefCount(rig.Device.Get());
                const std::size_t newBefore = g_newCalls;

                int failCount = 0, badMetrics = 0, targetChanged = 0;
                g_newCalls = 0;
                g_countNew = true;
                for (int i = 0; i < 100; ++i)
                {
                    settings.Exposure = 2.0F + 0.02F * static_cast<float>(i % 30);
                    settings.BloomThreshold = 0.01F + 0.002F * static_cast<float>(i % 20);
                    settings.BloomIntensity = 0.3F + 0.01F * static_cast<float>(i % 50);
                    settings.LegacyPixelSigma = 1.5F + 0.05F * static_cast<float>(i % 15);
                    frame.Sequence = 5000 + static_cast<std::uint64_t>(i);
                    frame.CurrentViewProjection = MakeViewProj(1.1F, 1.0F, 0.002F * static_cast<float>(i % 17), 0.001F * static_cast<float>(i % 11));
                    frame.PreviousViewProjection = MakeViewProj(1.1F, 1.0F, -0.001F * static_cast<float>(i % 13), 0.0F);
                    const auto rr = r.RenderPostExtraction(catalog, settings, frame);
                    if (rr.HasError()) ++failCount;
                    else if (!rr.Value().DidDraw || rr.Value().UploadedCatalogThisCall) ++badMetrics;
                    if (customMode)
                    {
                        if (r.GetBloomPipeline().GetStarHdrRtv() != hdrPtr
                            || r.GetBloomPipeline().AllocatedWidth() != allocW
                            || r.GetBloomPipeline().AllocatedHeight() != allocH)
                        {
                            ++targetChanged;
                        }
                    }
                    else if (r.GetBloomPipeline().HasPrivateTargets())
                    {
                        ++targetChanged;
                    }
                }
                g_countNew = false;
                const std::size_t allocs = g_newCalls;
                g_newCalls = newBefore;
                std::printf("STEADY_ALLOC mode=%d pipe=%d newCalls=%zu failures=%d badMetrics=%d targetChanged=%d\n",
                    static_cast<int>(mode), static_cast<int>(pipe), allocs, failCount, badMetrics, targetChanged);
                Expect(allocs == 0, "zero steady-state operator new over 100 varied renders");
                Expect(failCount == 0 && badMetrics == 0, "all 100 steady renders succeed without catalog re-upload");
                Expect(targetChanged == 0, "private targets never reallocated per frame and Off never allocates");
                Expect(RefCount(rig.Device.Get()) == devRefBase, "device refcount unchanged across 100 steady renders");
            }
        }
        r.Shutdown();
    }

    void TestFullLifecycleDeviceBaseline(Rig& rig)
    {
        ++g_cases;
        auto* dev = rig.Device.Get();
        auto* ctx = rig.Context.Get();
        const ULONG baseBeforeInit = RefCount(dev);
        {
            D3D11StarRenderer r;
            Expect(r.Initialize(dev, ctx, FullBytecode()).HasValue(), "lifecycle full init");
            constexpr UINT W = 48, H = 40;
            RenderTargets t;
            Expect(t.Init(dev, W, H), "lifecycle targets");
            const Catalog cat = MakeCatalog({MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 2.0F, Color3{1.0F, 1.0F, 1.0F})});
            EngineFrame f = MakeFrame(W, H, t);
            for (BloomMode mode : {BloomMode::Custom, BloomMode::Off})
            {
                for (CustomBloomPipeline p : {CustomBloomPipeline::Classic, CustomBloomPipeline::SoftHdr})
                {
                    t.Clear(ctx);
                    Expect(r.RenderPostExtraction(cat, MakeSettings(mode, p), f).HasValue(), "lifecycle render");
                }
            }
            r.GetBloomPipeline().EnsurePrivateTargets(96, 80);
            Expect(r.Shutdown().HasValue(), "lifecycle Shutdown");
        }
        const ULONG afterScope = RefCount(dev);
        std::printf("LIFECYCLE_DEVICE_REF baseBeforeInit=%lu afterScope=%lu\n", baseBeforeInit, afterScope);
        Expect(afterScope == baseBeforeInit, "engine device refcount returns to exact pre-init baseline after renderer scope exit");
    }
}

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("D3D11BloomPipelineTests starting (real WARP)\n");
    Rig rig;
    if (!rig.Init())
    {
        std::printf("FATAL: WARP D3D11CreateDevice failed\n");
        return 2;
    }

    std::printf("CASE 1 LayoutsAndReflection\n");
    TestLayoutsAndReflection();
    std::printf("CASE 2 BytecodeModesAndBackwardCompatibility\n");
    TestBytecodeModesAndBackwardCompatibility(rig);
    std::printf("CASE 3 GameUnchanged\n");
    TestGameUnchanged(rig);
    std::printf("CASE 4 ClassicOutputThresholdAndFactors\n");
    TestClassicOutputThresholdAndFactors(rig);
    std::printf("CASE 5 SoftOutputThresholdAndFactors\n");
    TestSoftOutputThresholdAndFactors(rig);
    std::printf("CASE 6 OffDirectAndTargetLifecycle\n");
    TestOffDirectAndTargetLifecycle(rig);
    std::printf("CASE 7 MotionOnceAndNoBloomMotionOrDepth\n");
    TestMotionOnceAndNoBloomMotionOrDepth(rig);
    std::printf("CASE 8 StateRestorationAndPrivateViewIsolation\n");
    TestStateRestorationAndPrivateViewIsolation(rig);
    std::printf("CASE 9 NonNullStageFallback\n");
    TestNonNullStageFallback(rig);
    std::printf("CASE 10 PartialInitAndTargetFaultSymmetry\n");
    TestPartialInitAndTargetFaultSymmetry(rig);
    std::printf("CASE 11 MapFailureBeforeDrawAndLastGood\n");
    TestMapFailureBeforeDrawAndLastGood(rig);
    std::printf("CASE 12 ZeroSteadyStateAllocation\n");
    TestZeroSteadyStateAllocation(rig);
    std::printf("CASE 13 FullLifecycleDeviceBaseline\n");
    TestFullLifecycleDeviceBaseline(rig);

    std::printf("D3D11BloomPipelineTests cases=%zu checks=%zu failures=%zu\n", g_cases, g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

