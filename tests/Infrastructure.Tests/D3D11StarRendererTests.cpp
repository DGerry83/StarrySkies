#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <d3d11.h>
#include <d3d11shader.h>
#include <d3dcompiler.h>
#include <dxgi.h>

#include "Core/Catalog/CatalogRotation.h"
#include "Core/Rendering/MotionVectorProjection.h"
#include "Core/Rendering/StarProjection.h"
#include "Infrastructure/Rendering/AlignmentImageCapture.h"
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
#include <filesystem>
#include <fstream>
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

    static_assert(sizeof(GpuStarData) == 48);
    static_assert(alignof(GpuStarData) == 4);
    static_assert(offsetof(GpuStarData, SourceId) == 0);
    static_assert(offsetof(GpuStarData, DistancePc) == 4);
    static_assert(offsetof(GpuStarData, SpectralType) == 8);
    static_assert(offsetof(GpuStarData, Flags) == 12);
    static_assert(offsetof(GpuStarData, Direction) == 16);
    static_assert(offsetof(GpuStarData, ApparentMagnitude) == 28);
    static_assert(offsetof(GpuStarData, Color) == 32);
    static_assert(offsetof(GpuStarData, TemperatureK) == 44);

    static_assert(sizeof(StarSplatConstantsData) == 288);
    static_assert(alignof(StarSplatConstantsData) == 16);
    static_assert(offsetof(StarSplatConstantsData, CurrentViewProj) == 0);
    static_assert(offsetof(StarSplatConstantsData, PreviousViewProj) == 64);
    static_assert(offsetof(StarSplatConstantsData, CurrentSkyRow0) == 128);
    static_assert(offsetof(StarSplatConstantsData, CurrentSkyRow1) == 144);
    static_assert(offsetof(StarSplatConstantsData, CurrentSkyRow2) == 160);
    static_assert(offsetof(StarSplatConstantsData, PreviousSkyRow0) == 176);
    static_assert(offsetof(StarSplatConstantsData, PreviousSkyRow1) == 192);
    static_assert(offsetof(StarSplatConstantsData, PreviousSkyRow2) == 208);
    static_assert(offsetof(StarSplatConstantsData, TargetSize) == 224);
    static_assert(offsetof(StarSplatConstantsData, InvTanHalfFovY) == 232);
    static_assert(offsetof(StarSplatConstantsData, StarSizeMode) == 236);
    static_assert(offsetof(StarSplatConstantsData, Exposure) == 240);
    static_assert(offsetof(StarSplatConstantsData, AngularSigmaArcmin) == 244);
    static_assert(offsetof(StarSplatConstantsData, LegacyPixelSigma) == 248);
    static_assert(offsetof(StarSplatConstantsData, CatalogCount) == 252);
    static_assert(offsetof(StarSplatConstantsData, FadeRGBA) == 256);
    static_assert(offsetof(StarSplatConstantsData, CloudTransmittanceUvScale) == 272);
    static_assert(offsetof(StarSplatConstantsData, CloudTransmittanceEnabled) == 280);
    static_assert(offsetof(StarSplatConstantsData, CloudTransmittancePadding) == 284);

    static_assert(std::is_abstract_v<IRenderBackend>);
    static_assert(std::is_base_of_v<IRenderBackend, D3D11StarRenderer>);
    static_assert(std::is_trivially_copyable_v<RenderMetrics>);
    static_assert(std::is_trivially_copyable_v<DiagnosticsSnapshot>);
    static_assert(std::is_trivially_copyable_v<RenderTargetSnapshot>);
    static_assert(std::is_trivially_copyable_v<EngineFrame>);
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
            if (mant == 0)
            {
                bits = sign;
            }
            else
            {
                std::uint32_t m = mant;
                std::uint32_t e = 0;
                while ((m & 0x400u) == 0)
                {
                    m <<= 1;
                    ++e;
                }
                m &= 0x3FFu;
                bits = sign | ((113u - e) << 23) | (m << 13);
            }
        }
        else if (exp == 31u)
        {
            bits = sign | 0x7F800000u | (mant << 13);
        }
        else
        {
            bits = sign | ((exp + 112u) << 23) | (mant << 13);
        }
        float out = 0.0F;
        std::memcpy(&out, &bits, sizeof(out));
        return out;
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

    struct TargetSurface
    {
        ComPtr<ID3D11Texture2D> Tex;
        ComPtr<ID3D11RenderTargetView> Rtv;
        ComPtr<ID3D11DepthStencilView> Dsv;
        ComPtr<ID3D11Texture2D> Staging;
        DXGI_FORMAT Format = DXGI_FORMAT_UNKNOWN;
        UINT Width = 0;
        UINT Height = 0;

        bool InitColor(ID3D11Device* device, UINT w, UINT h, DXGI_FORMAT fmt)
        {
            Width = w;
            Height = h;
            Format = fmt;
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = w;
            desc.Height = h;
            desc.MipLevels = 1;
            desc.ArraySize = 1;
            desc.Format = fmt;
            desc.SampleDesc.Count = 1;
            desc.SampleDesc.Quality = 0;
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = D3D11_BIND_RENDER_TARGET;
            if (FAILED(device->CreateTexture2D(&desc, nullptr, Tex.GetAddressOf()))) return false;
            if (FAILED(device->CreateRenderTargetView(Tex.Get(), nullptr, Rtv.GetAddressOf()))) return false;

            D3D11_TEXTURE2D_DESC sdesc = desc;
            sdesc.Usage = D3D11_USAGE_STAGING;
            sdesc.BindFlags = 0;
            sdesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            return SUCCEEDED(device->CreateTexture2D(&sdesc, nullptr, Staging.GetAddressOf()));
        }

        bool InitDepth(ID3D11Device* device, UINT w, UINT h, DXGI_FORMAT texFmt, DXGI_FORMAT dsvFmt)
        {
            Width = w;
            Height = h;
            Format = texFmt;
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = w;
            desc.Height = h;
            desc.MipLevels = 1;
            desc.ArraySize = 1;
            desc.Format = texFmt;
            desc.SampleDesc.Count = 1;
            desc.SampleDesc.Quality = 0;
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
            if (FAILED(device->CreateTexture2D(&desc, nullptr, Tex.GetAddressOf()))) return false;

            D3D11_DEPTH_STENCIL_VIEW_DESC ddesc{};
            ddesc.Format = dsvFmt;
            ddesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
            if (FAILED(device->CreateDepthStencilView(Tex.Get(), &ddesc, Dsv.GetAddressOf()))) return false;

            D3D11_TEXTURE2D_DESC sdesc = desc;
            sdesc.Usage = D3D11_USAGE_STAGING;
            sdesc.BindFlags = 0;
            sdesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            if (FAILED(device->CreateTexture2D(&sdesc, nullptr, Staging.GetAddressOf())))
            {
                sdesc.Format = (texFmt == DXGI_FORMAT_R24G8_TYPELESS) ? DXGI_FORMAT_D24_UNORM_S8_UINT : texFmt;
                if (FAILED(device->CreateTexture2D(&sdesc, nullptr, Staging.GetAddressOf()))) return false;
            }
            return true;
        }

        bool ReadScene(ID3D11DeviceContext* ctx, std::vector<Pixel3>& out) const
        {
            ctx->CopyResource(Staging.Get(), Tex.Get());
            D3D11_MAPPED_SUBRESOURCE mapped{};
            if (FAILED(ctx->Map(Staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return false;
            out.resize(static_cast<std::size_t>(Width) * Height);
            for (UINT y = 0; y < Height; ++y)
            {
                const auto* row = reinterpret_cast<const std::uint32_t*>(
                    static_cast<const std::byte*>(mapped.pData) + static_cast<std::size_t>(y) * mapped.RowPitch);
                for (UINT x = 0; x < Width; ++x)
                {
                    out[static_cast<std::size_t>(y) * Width + x] = DecodeR11G11B10(row[x]);
                }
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
                std::memcpy(
                    out.data() + static_cast<std::size_t>(y) * Width * 4,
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

        bool Init(ID3D11Device* device, UINT w, UINT h, DXGI_FORMAT depthTexFmt, DXGI_FORMAT depthDsvFmt)
        {
            return Scene.InitColor(device, w, h, DXGI_FORMAT_R11G11B10_FLOAT)
                && Motion.InitColor(device, w, h, DXGI_FORMAT_R16G16_FLOAT)
                && Depth.InitDepth(device, w, h, depthTexFmt, depthDsvFmt);
        }

        void Clear(ID3D11DeviceContext* ctx, float sceneR = 0.0F, float depthValue = 1.0F) const
        {
            const float sceneClear[4] = {sceneR, sceneR, sceneR, 0.0F};
            const float motionClear[4] = {0.0F, 0.0F, 0.0F, 0.0F};
            ctx->ClearRenderTargetView(Scene.Rtv.Get(), sceneClear);
            ctx->ClearRenderTargetView(Motion.Rtv.Get(), motionClear);
            ctx->ClearDepthStencilView(Depth.Dsv.Get(), D3D11_CLEAR_DEPTH, depthValue, 0);
        }
    };

    Mat4 MultiplyMat4(const Mat4& a, const Mat4& b)
    {
        Mat4 out{};
        for (std::size_t r = 0; r < 4; ++r)
        {
            for (std::size_t c = 0; c < 4; ++c)
            {
                double sum = 0.0;
                for (std::size_t k = 0; k < 4; ++k)
                {
                    sum += static_cast<double>(a[r * 4 + k]) * static_cast<double>(b[k * 4 + c]);
                }
                out[r * 4 + c] = static_cast<float>(sum);
            }
        }
        return out;
    }

    Mat4 MakeViewMatrix(float yawRad, float pitchRad, float tx, float ty, float tz)
    {
        const float cy = std::cos(yawRad);
        const float sy = std::sin(yawRad);
        const float cp = std::cos(pitchRad);
        const float sp = std::sin(pitchRad);
        const Vector3 fwd{sy * cp, sp, cy * cp};
        const Vector3 upWorld{0.0F, 1.0F, 0.0F};
        Vector3 right{upWorld.Y * fwd.Z - upWorld.Z * fwd.Y, upWorld.Z * fwd.X - upWorld.X * fwd.Z, upWorld.X * fwd.Y - upWorld.Y * fwd.X};
        const float rlen = right.Length();
        right = right / rlen;
        const Vector3 up{
            fwd.Y * right.Z - fwd.Z * right.Y,
            fwd.Z * right.X - fwd.X * right.Z,
            fwd.X * right.Y - fwd.Y * right.X};

        Mat4 v{};
        v[0] = right.X; v[1] = up.X; v[2] = fwd.X; v[3] = 0.0F;
        v[4] = right.Y; v[5] = up.Y; v[6] = fwd.Y; v[7] = 0.0F;
        v[8] = right.Z; v[9] = up.Z; v[10] = fwd.Z; v[11] = 0.0F;
        v[12] = tx; v[13] = ty; v[14] = tz; v[15] = 1.0F;
        return v;
    }

    Mat4 MakeProjection(float fovYRad, float aspect, float nearZ, float farZ, float skewY = 0.0F)
    {
        const float ys = 1.0F / std::tan(fovYRad * 0.5F);
        const float xs = ys / aspect;
        const float zs = farZ / (farZ - nearZ);
        const float tz = -nearZ * farZ / (farZ - nearZ);
        Mat4 p{};
        p[0] = xs;
        p[5] = ys;
        p[9] = skewY;
        p[10] = zs;
        p[11] = 1.0F;
        p[14] = tz;
        return p;
    }

    Mat4 MakeViewProj(float fovYRad, float aspect, float yawRad, float pitchRad, float tx, float ty, float tz, float skewY = 0.0F)
    {
        return MultiplyMat4(MakeViewMatrix(yawRad, pitchRad, tx, ty, tz), MakeProjection(fovYRad, aspect, 0.1F, 10000.0F, skewY));
    }

    Vector3 ApplySkyCpu(const Vector3& d, const SkyTransformSnapshot& sky)
    {
        return Vector3{
            d.X * sky.RotationRows[0][0] + d.Y * sky.RotationRows[1][0] + d.Z * sky.RotationRows[2][0],
            d.X * sky.RotationRows[0][1] + d.Y * sky.RotationRows[1][1] + d.Z * sky.RotationRows[2][1],
            d.X * sky.RotationRows[0][2] + d.Y * sky.RotationRows[1][2] + d.Z * sky.RotationRows[2][2]};
    }

    ClipPosition ClipStridedCpu(const Vector3& d, const Mat4& m)
    {
        const float* p = m.Values.data();
        return ClipPosition{
            d.X * p[0] + d.Y * p[4] + d.Z * p[8],
            d.X * p[1] + d.Y * p[5] + d.Z * p[9],
            d.X * p[2] + d.Y * p[6] + d.Z * p[10],
            d.X * p[3] + d.Y * p[7] + d.Z * p[11]};
    }

    float InvTanHalfFovCpu(const Mat4& vp)
    {
        const float* m = vp.Values.data();
        const double wx = m[3], wy = m[7], wz = m[11];
        const double wLen = std::sqrt(wx * wx + wy * wy + wz * wz);
        const double fx = wx / wLen, fy = wy / wLen, fz = wz / wLen;
        const double sx = static_cast<double>(m[1]) / wLen;
        const double sy = static_cast<double>(m[5]) / wLen;
        const double sz = static_cast<double>(m[9]) / wLen;
        const double off = sx * fx + sy * fy + sz * fz;
        const double ux = sx - off * fx, uy = sy - off * fy, uz = sz - off * fz;
        return static_cast<float>(std::sqrt(ux * ux + uy * uy + uz * uz));
    }

    float ExpectedSigmaPx(const RenderSettings& settings, float invTanHalfFovY, float targetHeight)
    {
        constexpr float kPi = 3.14159265F;
        const float angular = settings.AngularSigma * (kPi / 10800.0F) * targetHeight * 0.5F * invTanHalfFovY;
        float raw = settings.SizeMode == StarSizeMode::Angular ? angular : settings.LegacyPixelSigma;
        if (!std::isfinite(raw)) raw = 0.5F;
        return std::clamp(raw, 0.5F, 100.0F);
    }

    void SetIdentityRotation(SkyTransformSnapshot& sky)
    {
        sky.RotationRows = {};
        sky.RotationRows[0][0] = 1.0F;
        sky.RotationRows[1][1] = 1.0F;
        sky.RotationRows[2][2] = 1.0F;
        sky.Translation = {0.0F, 0.0F, 0.0F};
        sky.Scale = 1.0F;
    }

    void SetRotationRowsZ(SkyTransformSnapshot& sky, float angleRad)
    {
        SetIdentityRotation(sky);
        const float c = std::cos(angleRad);
        const float s = std::sin(angleRad);
        sky.RotationRows[0][0] = c;
        sky.RotationRows[0][1] = s;
        sky.RotationRows[1][0] = -s;
        sky.RotationRows[1][1] = c;
    }

    EngineFrame MakeFrame(UINT w, UINT h, const RenderTargets& targets, float fovYRad = 1.0F)
    {
        EngineFrame frame{};
        frame.Sequence = 1;
        frame.IsValid = true;
        frame.HasTransforms = true;
        frame.HasProjection = true;
        frame.HasViewport = true;
        SetIdentityRotation(frame.CurrentSkyTransform);
        SetIdentityRotation(frame.PreviousSkyTransform);
        frame.CurrentViewProjection = MakeViewProj(fovYRad, static_cast<float>(w) / static_cast<float>(h), 0.0F, 0.0F, 0.0F, 0.0F, 0.0F);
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

    StarRecord MakeStar(std::uint64_t id, const Vector3& dir, float mag, Color3 color, bool hero = false, int spectral = 2, float dist = 100.0F)
    {
        StarRecord star{};
        star.Id.Origin = CatalogOrigin::Hyg;
        star.Id.Value = id;
        star.Direction = dir;
        star.ApparentMagnitude = mag;
        star.Color = color;
        star.TemperatureK = 6500.0F;
        star.DistancePc = dist;
        star.Spectral = spectral;
        star.Hero = hero;
        return star;
    }

    Catalog MakeCatalog(const std::vector<StarRecord>& stars, EulerDegrees rotation = {})
    {
        Catalog catalog{};
        catalog.Id.High = 0x123456789abcdef0ULL;
        catalog.Id.Low = 0x0fedcba987654321ULL;
        catalog.Metadata.DisplayName = "WARP Test Sky";
        catalog.Metadata.Origin = CatalogOrigin::Hyg;
        catalog.Metadata.Rotation = rotation;
        catalog.Stars = stars;
        catalog.Metadata.HeroCount = 0;
        for (const auto& s : stars)
        {
            if (s.Hero) ++catalog.Metadata.HeroCount;
        }
        return catalog;
    }

    D3D11StarShaderBytecode ShaderBytecode()
    {
        return D3D11StarShaderBytecode{
            kStarSplatVertexShader, sizeof(kStarSplatVertexShader),
            kStarSplatPixelShader, sizeof(kStarSplatPixelShader)};
    }

    bool CreateWarpDevice(ID3D11Device** device, ID3D11DeviceContext** context)
    {
        return SUCCEEDED(D3D11CreateDevice(
            nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, device, nullptr, context));
    }

    bool CompileBlob(const char* source, const char* profile, UINT flags, ID3DBlob** blob)
    {
        ID3DBlob* errors = nullptr;
        HRESULT hr = D3DCompile(source, std::strlen(source), nullptr, nullptr, nullptr, "main", profile, flags, 0, blob, &errors);
        if (FAILED(hr) && errors != nullptr)
        {
            std::printf("D3DCompile failed (%s): %s\n", profile, static_cast<const char*>(errors->GetBufferPointer()));
        }
        if (errors != nullptr) errors->Release();
        return SUCCEEDED(hr);
    }

    float SumSceneR(const std::vector<Pixel3>& pixels)
    {
        double sum = 0.0;
        for (const auto& p : pixels) sum += p.R;
        return static_cast<float>(sum);
    }

    std::array<float, 2> BrightnessCentroid(const std::vector<Pixel3>& pixels, UINT w, UINT h, std::uint32_t channel = 0)
    {
        double sumW = 0.0, sumX = 0.0, sumY = 0.0;
        for (UINT y = 0; y < h; ++y)
        {
            for (UINT x = 0; x < w; ++x)
            {
                const Pixel3& p = pixels[static_cast<std::size_t>(y) * w + x];
                const float v = channel == 0 ? p.R : (channel == 1 ? p.G : p.B);
                const double weight = v > 0.0F ? static_cast<double>(v) : 0.0;
                sumW += weight;
                sumX += weight * static_cast<double>(x);
                sumY += weight * static_cast<double>(y);
            }
        }
        if (sumW <= 0.0) return {-1.0F, -1.0F};
        return {static_cast<float>(sumX / sumW), static_cast<float>(sumY / sumW)};
    }

    struct Rig
    {
        ComPtr<ID3D11Device> Device;
        ComPtr<ID3D11DeviceContext> Context;

        bool Init()
        {
            if (!CreateWarpDevice(Device.GetAddressOf(), Context.GetAddressOf())) return false;
            return true;
        }
    };

    bool InitializeRenderer(D3D11StarRenderer& renderer, ID3D11Device* device, ID3D11DeviceContext* context)
    {
        return renderer.Initialize(device, context, ShaderBytecode()).HasValue();
    }

    void TestReflectionAndLayout()
    {
        ++g_cases;
        Expect(sizeof(GpuStarData) == 48 && alignof(StarSplatConstantsData) == 16, "static sizes verified");

        ID3D11ShaderReflection* vsRefl = nullptr;
        ID3D11ShaderReflection* psRefl = nullptr;
        HRESULT hrVs = D3DReflect(kStarSplatVertexShader, sizeof(kStarSplatVertexShader), __uuidof(ID3D11ShaderReflection), reinterpret_cast<void**>(&vsRefl));
        HRESULT hrPs = D3DReflect(kStarSplatPixelShader, sizeof(kStarSplatPixelShader), __uuidof(ID3D11ShaderReflection), reinterpret_cast<void**>(&psRefl));
        Expect(SUCCEEDED(hrVs) && SUCCEEDED(hrPs), "D3DReflect succeeded on embedded VS and PS arrays");

        if (vsRefl != nullptr && psRefl != nullptr)
        {
            D3D11_SHADER_BUFFER_DESC cbDesc{};
            Expect(SUCCEEDED(vsRefl->GetConstantBufferByIndex(0)->GetDesc(&cbDesc)) && cbDesc.Size == 288, "VS cbuffer b0 size == 288");
            D3D11_SHADER_BUFFER_DESC psCbDesc{};
            Expect(SUCCEEDED(psRefl->GetConstantBufferByIndex(0)->GetDesc(&psCbDesc)) && psCbDesc.Size == 288, "PS cbuffer b0 size == 288");

            const std::array<std::pair<const char*, unsigned int>, 13> expectedOffsets{{
                {"CurrentViewProj0", 0u}, {"PreviousViewProj0", 64u},
                {"CurrentSkyRow0", 128u}, {"PreviousSkyRow0", 176u},
                {"TargetSize", 224u}, {"InvTanHalfFovY", 232u}, {"StarSizeMode", 236u},
                {"Exposure", 240u}, {"LegacyPixelSigma", 248u}, {"CatalogCount", 252u}, {"FadeRGBA", 256u},
                {"CloudTransmittanceUvScale", 272u}, {"CloudTransmittanceEnabled", 280u}}};
            for (const auto& item : expectedOffsets)
            {
                D3D11_SHADER_VARIABLE_DESC vd{};
                const HRESULT vhr = vsRefl->GetVariableByName(item.first)->GetDesc(&vd);
                Expect(SUCCEEDED(vhr) && vd.StartOffset == item.second, item.first);
            }
        }
        if (vsRefl != nullptr) vsRefl->Release();
        if (psRefl != nullptr) psRefl->Release();
    }

    void TestCenteredPsfAndFlux(Rig& rig)
    {
        ++g_cases;
        constexpr UINT W = 96, H = 96;
        RenderTargets targets;
        Expect(targets.Init(rig.Device.Get(), W, H, DXGI_FORMAT_D32_FLOAT, DXGI_FORMAT_D32_FLOAT), "PSF targets init");
        D3D11StarRenderer renderer;
        Expect(InitializeRenderer(renderer, rig.Device.Get(), rig.Context.Get()), "PSF renderer init");

        const StarRecord star = MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 2.0F, Color3{1.0F, 0.5F, 0.25F});
        const Catalog catalog = MakeCatalog({star});
        RenderSettings settings{};
        settings.SizeMode = StarSizeMode::Legacy;
        settings.LegacyPixelSigma = 2.5F;
        settings.Exposure = 3.0F;
        EngineFrame frame = MakeFrame(W, H, targets, 1.1F);
        targets.Clear(rig.Context.Get());

        IRenderBackend* backend = &renderer;
        const Result<RenderMetrics> result = backend->Render(catalog, settings, frame);
        Expect(result.HasValue(), "PSF Render succeeded");
        if (result.HasValue())
        {
            Expect(result.Value().DidDraw && result.Value().DrawnInstanceCount == 1 && result.Value().CatalogStarCount == 1,
                "PSF metrics drawn=1 count=1");
            Expect(result.Value().UploadedCatalogThisCall, "first Render auto-uploaded catalog");
        }

        std::vector<Pixel3> pixels;
        Expect(targets.Scene.ReadScene(rig.Context.Get(), pixels), "PSF scene readback");
        const float invTan = InvTanHalfFovCpu(frame.CurrentViewProjection);
        const float sigma = ExpectedSigmaPx(settings, invTan, static_cast<float>(H));
        Expect(std::abs(sigma - 2.5F) < 1e-4F, "legacy sigma exact 2.5");

        const Vector3 uploadedDir = RotateCatalogDirection(star.Direction, catalog.Metadata.Rotation);
        const Vector3 worldDir = ApplySkyCpu(uploadedDir, frame.CurrentSkyTransform);
        const ClipPosition clip = ClipStridedCpu(worldDir, frame.CurrentViewProjection);
        const float ndcX = clip.X / clip.W, ndcY = clip.Y / clip.W;
        const float centerX = (ndcX * 0.5F + 0.5F) * W;
        const float centerY = (0.5F - ndcY * 0.5F) * H;
        const float sigmaSq = sigma * sigma;
        const float flux = std::pow(10.0F, -0.4F * star.ApparentMagnitude);
        const float peakR = star.Color.R * frame.SkyColorFade[0] * flux * std::exp2(settings.Exposure) / (2.0F * 3.14159265F * sigmaSq);
        const float peakG = star.Color.G * frame.SkyColorFade[1] * flux * std::exp2(settings.Exposure) / (2.0F * 3.14159265F * sigmaSq);

        float maxErrR = 0.0F, maxErrG = 0.0F;
        double intR = 0.0, intG = 0.0;
        for (UINT y = 0; y < H; ++y)
        {
            for (UINT x = 0; x < W; ++x)
            {
                const float dx = (static_cast<float>(x) + 0.5F) - centerX;
                const float dy = (static_cast<float>(y) + 0.5F) - centerY;
                const float falloff = std::exp(-0.5F * (dx * dx + dy * dy) / sigmaSq);
                const float alpha = std::clamp(falloff * frame.SkyColorFade[3], 0.0F, 1.0F);
                const float expR = peakR * alpha;
                const float expG = peakG * alpha;
                const Pixel3& got = pixels[static_cast<std::size_t>(y) * W + x];
                maxErrR = std::max(maxErrR, std::abs(got.R - expR) / std::max(peakR, 1e-6F));
                maxErrG = std::max(maxErrG, std::abs(got.G - expG) / std::max(peakG, 1e-6F));
                intR += got.R;
                intG += got.G;
            }
        }
        Expect(maxErrR < 0.05F && maxErrG < 0.05F, "centered Gaussian PSF profile matches CPU formula");

        const auto centroid = BrightnessCentroid(pixels, W, H);
        Expect(std::abs(centroid[0] - (centerX - 0.5F)) < 0.05F && std::abs(centroid[1] - (centerY - 0.5F)) < 0.05F,
            "PSF brightness centroid matches star center");
        Expect(std::abs(intR - peakR * 2.0F * 3.14159265F * sigmaSq) < peakR * 2.0F * 3.14159265F * sigmaSq * 0.04F,
            "integrated R flux matches linearColor*10^(-0.4mag)*2^EV");

        RenderSettings r2 = settings;
        r2.Exposure = settings.Exposure + 1.0F;
        targets.Clear(rig.Context.Get());
        Expect(backend->Render(catalog, r2, frame).HasValue(), "exposure+1 render success");
        (void)targets.Scene.ReadScene(rig.Context.Get(), pixels);
        const double doubleIntR = SumSceneR(pixels);
        Expect(std::abs(doubleIntR - 2.0 * intR) < intR * 0.04, "exposure +1 doubles integrated flux");

        const Catalog brighterMag = MakeCatalog({MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 3.0F, Color3{1.0F, 0.5F, 0.25F})});
        targets.Clear(rig.Context.Get());
        Expect(backend->Render(brighterMag, settings, frame).HasValue(), "changed catalog renders via auto-upload");
        (void)targets.Scene.ReadScene(rig.Context.Get(), pixels);
        const double magIntR = SumSceneR(pixels);
        Expect(std::abs(magIntR - intR * std::pow(10.0F, -0.4F)) < intR * 0.04, "magnitude +1 scales flux by 10^-0.4");

        RenderSettings smaller = settings;
        smaller.LegacyPixelSigma = 1.25F;
        targets.Clear(rig.Context.Get());
        Expect(backend->Render(catalog, smaller, frame).HasValue(), "smaller sigma render success");
        (void)targets.Scene.ReadScene(rig.Context.Get(), pixels);
        const double smallSigmaInt = SumSceneR(pixels);
        Expect(std::abs(smallSigmaInt - intR) < intR * 0.05, "integrated flux preserved when sigma halves (within discretization)");
        const float centerAfter = pixels[(H / 2) * W + W / 2].R;
        Expect(centerAfter > peakR * 3.0F, "smaller sigma concentrates peak brightness");

        renderer.Shutdown();
    }

    void TestColorFadeBackgroundAndMotionBlend(Rig& rig)
    {
        ++g_cases;
        constexpr UINT W = 64, H = 64;
        RenderTargets targets;
        Expect(targets.Init(rig.Device.Get(), W, H, DXGI_FORMAT_D32_FLOAT, DXGI_FORMAT_D32_FLOAT), "fade targets init");
        D3D11StarRenderer renderer;
        Expect(InitializeRenderer(renderer, rig.Device.Get(), rig.Context.Get()), "fade renderer init");

        const Catalog catalog = MakeCatalog({MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 1.0F, Color3{0.8F, 1.2F, 0.4F})});
        RenderSettings settings{};
        settings.LegacyPixelSigma = 2.0F;
        settings.Exposure = 2.0F;
        EngineFrame frame = MakeFrame(W, H, targets);
        frame.SkyColorFade = {0.5F, 0.25F, 1.0F, 0.5F};
        targets.Clear(rig.Context.Get(), 0.125F);

        Expect(renderer.Render(catalog, settings, frame).HasValue(), "fade render success");
        std::vector<Pixel3> pixels;
        (void)targets.Scene.ReadScene(rig.Context.Get(), pixels);
        const float bgR = 0.125F;
        Expect(std::abs(pixels[0].R - bgR) < 0.002F && std::abs(pixels[W * H - 1].R - bgR) < 0.002F,
            "additive background preserved outside footprint (no clear)");

        const float centerX = static_cast<float>(W) * 0.5F, centerY = static_cast<float>(H) * 0.5F;
        const float sigma = 2.0F, sigmaSq = sigma * sigma;
        const float fluxExp = std::pow(10.0F, -0.4F) * 4.0F;
        const Pixel3& centerSample = pixels[(H / 2) * W + W / 2];
        const float dx = (static_cast<float>(W / 2) + 0.5F) - centerX;
        const float dy = (static_cast<float>(H / 2) + 0.5F) - centerY;
        const float falloff = std::exp(-0.5F * (dx * dx + dy * dy) / sigmaSq);
        const float alpha = std::clamp(falloff * 0.5F, 0.0F, 1.0F);
        const float expectedBlendedR = bgR + ((0.8F * 0.5F) * fluxExp / (2.0F * 3.14159265F * sigmaSq)) * alpha;
        const float expectedBlendedG = bgR + ((1.2F * 0.25F) * fluxExp / (2.0F * 3.14159265F * sigmaSq)) * alpha;
        Expect(std::abs(centerSample.R - expectedBlendedR) < 0.02F && std::abs(centerSample.G - expectedBlendedG) < 0.01F,
            "SRC_ALPHA+ONE multiplies ColorPeak by saturate(falloff*fadeAlpha) with fadeRGB");

        RenderSettings angular = settings;
        angular.SizeMode = StarSizeMode::Angular;
        angular.AngularSigma = 2.0F;
        EngineFrame narrowFov = MakeFrame(W, H, targets, 0.025F);
        const float invTan = InvTanHalfFovCpu(narrowFov.CurrentViewProjection);
        const float expectedSigma = ExpectedSigmaPx(angular, invTan, static_cast<float>(H));
        Expect(expectedSigma > 1.0F && expectedSigma < 10.0F, "angular sigma in unclamped test range");
        targets.Clear(rig.Context.Get(), 0.0F);
        Expect(renderer.Render(catalog, angular, narrowFov).HasValue(), "angular sigma render success");
        (void)targets.Scene.ReadScene(rig.Context.Get(), pixels);
        const auto centroid = BrightnessCentroid(pixels, W, H);
        Expect(std::abs(centroid[0] - (static_cast<float>(W) * 0.5F - 0.5F)) < 0.2F, "angular sigma star stays centered");

        const ClipPosition angClip = ClipStridedCpu(Vector3{0.0F, 0.0F, 1.0F}, narrowFov.CurrentViewProjection);
        const float angCx = (angClip.X / angClip.W * 0.5F + 0.5F) * W;
        const float angCy = (0.5F - (angClip.Y / angClip.W) * 0.5F) * H;
        const float angSigmaSq = expectedSigma * expectedSigma;
        const float angPeak = (catalog.Stars[0].Color.R * narrowFov.SkyColorFade[0] * std::pow(10.0F, -0.4F * catalog.Stars[0].ApparentMagnitude) * std::exp2(angular.Exposure))
            / (2.0F * 3.14159265F * angSigmaSq);
        float maxAngErr = 0.0F;
        for (UINT y = 0; y < H; ++y)
        {
            for (UINT x = 0; x < W; ++x)
            {
                const float adx = (static_cast<float>(x) + 0.5F) - angCx;
                const float ady = (static_cast<float>(y) + 0.5F) - angCy;
                const float afalloff = std::exp(-0.5F * (adx * adx + ady * ady) / angSigmaSq);
                const float aalpha = std::clamp(afalloff * narrowFov.SkyColorFade[3], 0.0F, 1.0F);
                const float expR = angPeak * aalpha;
                maxAngErr = std::max(maxAngErr, std::abs(pixels[static_cast<std::size_t>(y) * W + x].R - expR) / std::max(angPeak, 1e-5F));
            }
        }
        std::printf("ANGULAR_SIGMA sigmaPx=%.4f maxRelErr=%.4f\n", static_cast<double>(expectedSigma), static_cast<double>(maxAngErr));
        Expect(maxAngErr < 0.06F, "unclamped angular sigma PSF profile matches CPU formula");

        renderer.Shutdown();
    }

    void TestCloudTransmittance(Rig& rig)
    {
        ++g_cases;
        constexpr UINT W = 64, H = 64;
        RenderTargets targets;
        Expect(targets.Init(rig.Device.Get(), W, H, DXGI_FORMAT_D32_FLOAT, DXGI_FORMAT_D32_FLOAT), "cloud targets init");
        D3D11StarRenderer renderer;
        Expect(InitializeRenderer(renderer, rig.Device.Get(), rig.Context.Get()), "cloud renderer init");
        const Catalog catalog = MakeCatalog({MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 1.0F, Color3{1.0F, 0.8F, 0.6F})});
        RenderSettings settings{};
        settings.SizeMode = StarSizeMode::Legacy;
        settings.LegacyPixelSigma = 2.0F;
        settings.Exposure = 3.0F;
        EngineFrame frame = MakeFrame(W, H, targets);

        targets.Clear(rig.Context.Get(), 0.125F);
        Expect(renderer.Render(catalog, settings, frame).HasValue(), "cloud baseline render");
        std::vector<Pixel3> baseline, actual;
        std::vector<std::array<float, 2>> baselineMotion, actualMotion;
        Expect(targets.Scene.ReadScene(rig.Context.Get(), baseline), "cloud baseline readback");
        Expect(targets.Motion.ReadMotion(rig.Context.Get(), baselineMotion), "cloud baseline motion readback");

        const auto makeMask = [&](UINT width, UINT height, const std::vector<std::uint8_t>& bytes, ComPtr<ID3D11Texture2D>& texture, ComPtr<ID3D11ShaderResourceView>& srv)
        {
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = width;
            desc.Height = height;
            desc.MipLevels = 1;
            desc.ArraySize = 1;
            desc.Format = DXGI_FORMAT_R8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            D3D11_SUBRESOURCE_DATA initial{};
            initial.pSysMem = bytes.data();
            initial.SysMemPitch = width;
            return SUCCEEDED(rig.Device->CreateTexture2D(&desc, &initial, texture.GetAddressOf()))
                && SUCCEEDED(rig.Device->CreateShaderResourceView(texture.Get(), nullptr, srv.GetAddressOf()));
        };

        ComPtr<ID3D11Texture2D> maskTexture;
        ComPtr<ID3D11ShaderResourceView> maskSrv;
        std::vector<std::uint8_t> maskBytes(W * H, 128);
        Expect(makeMask(W, H, maskBytes, maskTexture, maskSrv), "half cloud mask created");
        frame.CloudTransmittance.Srv = maskSrv.Get();
        frame.CloudTransmittance.IsValid = true;
        targets.Clear(rig.Context.Get(), 0.125F);
        Expect(renderer.Render(catalog, settings, frame).HasValue(), "half cloud render");
        Expect(targets.Scene.ReadScene(rig.Context.Get(), actual), "half cloud readback");
        Expect(targets.Motion.ReadMotion(rig.Context.Get(), actualMotion), "half cloud motion readback");
        const double baselineEmission = static_cast<double>(SumSceneR(baseline)) - 0.125 * W * H;
        const double halfEmission = static_cast<double>(SumSceneR(actual)) - 0.125 * W * H;
        Expect(std::abs(halfEmission / baselineEmission - 128.0 / 255.0) < 0.025,
            "half transmittance halves additive star emission");
        float maxMotionDelta = 0.0F;
        for (std::size_t i = 0; i < baselineMotion.size(); ++i)
        {
            maxMotionDelta = (std::max)(maxMotionDelta,
                (std::max)(std::abs(baselineMotion[i][0] - actualMotion[i][0]),
                    std::abs(baselineMotion[i][1] - actualMotion[i][1])));
        }
        Expect(maxMotionDelta < 0.0005F, "cloud attenuation preserves star motion vectors");

        std::fill(maskBytes.begin(), maskBytes.end(), 0);
        maskTexture.Reset();
        maskSrv.Reset();
        Expect(makeMask(W, H, maskBytes, maskTexture, maskSrv), "opaque cloud mask created");
        frame.CloudTransmittance.Srv = maskSrv.Get();
        targets.Clear(rig.Context.Get(), 0.125F);
        Expect(renderer.Render(catalog, settings, frame).HasValue(), "opaque cloud render");
        Expect(targets.Scene.ReadScene(rig.Context.Get(), actual), "opaque cloud readback");
        float maxBackgroundDelta = 0.0F;
        for (const auto& pixel : actual)
        {
            maxBackgroundDelta = (std::max)(maxBackgroundDelta, std::abs(pixel.R - 0.125F));
        }
        Expect(maxBackgroundDelta < 0.0001F, "opaque clouds suppress all star emission without clearing background");

        constexpr UINT MW = 128, MH = 128;
        std::vector<std::uint8_t> activeBytes(MW * MH, 0);
        for (UINT y = 0; y < H; ++y)
        {
            std::fill_n(activeBytes.begin() + static_cast<std::size_t>(y) * MW, W, 255);
        }
        maskTexture.Reset();
        maskSrv.Reset();
        Expect(makeMask(MW, MH, activeBytes, maskTexture, maskSrv), "active rectangle cloud mask created");
        frame.CloudTransmittance.Srv = maskSrv.Get();
        frame.CloudTransmittance.UvScaleX = 0.5F;
        frame.CloudTransmittance.UvScaleY = 0.5F;
        targets.Clear(rig.Context.Get(), 0.125F);
        Expect(renderer.Render(catalog, settings, frame).HasValue(), "active rectangle cloud render");
        Expect(targets.Scene.ReadScene(rig.Context.Get(), actual), "active rectangle cloud readback");
        float maxActiveDelta = 0.0F;
        for (std::size_t i = 0; i < baseline.size(); ++i)
        {
            maxActiveDelta = (std::max)(maxActiveDelta, std::abs(baseline[i].R - actual[i].R));
        }
        Expect(maxActiveDelta < 0.002F, "output UVs sample only the active render rectangle");

        renderer.Shutdown();
    }

    void TestEmptyCatalogAndUploadOnlyOnChange(Rig& rig)
    {
        ++g_cases;
        constexpr UINT W = 64, H = 64;
        RenderTargets targets;
        Expect(targets.Init(rig.Device.Get(), W, H, DXGI_FORMAT_D32_FLOAT, DXGI_FORMAT_D32_FLOAT), "empty targets init");
        D3D11StarRenderer renderer;
        Expect(InitializeRenderer(renderer, rig.Device.Get(), rig.Context.Get()), "empty renderer init");

        const Catalog nonEmpty = MakeCatalog({MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 2.0F, Color3{1.0F, 1.0F, 1.0F})});
        const Catalog empty = MakeCatalog({});
        RenderSettings settings{};
        EngineFrame frame = MakeFrame(W, H, targets);
        IRenderBackend& backend = renderer;

        Expect(backend.UploadCatalog(nonEmpty).HasValue(), "explicit upload non-empty");
        targets.Clear(rig.Context.Get(), 0.2F);
        const auto first = backend.Render(nonEmpty, settings, frame);
        Expect(first.HasValue() && !first.Value().UploadedCatalogThisCall && first.Value().DidDraw, "unchanged catalog after UploadCatalog not re-uploaded");
        std::vector<Pixel3> beforeEmpty;
        (void)targets.Scene.ReadScene(rig.Context.Get(), beforeEmpty);
        Expect(SumSceneR(beforeEmpty) > 100.0F, "non-empty draw added stars over background");

        targets.Clear(rig.Context.Get(), 0.2F);
        Expect(backend.Render(empty, settings, frame).HasValue(), "Render auto-uploads changed empty catalog");
        const auto emptyRes = backend.Render(empty, settings, frame);
        Expect(emptyRes.HasValue() && !emptyRes.Value().DidDraw && emptyRes.Value().DrawnInstanceCount == 0
            && emptyRes.Value().CatalogStarCount == 0 && !emptyRes.Value().UploadedCatalogThisCall,
            "valid empty catalog succeeds with zero draw and zero count");

        std::vector<Pixel3> afterEmpty;
        (void)targets.Scene.ReadScene(rig.Context.Get(), afterEmpty);
        bool backgroundUnchanged = true;
        for (const auto& p : afterEmpty)
        {
            if (std::abs(p.R - 0.2F) > 0.002F) backgroundUnchanged = false;
        }
        Expect(backgroundUnchanged, "empty catalog does not clear scene and suppresses vanilla with Success");

        Expect(backend.Render(nonEmpty, settings, frame).HasValue(), "re-upload non-empty after empty works");
        (void)targets.Scene.ReadScene(rig.Context.Get(), afterEmpty);
        Expect(SumSceneR(afterEmpty) > 50.0F, "non-empty catalog renders again after empty release");

        const auto stats = backend.ReadStatistics();
        Expect(stats.CatalogStarCount == 1 && stats.VisibleStarCountValid == false && stats.StarSplatGpuTimeValid == false
            && stats.HookCpuTimeValid == false && stats.DeviceLost == false && stats.TargetDimensionsValid,
            "ReadStatistics validity flags and counts correct");

        renderer.Shutdown();
    }

}

namespace
{
    struct MotionCaseParams
    {
        const char* Name;
        Mat4 CurrentVp;
        Mat4 PreviousVp;
        SkyTransformSnapshot CurrentSky;
        SkyTransformSnapshot PreviousSky;
    };

    void RunOneMotionCase(Rig& rig, D3D11StarRenderer& renderer, const MotionCaseParams& p, const Catalog& catalog, const RenderSettings& settings)
    {
        constexpr UINT W = 64, H = 64;
        RenderTargets targets;
        Expect(targets.Init(rig.Device.Get(), W, H, DXGI_FORMAT_D32_FLOAT, DXGI_FORMAT_D32_FLOAT), "motion targets init");
        EngineFrame frame = MakeFrame(W, H, targets);
        frame.CurrentViewProjection = p.CurrentVp;
        frame.PreviousViewProjection = p.PreviousVp;
        frame.CurrentSkyTransform = p.CurrentSky;
        frame.PreviousSkyTransform = p.PreviousSky;
        targets.Clear(rig.Context.Get());

        const Result<RenderMetrics> rr = renderer.Render(catalog, settings, frame);
        Expect(rr.HasValue(), p.Name);

        std::vector<Pixel3> scene;
        std::vector<std::array<float, 2>> motion;
        Expect(targets.Scene.ReadScene(rig.Context.Get(), scene) && targets.Motion.ReadMotion(rig.Context.Get(), motion),
            "motion readbacks succeeded");
        Expect(SumSceneR(scene) > 0.3F, "star rendered scene in motion case");

        const Vector3 dir = RotateCatalogDirection(catalog.Stars[0].Direction, catalog.Metadata.Rotation);
        const Vector3 currWorld = ApplySkyCpu(dir, frame.CurrentSkyTransform);
        const Vector3 prevWorld = ApplySkyCpu(dir, frame.PreviousSkyTransform);
        const ClipPosition currClip = ClipStridedCpu(currWorld, frame.CurrentViewProjection);
        const ClipPosition prevClip = ClipStridedCpu(prevWorld, frame.PreviousViewProjection);
        const MotionVectorResult mv = ComputeMotionVector(currClip, prevClip);

        const float invTan = InvTanHalfFovCpu(frame.CurrentViewProjection);
        const float sigma = ExpectedSigmaPx(settings, invTan, static_cast<float>(H));
        const float sigmaSq = sigma * sigma;
        const float cx = (currClip.X / currClip.W * 0.5F + 0.5F) * W;
        const float cy = (0.5F - (currClip.Y / currClip.W) * 0.5F) * H;

        float maxAbsMotion = 0.0F;
        float maxErr = 0.0F;
        std::size_t checkedPixels = 0;
        for (UINT y = 0; y < H; ++y)
        {
            for (UINT x = 0; x < W; ++x)
            {
                const auto& m = motion[static_cast<std::size_t>(y) * W + x];
                maxAbsMotion = std::max(maxAbsMotion, std::max(std::abs(m[0]), std::abs(m[1])));
                const float dx = (static_cast<float>(x) + 0.5F) - cx;
                const float dy = (static_cast<float>(y) + 0.5F) - cy;
                const float falloff = std::exp(-0.5F * (dx * dx + dy * dy) / sigmaSq);
                const float alpha = std::clamp(falloff * frame.SkyColorFade[3], 0.0F, 1.0F);
                if (alpha > 0.25F)
                {
                    const float expectedX = mv.IsValid ? mv.X * alpha : 0.0F;
                    const float expectedY = mv.IsValid ? mv.Y * alpha : 0.0F;
                    const float errX = std::abs(m[0] - expectedX);
                    const float errY = std::abs(m[1] - expectedY);
                    const float tolX = 0.0025F + 0.04F * std::abs(expectedX);
                    const float tolY = 0.0025F + 0.04F * std::abs(expectedY);
                    maxErr = std::max(maxErr, std::max(errX / tolX, errY / tolY));
                    ++checkedPixels;
                }
            }
        }
        std::printf("MOTION_CASE %s cpuValid=%d mvX=%.5f mvY=%.5f maxAbsMotion=%.5f pixels=%zu errTolRatio=%.3f\n",
            p.Name, mv.IsValid ? 1 : 0, static_cast<double>(mv.X), static_cast<double>(mv.Y),
            static_cast<double>(maxAbsMotion), checkedPixels, static_cast<double>(maxErr));
        Expect(checkedPixels >= 4, "motion center pixels verified");
        Expect(maxErr <= 1.0F, "motion matches CPU ComputeMotionVector with alpha weighting");
        if (!mv.IsValid || (std::abs(mv.X) < 1e-6F && std::abs(mv.Y) < 1e-6F))
        {
            Expect(maxAbsMotion < 0.0025F, "expected zero motion when identity or invalid previous W");
        }
    }

    void TestMotionVectors(Rig& rig)
    {
        ++g_cases;
        D3D11StarRenderer renderer;
        Expect(InitializeRenderer(renderer, rig.Device.Get(), rig.Context.Get()), "motion renderer init");
        const Catalog catalog = MakeCatalog({MakeStar(1, MakeUnit(0.12F, 0.04F, 1.0F), 1.5F, Color3{1.0F, 1.0F, 1.0F})});
        RenderSettings settings{};
        settings.SizeMode = StarSizeMode::Legacy;
        settings.LegacyPixelSigma = 2.5F;
        settings.Exposure = 2.0F;

        SkyTransformSnapshot identSky;
        SetIdentityRotation(identSky);
        const Mat4 baseVp = MakeViewProj(1.0F, 1.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F);

        std::vector<MotionCaseParams> cases;
        cases.push_back(MotionCaseParams{"identity", baseVp, baseVp, identSky, identSky});
        cases.push_back(MotionCaseParams{"camera_yaw", baseVp, MakeViewProj(1.0F, 1.0F, -0.18F, 0.0F, 0.0F, 0.0F, 0.0F), identSky, identSky});
        cases.push_back(MotionCaseParams{"camera_pitch", baseVp, MakeViewProj(1.0F, 1.0F, 0.0F, 0.14F, 0.0F, 0.0F, 0.0F), identSky, identSky});
        SkyTransformSnapshot rotatedSky;
        SetRotationRowsZ(rotatedSky, 0.16F);
        cases.push_back(MotionCaseParams{"sky_only_rotation", baseVp, baseVp, rotatedSky, identSky});

        Mat4 behindPrev = baseVp;
        behindPrev[3] = -0.2F;
        behindPrev[7] = -0.1F;
        behindPrev[11] = -1.0F;
        behindPrev[15] = -1.0F;
        cases.push_back(MotionCaseParams{"previous_behind_camera", baseVp, behindPrev, identSky, identSky});

        cases.push_back(MotionCaseParams{
            "previous_offscreen",
            baseVp,
            MakeViewProj(1.0F, 1.0F, -1.15F, 0.2F, 50.0F, -80.0F, 300.0F),
            identSky, identSky});

        for (const auto& c : cases)
        {
            RunOneMotionCase(rig, renderer, c, catalog, settings);
        }
        renderer.Shutdown();
    }

    void TestDepthBehavior(Rig& rig)
    {
        ++g_cases;
        constexpr UINT W = 64, H = 64;
        RenderTargets targets;
        Expect(targets.Init(rig.Device.Get(), W, H, DXGI_FORMAT_D32_FLOAT, DXGI_FORMAT_D32_FLOAT), "D32 targets init");
        D3D11StarRenderer renderer;
        Expect(InitializeRenderer(renderer, rig.Device.Get(), rig.Context.Get()), "depth renderer init");
        const Catalog catalog = MakeCatalog({MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 1.0F, Color3{1.0F, 1.0F, 1.0F})});
        RenderSettings settings{};
        settings.LegacyPixelSigma = 2.0F;
        EngineFrame frame = MakeFrame(W, H, targets);

        const std::array<float, 3> depths{1.0F, 0.999F, 0.5F};
        for (const float d : depths)
        {
            targets.Clear(rig.Context.Get(), 0.0F, d);
            std::vector<std::byte> depthBefore, depthAfter;
            const bool readBefore = targets.Depth.ReadDepthBytes(rig.Context.Get(), depthBefore);
            const auto rr = renderer.Render(catalog, settings, frame);
            const bool readAfter = targets.Depth.ReadDepthBytes(rig.Context.Get(), depthAfter);
            std::vector<Pixel3> scene;
            (void)targets.Scene.ReadScene(rig.Context.Get(), scene);
            const float center = scene[(H / 2) * W + W / 2].R;
            std::printf("DEPTH_D32 clear=%.3f centerScene=%.5f bytesEqual=%d readOk=%d\n",
                static_cast<double>(d), static_cast<double>(center), depthBefore == depthAfter ? 1 : 0, (readBefore && readAfter) ? 1 : 0);
            Expect(rr.HasValue() && readBefore && readAfter, "D32 render and depth readback success");
            Expect(depthBefore == depthAfter && depthBefore.size() == static_cast<std::size_t>(W) * H * 4,
                "D32 depth bytes unchanged after render");
            if (d == 1.0F)
            {
                Expect(center > 0.05F, "cleared depth 1.0 passes LESS_EQUAL quad depth 1.0");
            }
            else
            {
                Expect(center < 1e-5F, "depth 0.999/0.5 occludes quad depth 1.0");
            }
        }

        RenderTargets d24;
        Expect(d24.Init(rig.Device.Get(), W, H, DXGI_FORMAT_R24G8_TYPELESS, DXGI_FORMAT_D24_UNORM_S8_UINT), "D24S8 targets init");
        EngineFrame frame24 = MakeFrame(W, H, d24);
        int d24BytesVerified = 0;
        for (const float d : depths)
        {
            d24.Clear(rig.Context.Get(), 0.0F, d);
            std::vector<std::byte> beforeBytes, afterBytes;
            d24.Depth.ReadDepthBytes(rig.Context.Get(), beforeBytes);
            const auto rr = renderer.Render(catalog, settings, frame24);
            d24.Depth.ReadDepthBytes(rig.Context.Get(), afterBytes);
            std::vector<Pixel3> scene;
            (void)d24.Scene.ReadScene(rig.Context.Get(), scene);
            const float center = scene[(H / 2) * W + W / 2].R;
            std::printf("DEPTH_D24S8 clear=%.3f centerScene=%.5f bytesEqual=%d sizeBefore=%zu\n",
                static_cast<double>(d), static_cast<double>(center), beforeBytes == afterBytes ? 1 : 0, beforeBytes.size());
            Expect(rr.HasValue(), "D24S8 render success");
            if (d == 1.0F) Expect(center > 0.05F, "D24S8 cleared 1.0 renders");
            else Expect(center < 1e-5F, "D24S8 0.999/0.5 occludes");
            if (beforeBytes.size() == static_cast<std::size_t>(W) * H * 4 && beforeBytes == afterBytes)
            {
                ++d24BytesVerified;
            }
        }
        std::printf("D24S8_BYTE_UNCHANGED_VERIFIED=%d/3\n", d24BytesVerified);
        Expect(d24BytesVerified == 3, "D24S8 depth bytes unchanged readback verified on all 3 cases");

        renderer.Shutdown();
    }

    void TestMatrixPackingFovAndPoison(Rig& rig)
    {
        ++g_cases;
        constexpr UINT W = 128, H = 128;
        RenderTargets targets;
        Expect(targets.Init(rig.Device.Get(), W, H, DXGI_FORMAT_D32_FLOAT, DXGI_FORMAT_D32_FLOAT), "matrix targets init");
        D3D11StarRenderer renderer;
        Expect(InitializeRenderer(renderer, rig.Device.Get(), rig.Context.Get()), "matrix renderer init");

        const Catalog catalog = MakeCatalog(
            {MakeStar(1, Vector3{-0.50077523F, 0.26751865F, 0.82319982F}, 1.0F, Color3{0.7F, 0.9F, 1.1F})},
            EulerDegrees{25.0F, 40.0F, 12.0F});
        RenderSettings settings{};
        settings.SizeMode = StarSizeMode::Legacy;
        settings.LegacyPixelSigma = 2.0F;
        settings.Exposure = 2.0F;

        Mat4 vp = MakeViewProj(0.9F, 1.0F, 0.1F, 0.05F, 140.0F, -90.0F, 650.0F, 0.12F);
        vp[8] += 0.03F;

        EngineFrame frame = MakeFrame(W, H, targets);
        frame.CurrentViewProjection = vp;
        frame.PreviousViewProjection = MakeViewProj(0.95F, static_cast<float>(W) / static_cast<float>(H), -0.08F, 0.05F, 150.0F, -85.0F, 640.0F, 0.19F);
        SetRotationRowsZ(frame.CurrentSkyTransform, 0.21F);
        SetRotationRowsZ(frame.PreviousSkyTransform, -0.13F);

        targets.Clear(rig.Context.Get());
        Expect(renderer.Render(catalog, settings, frame).HasValue(), "nonidentity matrix render success");
        std::vector<Pixel3> pixels, baseline;
        (void)targets.Scene.ReadScene(rig.Context.Get(), pixels);
        baseline = pixels;

        const Vector3 rotatedDir = RotateCatalogDirection(catalog.Stars[0].Direction, catalog.Metadata.Rotation);
        const Vector3 skyDir = ApplySkyCpu(rotatedDir, frame.CurrentSkyTransform);
        const ClipPosition clip = ClipStridedCpu(skyDir, vp);
        const float expectedCx = (clip.X / clip.W * 0.5F + 0.5F) * W;
        const float expectedCy = (0.5F - (clip.Y / clip.W) * 0.5F) * H;
        const auto centroid = BrightnessCentroid(pixels, W, H);
        const ClipPosition transformPointClip = TransformPoint(skyDir, vp);
        const float wrongCx = (transformPointClip.X / transformPointClip.W * 0.5F + 0.5F) * W;
        std::printf("PACKING expectedCenter=(%.3f,%.3f) measuredCenterPx=(%.3f,%.3f) transformPointX=%.3f\n",
            static_cast<double>(expectedCx), static_cast<double>(expectedCy),
            static_cast<double>(centroid[0] + 0.5F), static_cast<double>(centroid[1] + 0.5F), static_cast<double>(wrongCx));
        Expect(std::abs((centroid[0] + 0.5F) - expectedCx) < 0.2F && std::abs((centroid[1] + 0.5F) - expectedCy) < 0.2F,
            "strided nonidentity matrix packing matches GPU position");
        Expect(std::abs(wrongCx - expectedCx) > 2.0F, "test matrix distinguishes strided from TransformPoint");

        targets.Clear(rig.Context.Get());
        frame.CurrentViewProjection = MakeViewProj(0.03F, 1.6F, 0.02F, 0.01F, 0.0F, 0.0F, 0.0F, 0.2F);
        frame.PreviousViewProjection = frame.CurrentViewProjection;
        SetIdentityRotation(frame.CurrentSkyTransform);
        SetIdentityRotation(frame.PreviousSkyTransform);
        const Catalog simpleCatalog = MakeCatalog({MakeStar(2, Vector3{0.0F, 0.0F, 1.0F}, 1.0F, Color3{1.0F, 0.6F, 0.3F})});
        RenderSettings angular = settings;
        angular.SizeMode = StarSizeMode::Angular;
        angular.AngularSigma = 2.0F;
        Expect(renderer.Render(simpleCatalog, angular, frame).HasValue(), "asymmetric FOV render success");
        (void)targets.Scene.ReadScene(rig.Context.Get(), pixels);
        const float invTanAsym = InvTanHalfFovCpu(frame.CurrentViewProjection);
        const float expectedAsymSigma = ExpectedSigmaPx(angular, invTanAsym, static_cast<float>(H));
        Expect(std::abs(invTanAsym - 1.0F / std::tan(0.015F)) / (1.0F / std::tan(0.015F)) < 1e-3F,
            "InvTanHalfFovY recovers perpendicular scale despite skew/aspect");
        const ClipPosition asymClip = ClipStridedCpu(Vector3{0.0F, 0.0F, 1.0F}, frame.CurrentViewProjection);
        const float asymCx = (asymClip.X / asymClip.W * 0.5F + 0.5F) * W;
        const float asymCy = (0.5F - (asymClip.Y / asymClip.W) * 0.5F) * H;
        float maxAsymErr = 0.0F;
        const float peakAsym = (1.0F * std::pow(10.0F, -0.4F) * std::exp2(settings.Exposure)) / (2.0F * 3.14159265F * expectedAsymSigma * expectedAsymSigma);
        for (UINT y = 0; y < H; ++y)
        {
            for (UINT x = 0; x < W; ++x)
            {
                const float dx = (static_cast<float>(x) + 0.5F) - asymCx;
                const float dy = (static_cast<float>(y) + 0.5F) - asymCy;
                const float falloff = std::exp(-0.5F * (dx * dx + dy * dy) / (expectedAsymSigma * expectedAsymSigma));
                const float expR = peakAsym * std::clamp(falloff, 0.0F, 1.0F);
                maxAsymErr = std::max(maxAsymErr, std::abs(pixels[static_cast<std::size_t>(y) * W + x].R - expR) / std::max(peakAsym, 1e-5F));
            }
        }
        std::printf("ASYM_FOV sigmaPx=%.4f maxRelErr=%.4f\n", static_cast<double>(expectedAsymSigma), static_cast<double>(maxAsymErr));
        Expect(maxAsymErr < 0.06F, "asymmetric FOV sigma matches CPU PSF profile");

        frame = MakeFrame(W, H, targets);
        SetRotationRowsZ(frame.CurrentSkyTransform, 0.17F);
        SetRotationRowsZ(frame.PreviousSkyTransform, -0.09F);
        frame.CurrentViewProjection = MakeViewProj(0.9F, 1.0F, 0.07F, -0.03F, 100.0F, 50.0F, 300.0F);
        frame.PreviousViewProjection = MakeViewProj(0.9F, 1.0F, 0.05F, -0.02F, 110.0F, 55.0F, 320.0F);
        targets.Clear(rig.Context.Get());
        Expect(renderer.Render(simpleCatalog, settings, frame).HasValue(), "baseline render before poison");
        (void)targets.Scene.ReadScene(rig.Context.Get(), baseline);
        std::vector<std::array<float, 2>> baselineMotion, poisonedMotion;
        (void)targets.Motion.ReadMotion(rig.Context.Get(), baselineMotion);

        EngineFrame poison = frame;
        poison.CurrentSkyTransform.RotationRows[0][3] = std::numeric_limits<float>::quiet_NaN();
        poison.CurrentSkyTransform.RotationRows[1][3] = std::numeric_limits<float>::infinity();
        poison.CurrentSkyTransform.RotationRows[2][3] = -std::numeric_limits<float>::infinity();
        poison.PreviousSkyTransform.RotationRows[0][3] = -std::numeric_limits<float>::infinity();
        poison.PreviousSkyTransform.RotationRows[1][3] = std::numeric_limits<float>::quiet_NaN();
        poison.PreviousSkyTransform.RotationRows[2][3] = std::numeric_limits<float>::infinity();
        poison.CurrentSkyTransform.Translation = {1e30F, -1e30F, 8e29F};
        poison.PreviousSkyTransform.Translation = {-9e29F, 7e29F, 1e30F};
        poison.CurrentSkyTransform.Scale = 1e30F;
        poison.PreviousSkyTransform.Scale = std::numeric_limits<float>::quiet_NaN();
        poison.CurrentViewProjection[12] = 1e28F;
        poison.CurrentViewProjection[13] = -1e28F;
        poison.CurrentViewProjection[14] = 5e27F;
        poison.PreviousViewProjection[12] = -2e28F;
        poison.PreviousViewProjection[13] = 3e28F;
        poison.PreviousViewProjection[14] = -1e28F;

        targets.Clear(rig.Context.Get());
        const auto poisonRender = renderer.Render(simpleCatalog, settings, poison);
        Expect(poisonRender.HasValue(), "poisoned row .w / huge translation / NaN scale ignored and succeeds");
        (void)targets.Scene.ReadScene(rig.Context.Get(), pixels);
        (void)targets.Motion.ReadMotion(rig.Context.Get(), poisonedMotion);
        float maxSceneDiff = 0.0F, maxMotionDiff = 0.0F;
        for (std::size_t i = 0; i < baseline.size(); ++i)
        {
            maxSceneDiff = std::max(maxSceneDiff, std::abs(pixels[i].R - baseline[i].R));
        }
        for (std::size_t i = 0; i < baselineMotion.size(); ++i)
        {
            maxMotionDiff = std::max(maxMotionDiff, std::abs(poisonedMotion[i][0] - baselineMotion[i][0]));
        }
        std::printf("POISON maxSceneDiff=%.6f maxMotionDiff=%.6f\n", static_cast<double>(maxSceneDiff), static_cast<double>(maxMotionDiff));
        Expect(maxSceneDiff < 0.005F && maxMotionDiff < 0.002F, "poisoned .w, translation, scale produce identical scene and motion");

        const std::array<int, 5> badTargets{0, 1, 2, 3, 4};
        for (const int idx : badTargets)
        {
            EngineFrame bad = frame;
            if (idx == 0) bad.CurrentViewProjection[0] = std::numeric_limits<float>::quiet_NaN();
            if (idx == 1) bad.PreviousViewProjection[7] = std::numeric_limits<float>::infinity();
            if (idx == 2) bad.CurrentSkyTransform.RotationRows[0][0] = std::numeric_limits<float>::quiet_NaN();
            if (idx == 3) bad.PreviousSkyTransform.RotationRows[2][1] = std::numeric_limits<float>::infinity();
            if (idx == 4) bad.SkyColorFade[1] = std::numeric_limits<float>::quiet_NaN();
            targets.Clear(rig.Context.Get(), 0.3F);
            std::vector<Pixel3> beforeScene, afterScene;
            Expect(targets.Scene.ReadScene(rig.Context.Get(), beforeScene), "pre-render scene read");
            const auto rr = renderer.Render(simpleCatalog, settings, bad);
            (void)targets.Scene.ReadScene(rig.Context.Get(), afterScene);
            const bool keptBg = beforeScene.size() == afterScene.size()
                && std::memcmp(beforeScene.data(), afterScene.data(), beforeScene.size() * sizeof(Pixel3)) == 0;
            Expect(rr.HasError(), "nonfinite matrix/sky/fade rejected");
            std::printf("NONFINITE_REJECT idx=%d failed=%d exactBgUnchanged=%d\n", idx, rr.HasError() ? 1 : 0, keptBg ? 1 : 0);
            Expect(keptBg, "nonfinite rejection leaves target unchanged");
        }

        EngineFrame behind = frame;
        behind.CurrentViewProjection = MakeViewProj(1.0F, 1.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F);
        const Catalog behindCat = MakeCatalog({MakeStar(3, Vector3{0.0F, 0.0F, -1.0F}, 1.0F, Color3{1.0F, 1.0F, 1.0F})});
        targets.Clear(rig.Context.Get());
        Expect(renderer.Render(behindCat, settings, behind).HasValue(), "behind-camera Render call succeeds with culled star");
        (void)targets.Scene.ReadScene(rig.Context.Get(), pixels);
        Expect(SumSceneR(pixels) < 1e-3F, "behind-camera star culled (nonpositive W)");

        const Catalog offCat = MakeCatalog({MakeStar(4, MakeUnit(8.0F, 0.0F, 1.0F), 1.0F, Color3{1.0F, 1.0F, 1.0F})});
        targets.Clear(rig.Context.Get());
        Expect(renderer.Render(offCat, settings, behind).HasValue(), "offscreen Render call succeeds with culled star");
        (void)targets.Scene.ReadScene(rig.Context.Get(), pixels);
        Expect(SumSceneR(pixels) < 1e-3F, "current offscreen star culled");

        renderer.Shutdown();
    }

    ID3D11InputLayout* CreateDummyLayout(ID3D11Device* device, const void* vsBytes, SIZE_T vsSize)
    {
        D3D11_INPUT_ELEMENT_DESC elems[2]{
            {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0}};
        ID3D11InputLayout* layout = nullptr;
        if (FAILED(device->CreateInputLayout(elems, 2, vsBytes, vsSize, &layout))) return nullptr;
        return layout;
    }

    void TestFullStateRestoreAndRefcounts(Rig& rig)
    {
        ++g_cases;
        constexpr UINT W = 64, H = 64;
        RenderTargets frameTargets, otherTargets;
        Expect(frameTargets.Init(rig.Device.Get(), W, H, DXGI_FORMAT_D32_FLOAT, DXGI_FORMAT_D32_FLOAT), "state frame targets init");
        Expect(otherTargets.Init(rig.Device.Get(), W, H, DXGI_FORMAT_D32_FLOAT, DXGI_FORMAT_D32_FLOAT), "state other targets init");

        const char* vsClassSrc =
            "interface IVFoo { float4 Run(float3 p); };\n"
            "class VFoo1 : IVFoo { float4 Run(float3 p) { return float4(p.x + 1.0, p.y, p.z, 1.0); } };\n"
            "class VFoo2 : IVFoo { float4 Run(float3 p) { return float4(p.x + 2.0, p.y, p.z, 1.0); } };\n"
            "IVFoo g_vsFoos[2];\n"
            "cbuffer VsIdx { int g_vsIdx; };\n"
            "struct Vin { float3 p : POSITION; float2 uv : TEXCOORD0; };\n"
            "struct Vout { float4 p : SV_Position; float2 uv : TEXCOORD0; };\n"
            "Vout main(Vin i) { Vout o; o.p = g_vsFoos[g_vsIdx].Run(i.p); o.uv = i.uv; return o; }";
        const char* psClassSrc =
            "interface IPFoo { float4 Run(); };\n"
            "class PFoo1 : IPFoo { float4 Run() { return float4(0.125, 0.25, 0.375, 0.5); } };\n"
            "class PFoo2 : IPFoo { float4 Run() { return float4(0.5, 0.625, 0.75, 0.875); } };\n"
            "IPFoo g_psFoos[2];\n"
            "cbuffer PsIdx { int g_psIdx; };\n"
            "float4 main() : SV_Target { return g_psFoos[g_psIdx].Run(); }";
        const char* vsPlainSrc = "struct Vin { float3 p : POSITION; float2 uv : TEXCOORD0; }; float4 main(Vin i) : SV_Position { return float4(i.p, 1); }";

        ComPtr<ID3DBlob> vsBlob, psBlob, plainBlob;
        Expect(CompileBlob(vsClassSrc, "vs_5_0", D3DCOMPILE_SKIP_OPTIMIZATION, vsBlob.GetAddressOf()), "compile class VS");
        Expect(CompileBlob(psClassSrc, "ps_5_0", D3DCOMPILE_SKIP_OPTIMIZATION, psBlob.GetAddressOf()), "compile class PS");
        Expect(CompileBlob(vsPlainSrc, "vs_5_0", 0, plainBlob.GetAddressOf()), "compile plain VS");

        ComPtr<ID3D11ClassLinkage> vsLink, psLink;
        ComPtr<ID3D11VertexShader> vsClass;
        ComPtr<ID3D11PixelShader> psClass;
        ComPtr<ID3D11ClassInstance> vsCi[2], psCi[2];
        Expect(SUCCEEDED(rig.Device->CreateClassLinkage(vsLink.GetAddressOf())) && SUCCEEDED(rig.Device->CreateClassLinkage(psLink.GetAddressOf())), "class linkages created");
        Expect(SUCCEEDED(rig.Device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), vsLink.Get(), vsClass.GetAddressOf())), "class VS created");
        Expect(SUCCEEDED(rig.Device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), psLink.Get(), psClass.GetAddressOf())), "class PS created");
        for (int i = 0; i < 2; ++i)
        {
            const char* vn = i == 0 ? "VFoo1" : "VFoo2";
            const char* pn = i == 0 ? "PFoo1" : "PFoo2";
            Expect(SUCCEEDED(vsLink->CreateClassInstance(vn, 0, 0, 0, 0, vsCi[i].GetAddressOf())), "VS class instance created");
            Expect(SUCCEEDED(psLink->CreateClassInstance(pn, 0, 0, 0, 0, psCi[i].GetAddressOf())), "PS class instance created");
        }

        ComPtr<ID3D11InputLayout> layout(CreateDummyLayout(rig.Device.Get(), plainBlob->GetBufferPointer(), plainBlob->GetBufferSize()));
        Expect(layout != nullptr, "dummy layout created");

        D3D11_BUFFER_DESC bdesc{};
        bdesc.ByteWidth = 256;
        bdesc.Usage = D3D11_USAGE_DEFAULT;
        bdesc.BindFlags = D3D11_BIND_VERTEX_BUFFER | D3D11_BIND_INDEX_BUFFER;
        ComPtr<ID3D11Buffer> vb, ib;
        Expect(SUCCEEDED(rig.Device->CreateBuffer(&bdesc, nullptr, vb.GetAddressOf())), "dummy VB created");
        bdesc.BindFlags = D3D11_BIND_INDEX_BUFFER;
        Expect(SUCCEEDED(rig.Device->CreateBuffer(&bdesc, nullptr, ib.GetAddressOf())), "dummy IB created");
        bdesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        ComPtr<ID3D11Buffer> cbA, cbB;
        Expect(SUCCEEDED(rig.Device->CreateBuffer(&bdesc, nullptr, cbA.GetAddressOf())) && SUCCEEDED(rig.Device->CreateBuffer(&bdesc, nullptr, cbB.GetAddressOf())), "dummy CBs created");

        ComPtr<ID3D11BlendState> blendState;
        D3D11_BLEND_DESC blendDesc{};
        blendDesc.RenderTarget[0].BlendEnable = TRUE;
        blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_COLOR;
        blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_COLOR;
        blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_MIN;
        blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
        blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_MAX;
        blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED;
        Expect(SUCCEEDED(rig.Device->CreateBlendState(&blendDesc, blendState.GetAddressOf())), "custom blend created");

        ComPtr<ID3D11DepthStencilState> dsState;
        D3D11_DEPTH_STENCIL_DESC dsDesc{};
        dsDesc.DepthEnable = TRUE;
        dsDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        dsDesc.DepthFunc = D3D11_COMPARISON_GREATER;
        dsDesc.StencilEnable = TRUE;
        dsDesc.StencilReadMask = 0xAA;
        dsDesc.StencilWriteMask = 0x55;
        dsDesc.FrontFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
        dsDesc.FrontFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
        dsDesc.FrontFace.StencilFailOp = D3D11_STENCIL_OP_KEEP;
        dsDesc.FrontFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;
        dsDesc.BackFace = dsDesc.FrontFace;
        Expect(SUCCEEDED(rig.Device->CreateDepthStencilState(&dsDesc, dsState.GetAddressOf())), "custom depth created");

        ComPtr<ID3D11RasterizerState> rsState;
        D3D11_RASTERIZER_DESC rsDesc{};
        rsDesc.FillMode = D3D11_FILL_WIREFRAME;
        rsDesc.CullMode = D3D11_CULL_FRONT;
        rsDesc.ScissorEnable = TRUE;
        rsDesc.DepthClipEnable = FALSE;
        Expect(SUCCEEDED(rig.Device->CreateRasterizerState(&rsDesc, rsState.GetAddressOf())), "custom rasterizer created");

        ComPtr<ID3D11SamplerState> sampler;
        D3D11_SAMPLER_DESC sampDesc{};
        sampDesc.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
        sampDesc.AddressU = D3D11_TEXTURE_ADDRESS_MIRROR;
        sampDesc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
        sampDesc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        sampDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
        sampDesc.MaxLOD = 16.0F;
        Expect(SUCCEEDED(rig.Device->CreateSamplerState(&sampDesc, sampler.GetAddressOf())), "custom sampler created");

        auto* ctx = rig.Context.Get();
        const UINT stride = 20, offset = 0;
        ctx->IASetInputLayout(layout.Get());
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        ctx->IASetVertexBuffers(0, 1, vb.GetAddressOf(), &stride, &offset);
        ctx->IASetIndexBuffer(ib.Get(), DXGI_FORMAT_R16_UINT, 6);
        ID3D11ClassInstance* vsCIs[2] = {vsCi[0].Get(), vsCi[1].Get()};
        ID3D11ClassInstance* psCIs[2] = {psCi[0].Get(), psCi[1].Get()};
        ctx->VSSetShader(vsClass.Get(), vsCIs, 2);
        ctx->PSSetShader(psClass.Get(), psCIs, 2);
        ctx->VSSetConstantBuffers(0, 1, cbA.GetAddressOf());
        ctx->PSSetConstantBuffers(3, 1, cbB.GetAddressOf());
        ctx->PSSetSamplers(2, 1, sampler.GetAddressOf());
        const float blendFactor[4] = {0.1F, 0.2F, 0.3F, 0.4F};
        ctx->OMSetBlendState(blendState.Get(), blendFactor, 0x12345678u);
        ctx->OMSetDepthStencilState(dsState.Get(), 42);
        ctx->RSSetState(rsState.Get());
        D3D11_VIEWPORT vps[2]{{1, 2, 10, 10, 0.1F, 0.9F}, {20, 30, 5, 5, 0.2F, 0.8F}};
        ctx->RSSetViewports(2, vps);
        D3D11_RECT rects[2]{{1, 2, 5, 6}, {10, 20, 30, 40}};
        ctx->RSSetScissorRects(2, rects);
        ID3D11RenderTargetView* otherRtvs[2] = {otherTargets.Scene.Rtv.Get(), otherTargets.Motion.Rtv.Get()};
        ctx->OMSetRenderTargets(2, otherRtvs, otherTargets.Depth.Dsv.Get());

        const ULONG devRefBefore = RefCount(rig.Device.Get());
        const ULONG frameRtvRefsBefore = RefCount(frameTargets.Scene.Rtv.Get()) + RefCount(frameTargets.Motion.Rtv.Get());
        const ULONG otherRtvRefsBefore = RefCount(otherTargets.Scene.Rtv.Get()) + RefCount(otherTargets.Motion.Rtv.Get());
        const ULONG dsvRefsBefore = RefCount(otherTargets.Depth.Dsv.Get()) + RefCount(frameTargets.Depth.Dsv.Get());

        D3D11StarRenderer renderer;
        Expect(InitializeRenderer(renderer, rig.Device.Get(), ctx), "state renderer init");
        const Catalog catalog = MakeCatalog({MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 2.0F, Color3{1.0F, 1.0F, 1.0F})});
        RenderSettings settings{};
        EngineFrame frame = MakeFrame(W, H, frameTargets);

        bool restoredOk = false, restoredAfterMapOk = false, mapFailed = false;
        {
            D3D11StateSnapshot before, current;
            Expect(before.Capture(ctx) == D3D11StateStatus::Success, "before state captured");
            const auto rr = renderer.Render(catalog, settings, frame);
            Expect(rr.HasValue(), "state render under non-default pipeline succeeded");
            Expect(current.Capture(ctx) == D3D11StateStatus::Success && before.Compare(current), "full context state restored after render with class instances");
            Expect(before.Compare(ctx), "before snapshot Compare(context) true after render");
            restoredOk = before.Compare(current) && before.Compare(ctx);

            D3D11StarFaultConfig mapFault{};
            mapFault.FailMapCallIndex = 1;
            renderer.SetFaultConfigForTesting(mapFault);
            const auto mapFail = renderer.Render(catalog, settings, frame);
            renderer.SetFaultConfigForTesting(D3D11StarFaultConfig{});
            mapFailed = mapFail.HasError();
            restoredAfterMapOk = mapFailed && before.Compare(ctx);
        }
        Expect(restoredOk && restoredAfterMapOk, "state restored on success and Map failure");
        Expect(mapFailed, "Map failure path returned failure");
        Expect(RefCount(frameTargets.Scene.Rtv.Get()) + RefCount(frameTargets.Motion.Rtv.Get()) == frameRtvRefsBefore,
            "borrowed frame RTV refcounts neutral");
        Expect(RefCount(otherTargets.Scene.Rtv.Get()) + RefCount(otherTargets.Motion.Rtv.Get()) == otherRtvRefsBefore,
            "prior bound RTV refcounts neutral");
        Expect(RefCount(otherTargets.Depth.Dsv.Get()) + RefCount(frameTargets.Depth.Dsv.Get()) == dsvRefsBefore,
            "DSV refcounts neutral");

        renderer.Shutdown();
        Expect(RefCount(rig.Device.Get()) == devRefBefore, "device refcount unchanged after renderer Shutdown");

        ctx->IASetInputLayout(nullptr);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED);
        ID3D11Buffer* nullVb = nullptr;
        ctx->IASetVertexBuffers(0, 1, &nullVb, &stride, &offset);
        ctx->IASetIndexBuffer(nullptr, DXGI_FORMAT_R16_UINT, 0);
        ctx->VSSetShader(nullptr, nullptr, 0);
        ctx->PSSetShader(nullptr, nullptr, 0);
        ID3D11Buffer* nullCb = nullptr;
        ctx->VSSetConstantBuffers(0, 1, &nullCb);
        ctx->PSSetConstantBuffers(3, 1, &nullCb);
        ID3D11SamplerState* nullSamp = nullptr;
        ctx->PSSetSamplers(2, 1, &nullSamp);
        ctx->OMSetBlendState(nullptr, blendFactor, 0xFFFFFFFFu);
        ctx->OMSetDepthStencilState(nullptr, 0);
        ctx->RSSetState(nullptr);
        ctx->RSSetViewports(0, nullptr);
        ctx->RSSetScissorRects(0, nullptr);
        ctx->OMSetRenderTargets(0, nullptr, nullptr);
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
        Expect(CompileBlob(gsSrc, "gs_5_0", 0, gsBlob.GetAddressOf()), "compile GS blob");
        Expect(CompileBlob(hsSrc, "hs_5_0", 0, hsBlob.GetAddressOf()), "compile HS blob");
        Expect(CompileBlob(dsSrc, "ds_5_0", 0, dsBlob.GetAddressOf()), "compile DS blob");
        if (!gsBlob || !hsBlob || !dsBlob) return;

        ComPtr<ID3D11GeometryShader> gs;
        ComPtr<ID3D11HullShader> hs;
        ComPtr<ID3D11DomainShader> ds;
        Expect(SUCCEEDED(rig.Device->CreateGeometryShader(gsBlob->GetBufferPointer(), gsBlob->GetBufferSize(), nullptr, gs.GetAddressOf())), "create GS");
        Expect(SUCCEEDED(rig.Device->CreateHullShader(hsBlob->GetBufferPointer(), hsBlob->GetBufferSize(), nullptr, hs.GetAddressOf())), "create HS");
        Expect(SUCCEEDED(rig.Device->CreateDomainShader(dsBlob->GetBufferPointer(), dsBlob->GetBufferSize(), nullptr, ds.GetAddressOf())), "create DS");

        constexpr UINT W = 64, H = 64;
        RenderTargets targets;
        Expect(targets.Init(rig.Device.Get(), W, H, DXGI_FORMAT_D32_FLOAT, DXGI_FORMAT_D32_FLOAT), "stage fallback targets init");
        D3D11StarRenderer renderer;
        Expect(InitializeRenderer(renderer, rig.Device.Get(), rig.Context.Get()), "stage renderer init");
        const Catalog catalog = MakeCatalog({MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 1.0F, Color3{1.0F, 1.0F, 1.0F})});
        RenderSettings settings{};
        EngineFrame frame = MakeFrame(W, H, targets);
        auto* ctx = rig.Context.Get();

        for (int stage = 0; stage < 4; ++stage)
        {
            const bool bindGs = stage == 0 || stage == 3;
            const bool bindHs = stage == 1 || stage == 3;
            const bool bindDs = stage == 2 || stage == 3;
            ctx->GSSetShader(bindGs ? gs.Get() : nullptr, nullptr, 0);
            ctx->HSSetShader(bindHs ? hs.Get() : nullptr, nullptr, 0);
            ctx->DSSetShader(bindDs ? ds.Get() : nullptr, nullptr, 0);

            const ULONG gsRef = RefCount(gs.Get()), hsRef = RefCount(hs.Get()), dsRef = RefCount(ds.Get());
            const ULONG devRef = RefCount(rig.Device.Get());
            D3D11StateSnapshot before;
            Expect(before.Capture(ctx) == D3D11StateStatus::Success, "stage before capture");
            targets.Clear(ctx, 0.2F);
            std::vector<Pixel3> beforeScene, scene;
            Expect(targets.Scene.ReadScene(ctx, beforeScene), "stage pre scene read");

            const auto rr = renderer.Render(catalog, settings, frame);
            (void)targets.Scene.ReadScene(ctx, scene);
            const bool bgKept = beforeScene.size() == scene.size()
                && std::memcmp(beforeScene.data(), scene.data(), beforeScene.size() * sizeof(Pixel3)) == 0;

            ID3D11GeometryShader* boundGs = nullptr;
            ID3D11HullShader* boundHs = nullptr;
            ID3D11DomainShader* boundDs = nullptr;
            UINT n = 0;
            ctx->GSGetShader(&boundGs, nullptr, &n);
            ctx->HSGetShader(&boundHs, nullptr, &n);
            ctx->DSGetShader(&boundDs, nullptr, &n);
            const bool boundUnchanged = (boundGs == (bindGs ? gs.Get() : nullptr))
                && (boundHs == (bindHs ? hs.Get() : nullptr))
                && (boundDs == (bindDs ? ds.Get() : nullptr));
            if (boundGs) boundGs->Release();
            if (boundHs) boundHs->Release();
            if (boundDs) boundDs->Release();

            std::printf("STAGE_FALLBACK stage=%d renderFailed=%d stateEqual=%d boundUnchanged=%d bgKept=%d\n",
                stage, rr.HasError() ? 1 : 0, before.Compare(ctx) ? 1 : 0, boundUnchanged ? 1 : 0, bgKept ? 1 : 0);
            Expect(rr.HasError(), "non-null GS/HS/DS returns vanilla fallback failure");
            Expect(before.Compare(ctx) && boundUnchanged, "non-null GS/HS/DS context and stage bindings unchanged");
            Expect(bgKept, "non-null GS/HS/DS no draw and background preserved");
            Expect(RefCount(gs.Get()) == gsRef && RefCount(hs.Get()) == hsRef && RefCount(ds.Get()) == dsRef
                && RefCount(rig.Device.Get()) == devRef, "GS/HS/DS Get+Release refcount neutral and device ref neutral");

            ctx->GSSetShader(nullptr, nullptr, 0);
            ctx->HSSetShader(nullptr, nullptr, 0);
            ctx->DSSetShader(nullptr, nullptr, 0);
        }
        renderer.Shutdown();
    }

    void TestZeroSteadyStateAllocation(Rig& rig)
    {
        ++g_cases;
        constexpr UINT W = 128, H = 128;
        RenderTargets targets;
        Expect(targets.Init(rig.Device.Get(), W, H, DXGI_FORMAT_D32_FLOAT, DXGI_FORMAT_D32_FLOAT), "alloc targets init");
        D3D11StarRenderer renderer;
        Expect(InitializeRenderer(renderer, rig.Device.Get(), rig.Context.Get()), "alloc renderer init");

        std::vector<StarRecord> stars;
        for (std::uint64_t i = 1; i <= 32; ++i)
        {
            const float angle = static_cast<float>(i) * 0.19F;
            stars.push_back(MakeStar(i, MakeUnit(std::sin(angle) * 0.3F, std::cos(angle) * 0.2F, 1.0F), 1.0F + 0.05F * static_cast<float>(i % 7), Color3{0.8F, 1.0F, 0.6F}));
        }
        const Catalog catalog = MakeCatalog(stars);
        RenderSettings settings{};
        settings.Exposure = 3.0F;
        EngineFrame frame = MakeFrame(W, H, targets);

        for (int i = 0; i < 8; ++i)
        {
            Expect(renderer.Render(catalog, settings, frame).HasValue(), "warmup render succeeds");
        }

        const ULONG devRefBefore = RefCount(rig.Device.Get());
        int failuresInLoop = 0;
        int uploadFlagsInLoop = 0;
        g_newCalls = 0;
        g_countNew = true;
        for (int i = 0; i < 100; ++i)
        {
            settings.Exposure = 2.0F + 0.03F * static_cast<float>(i % 20);
            settings.LegacyPixelSigma = 0.6F + 0.1F * static_cast<float>(i % 15);
            settings.AngularSigma = 1.0F + 0.05F * static_cast<float>(i % 10);
            settings.SizeMode = (i % 2 == 0) ? StarSizeMode::Legacy : StarSizeMode::Angular;
            frame.Sequence = 1000 + static_cast<std::uint64_t>(i);
            frame.CurrentViewProjection = MakeViewProj(0.9F + 0.002F * static_cast<float>(i % 10), 1.0F, 0.002F * static_cast<float>(i % 25), -0.002F * static_cast<float>(i % 17), 10.0F * i, -5.0F * i, 20.0F * i);
            frame.PreviousViewProjection = MakeViewProj(0.9F, 1.0F, -0.001F * static_cast<float>(i % 13), 0.001F * static_cast<float>(i % 11), -3.0F * i, 4.0F * i, 10.0F * i);
            SetRotationRowsZ(frame.CurrentSkyTransform, 0.001F * static_cast<float>(i));
            SetRotationRowsZ(frame.PreviousSkyTransform, -0.001F * static_cast<float>(i));
            frame.SkyColorFade = {0.9F, 0.95F, 1.0F, 0.8F + 0.002F * static_cast<float>(i % 20)};
            const auto rr = renderer.Render(catalog, settings, frame);
            if (rr.HasError()) ++failuresInLoop;
            else if (rr.Value().UploadedCatalogThisCall || !rr.Value().DidDraw) ++uploadFlagsInLoop;
        }
        g_countNew = false;
        const std::size_t allocsInLoop = g_newCalls;
        g_newCalls = 0;

        std::printf("ALLOC_LOOP newCalls=%zu failures=%d unexpectedUploadOrNoDraw=%d\n",
            allocsInLoop, failuresInLoop, uploadFlagsInLoop);
        Expect(allocsInLoop == 0, "zero steady-state operator new over 100 varied Render calls");
        Expect(failuresInLoop == 0 && uploadFlagsInLoop == 0, "all 100 varied unchanged-catalog renders succeed without re-upload");
        Expect(RefCount(rig.Device.Get()) == devRefBefore, "device refcount unchanged after 100 varied renders");

        renderer.Shutdown();
    }

    void TestInvalidInputsAndPreservation(Rig& rig)
    {
        ++g_cases;
        constexpr UINT W = 64, H = 64;
        RenderTargets targets;
        Expect(targets.Init(rig.Device.Get(), W, H, DXGI_FORMAT_D32_FLOAT, DXGI_FORMAT_D32_FLOAT), "invalid targets init");
        D3D11StarRenderer renderer;
        Expect(InitializeRenderer(renderer, rig.Device.Get(), rig.Context.Get()), "invalid renderer init");
        const Catalog goodCatalog = MakeCatalog({MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 1.5F, Color3{1.0F, 1.0F, 1.0F})});
        RenderSettings goodSettings{};
        EngineFrame goodFrame = MakeFrame(W, H, targets);
        auto* ctx = rig.Context.Get();

        Expect(renderer.UploadCatalog(goodCatalog).HasValue(), "initial good upload");
        targets.Clear(ctx);
        Expect(renderer.Render(goodCatalog, goodSettings, goodFrame).HasValue(), "baseline good render");

        std::vector<EngineFrame> badFrames;
        badFrames.push_back([&]{ EngineFrame f = goodFrame; f.IsValid = false; return f; }());
        badFrames.push_back([&]{ EngineFrame f = goodFrame; f.HasTransforms = false; return f; }());
        badFrames.push_back([&]{ EngineFrame f = goodFrame; f.HasProjection = false; return f; }());
        badFrames.push_back([&]{ EngineFrame f = goodFrame; f.HasViewport = false; return f; }());
        badFrames.push_back([&]{ EngineFrame f = goodFrame; f.Targets.HasSceneColor = false; return f; }());
        badFrames.push_back([&]{ EngineFrame f = goodFrame; f.Targets.HasMotion = false; return f; }());
        badFrames.push_back([&]{ EngineFrame f = goodFrame; f.Targets.HasDepth = false; return f; }());
        badFrames.push_back([&]{ EngineFrame f = goodFrame; f.Targets.SceneColorRtv = nullptr; return f; }());
        badFrames.push_back([&]{ EngineFrame f = goodFrame; f.Targets.MotionRtv = nullptr; return f; }());
        badFrames.push_back([&]{ EngineFrame f = goodFrame; f.Targets.DepthDsv = nullptr; return f; }());
        badFrames.push_back([&]{ EngineFrame f = goodFrame; f.Targets.Width = 0; return f; }());
        badFrames.push_back([&]{ EngineFrame f = goodFrame; f.Viewport.Width = 0.0F; return f; }());
        badFrames.push_back([&]{ EngineFrame f = goodFrame; f.Viewport.MaxDepth = 2.0F; return f; }());
        badFrames.push_back([&]{ EngineFrame f = goodFrame; f.SkyColorFade[2] = std::numeric_limits<float>::infinity(); return f; }());
        badFrames.push_back([&]{ EngineFrame f = goodFrame; f.CloudTransmittance.IsValid = true; return f; }());
        badFrames.push_back([&]{ EngineFrame f = goodFrame; f.CloudTransmittance.IsValid = true; f.CloudTransmittance.Srv = reinterpret_cast<void*>(0x1000); f.CloudTransmittance.UvScaleX = 0.0F; return f; }());

        for (std::size_t i = 0; i < badFrames.size(); ++i)
        {
            D3D11StateSnapshot before;
            (void)before.Capture(ctx);
            targets.Clear(ctx, 0.19F);
            std::vector<Pixel3> beforePixels, pixels;
            Expect(targets.Scene.ReadScene(ctx, beforePixels), "invalid frame pre scene read");
            const auto rr = renderer.Render(goodCatalog, goodSettings, badFrames[i]);
            (void)targets.Scene.ReadScene(ctx, pixels);
            const bool bgKept = beforePixels.size() == pixels.size()
                && std::memcmp(beforePixels.data(), pixels.data(), beforePixels.size() * sizeof(Pixel3)) == 0;
            Expect(rr.HasError() && bgKept && before.Compare(ctx), "invalid frame returns failure, preserves targets and state");
        }

        std::vector<RenderSettings> badSettingsList;
        badSettingsList.push_back([&]{ RenderSettings s = goodSettings; s.Exposure = std::numeric_limits<float>::quiet_NaN(); return s; }());
        badSettingsList.push_back([&]{ RenderSettings s = goodSettings; s.Exposure = 99.0F; return s; }());
        badSettingsList.push_back([&]{ RenderSettings s = goodSettings; s.LegacyPixelSigma = 0.1F; return s; }());
        badSettingsList.push_back([&]{ RenderSettings s = goodSettings; s.SizeMode = static_cast<StarSizeMode>(7); return s; }());
        badSettingsList.push_back([&]{ RenderSettings s = goodSettings; s.BloomMode = BloomMode::Custom; return s; }());
        badSettingsList.push_back([&]{ RenderSettings s = goodSettings; s.BloomMode = BloomMode::Off; return s; }());
        for (std::size_t i = 0; i < badSettingsList.size(); ++i)
        {
            targets.Clear(ctx, 0.19F);
            std::vector<Pixel3> beforePixels, pixels;
            Expect(targets.Scene.ReadScene(ctx, beforePixels), "invalid settings pre scene read");
            const auto rr = renderer.Render(goodCatalog, badSettingsList[i], goodFrame);
            (void)targets.Scene.ReadScene(ctx, pixels);
            const bool bgKept = beforePixels.size() == pixels.size()
                && std::memcmp(beforePixels.data(), pixels.data(), beforePixels.size() * sizeof(Pixel3)) == 0;
            Expect(rr.HasError() && bgKept, "invalid/non-Game settings return failure without drawing");
        }

        Catalog badStars = goodCatalog;
        badStars.Stars[0].Direction = Vector3{2.0F, 0.0F, 0.0F};
        Catalog badHero = goodCatalog;
        badHero.Stars[0].Hero = true;
        badHero.Metadata.HeroCount = 0;
        Catalog badMag = goodCatalog;
        badMag.Stars[0].ApparentMagnitude = std::numeric_limits<float>::infinity();
        Catalog badRot = goodCatalog;
        badRot.Metadata.Rotation.X = 400.0F;

        const std::array<const Catalog*, 4> badCatalogs{&badStars, &badHero, &badMag, &badRot};
        for (const Catalog* bc : badCatalogs)
        {
            Expect(renderer.UploadCatalog(*bc).HasError(), "UploadCatalog rejects invalid catalog");
            Expect(renderer.Render(*bc, goodSettings, goodFrame).HasError(), "Render rejects invalid changed catalog (vanilla fallback)");
        }

        targets.Clear(ctx);
        const auto afterBadUploads = renderer.Render(goodCatalog, goodSettings, goodFrame);
        Expect(afterBadUploads.HasValue() && !afterBadUploads.Value().UploadedCatalogThisCall,
            "failed uploads preserved CachedCatalog_ and last good GPU catalog");
        std::vector<Pixel3> goodPixels;
        (void)targets.Scene.ReadScene(ctx, goodPixels);
        Expect(SumSceneR(goodPixels) > 1.0F, "last good GPU catalog still draws after failed uploads");

        ComPtr<ID3D11Device> device2;
        ComPtr<ID3D11DeviceContext> ctx2;
        Expect(CreateWarpDevice(device2.GetAddressOf(), ctx2.GetAddressOf()), "second WARP device created");
        {
            TargetSurface otherScene;
            Expect(otherScene.InitColor(device2.Get(), W, H, DXGI_FORMAT_R11G11B10_FLOAT), "second device RTV created");
            EngineFrame wrongDeviceFrame = goodFrame;
            wrongDeviceFrame.Targets.SceneColorRtv = otherScene.Rtv.Get();
            D3D11StateSnapshot before;
            (void)before.Capture(ctx);
            const auto rr = renderer.Render(goodCatalog, goodSettings, wrongDeviceFrame);
            Expect(rr.HasError() && before.Compare(ctx), "borrowed view from another device rejected without context change");
        }

        RenderTargetSnapshot snap = goodFrame.Targets;
        Expect(renderer.Resize(snap).HasValue() && renderer.ReadStatistics().TargetWidth == W, "Resize valid stores dimensions");
        snap.Width = 0;
        Expect(renderer.Resize(snap).HasError(), "Resize rejects zero width");

        Expect(renderer.Shutdown().HasValue(), "Shutdown success");
        Expect(renderer.Render(goodCatalog, goodSettings, goodFrame).HasError(), "Render after Shutdown fails");
        Expect(renderer.Shutdown().HasValue(), "double Shutdown idempotent");
        Expect(InitializeRenderer(renderer, rig.Device.Get(), ctx), "re-Initialize after Shutdown succeeds");
        targets.Clear(ctx);
        Expect(renderer.Render(goodCatalog, goodSettings, goodFrame).HasValue(), "Render after re-Initialize works");
        renderer.Shutdown();
    }

    void TestPartialInitMapFaultAndDeviceLoss(Rig& rig)
    {
        ++g_cases;
        auto* dev = rig.Device.Get();
        auto* ctx = rig.Context.Get();
        const ULONG baseDevRef = RefCount(dev);
        const auto bc = ShaderBytecode();

        for (std::uint32_t step = 1; step <= 7; ++step)
        {
            D3D11StarRenderer r;
            D3D11StarFaultConfig fault{};
            fault.FailInitResourceIndex = step;
            r.SetFaultConfigForTesting(fault);
            const auto init = r.Initialize(dev, ctx, bc);
            const ULONG refAfterFail = RefCount(dev);
            D3D11StarFaultConfig none{};
            r.SetFaultConfigForTesting(none);
            const Catalog cat = MakeCatalog({});
            RenderSettings settings{};
            EngineFrame frame{};
            const bool renderBlocked = r.Render(cat, settings, frame).HasError() && r.UploadCatalog(cat).HasError();
            const auto sd = r.Shutdown();
            const ULONG refAfterShutdown = RefCount(dev);
            std::printf("PARTIAL_INIT step=%u failed=%d devRefAfterFail=%lu base=%lu renderBlocked=%d\n",
                step, init.HasError() ? 1 : 0, refAfterFail, baseDevRef, renderBlocked ? 1 : 0);
            Expect(init.HasError() && refAfterFail == baseDevRef && renderBlocked && sd.HasValue() && refAfterShutdown == baseDevRef,
                "partial init step failure cleans all resources and blocks use");
        }

        {
            D3D11StarRenderer r;
            const auto nullDev = r.Initialize(nullptr, ctx, bc);
            const auto nullCtx = r.Initialize(dev, nullptr, bc);
            D3D11StarShaderBytecode badVs{bc.VertexData, 16, bc.PixelData, bc.PixelSize};
            const auto badCode = r.Initialize(dev, ctx, badVs);
            Expect(nullDev.HasError() && nullCtx.HasError() && badCode.HasError(), "null device/context and truncated VS bytecode fail");
            Expect(RefCount(dev) == baseDevRef, "device ref unchanged after invalid Initialize failures");
            r.Shutdown();
        }

        constexpr UINT W = 64, H = 64;
        RenderTargets targets;
        Expect(targets.Init(dev, W, H, DXGI_FORMAT_D32_FLOAT, DXGI_FORMAT_D32_FLOAT), "fault targets init");
        D3D11StarRenderer renderer;
        const ULONG cleanDeviceBaseline = RefCount(dev);
        Expect(InitializeRenderer(renderer, dev, ctx), "fault renderer init");
        const Catalog catalog = MakeCatalog({MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 1.0F, Color3{1.0F, 1.0F, 1.0F})});
        RenderSettings settings{};
        EngineFrame frame = MakeFrame(W, H, targets);
        targets.Clear(ctx);
        Expect(renderer.Render(catalog, settings, frame).HasValue(), "fault baseline render");

        D3D11StarFaultConfig mapFault{};
        mapFault.FailMapCallIndex = 1;
        mapFault.SimulatedFailureHresult = static_cast<long>(0x80004005UL);
        renderer.SetFaultConfigForTesting(mapFault);
        D3D11StateSnapshot beforeMap;
        (void)beforeMap.Capture(ctx);
        const ULONG devRefBeforeMap = RefCount(dev);
        targets.Clear(ctx, 0.23F);
        std::vector<Pixel3> beforeMapPixels, pixels;
        Expect(targets.Scene.ReadScene(ctx, beforeMapPixels), "map fault pre scene read");
        const auto failedMap = renderer.Render(catalog, settings, frame);
        (void)targets.Scene.ReadScene(ctx, pixels);
        const bool bgKept = beforeMapPixels.size() == pixels.size()
            && std::memcmp(beforeMapPixels.data(), pixels.data(), beforeMapPixels.size() * sizeof(Pixel3)) == 0;
        renderer.SetFaultConfigForTesting(D3D11StarFaultConfig{});
        Expect(failedMap.HasError() && beforeMap.Compare(ctx) && bgKept && RefCount(dev) == devRefBeforeMap,
            "simulated Map E_FAIL failure restores state and leaves targets/resources intact");
        Expect(renderer.ReadStatistics().DeviceLost == false, "E_FAIL Map failure does not latch device removal");
        targets.Clear(ctx);
        Expect(renderer.Render(catalog, settings, frame).HasValue(), "Render recovers after non-latching Map failure");

        D3D11StarFaultConfig removedFault{};
        removedFault.FailMapCallIndex = 1;
        removedFault.SimulatedFailureHresult = static_cast<long>(0x887A0005ULL);
        renderer.SetFaultConfigForTesting(removedFault);
        const auto removedRes = renderer.Render(catalog, settings, frame);
        renderer.SetFaultConfigForTesting(D3D11StarFaultConfig{});
        Expect(removedRes.HasError() && renderer.ReadStatistics().DeviceLost, "device removal Map HRESULT latches DeviceLost");
        const auto latchedRes = renderer.Render(catalog, settings, frame);
        Expect(latchedRes.HasError() && renderer.ReadStatistics().DeviceLost, "latched device removal fails subsequent Render even with fault cleared");

        Expect(renderer.Initialize(dev, ctx, bc).HasValue(), "re-Initialize resets device removal latch");
        Expect(!renderer.ReadStatistics().DeviceLost && renderer.Render(catalog, settings, frame).HasValue(), "Render works after re-Initialize clears latch");

        renderer.SetFaultConfigForTesting(removedFault);
        Expect(renderer.Render(catalog, settings, frame).HasError() && renderer.ReadStatistics().DeviceLost, "second device removal latch");
        renderer.SetFaultConfigForTesting(D3D11StarFaultConfig{});
        Expect(renderer.Shutdown().HasValue() && !renderer.ReadStatistics().DeviceLost, "Shutdown clears device removal latch");
        Expect(InitializeRenderer(renderer, dev, ctx) && renderer.Render(catalog, settings, frame).HasValue(), "re-init after Shutdown works");
        renderer.Shutdown();
        std::printf("FINAL_DEV_REF got=%lu cleanBaseline=%lu\n", RefCount(dev), cleanDeviceBaseline);
        Expect(RefCount(dev) == cleanDeviceBaseline, "device refcount equals clean baseline after final Shutdown");
    }

    void TestAlignmentImageCapture(Rig& rig)
    {
        ++g_cases;
        constexpr UINT W = 64, H = 64;
        RenderTargets targets;
        Expect(targets.Init(rig.Device.Get(), W, H, DXGI_FORMAT_D32_FLOAT, DXGI_FORMAT_D32_FLOAT), "alignment capture targets init");
        D3D11StarRenderer renderer;
        Expect(InitializeRenderer(renderer, rig.Device.Get(), rig.Context.Get()), "alignment capture renderer init");
        const Catalog catalog = MakeCatalog({MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 1.0F, Color3{1.0F, 0.8F, 0.6F})});
        RenderSettings settings{};
        settings.SizeMode = StarSizeMode::Legacy;
        settings.LegacyPixelSigma = 2.0F;
        settings.Exposure = 3.0F;
        EngineFrame frame = MakeFrame(W, H, targets);
        targets.Clear(rig.Context.Get());
        const auto path = std::filesystem::temp_directory_path() / "StarrySkiesAlignmentImageCapture.bmp";
        std::error_code ec;
        std::filesystem::remove(path, ec);
        const auto captured = CaptureStarLayerImage(
            renderer, rig.Device.Get(), rig.Context.Get(), catalog, settings, frame, path);
        Expect(captured.HasValue() && captured.Value() == path, "star-layer BMP capture succeeds");
        std::ifstream input(path, std::ios::binary);
        const std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
        const bool hasStarPixel = bytes.size() >= 54U + W * H * 4U
            && std::any_of(bytes.begin() + 54, bytes.end(), [](unsigned char value) { return value != 0; });
        Expect(bytes.size() == 54U + W * H * 4U && bytes[0] == 'B' && bytes[1] == 'M', "BMP signature and dimensions are valid");
        Expect(hasStarPixel, "BMP contains rendered star pixels");
        input.close();
        std::filesystem::remove(path, ec);
        renderer.Shutdown();
    }

    void TestDestructorReleasesResources(Rig& rig)
    {
        ++g_cases;
        const ULONG before = RefCount(rig.Device.Get());
        {
            D3D11StarRenderer r;
            Expect(InitializeRenderer(r, rig.Device.Get(), rig.Context.Get()), "destructor scope init");
            const auto cat = MakeCatalog({MakeStar(1, Vector3{0.0F, 0.0F, 1.0F}, 1.0F, Color3{1.0F, 1.0F, 1.0F})});
            Expect(r.UploadCatalog(cat).HasValue(), "destructor scope upload");
        }
        Expect(RefCount(rig.Device.Get()) == before, "destructor releases all owned D3D objects and device ref");
    }

    void TestPurityAndMethodContracts(Rig& rig)
    {
        ++g_cases;
        D3D11StarRenderer r;
        IRenderBackend* backend = &r;
        RenderSettings settings{};
        EngineFrame emptyFrame{};
        Expect(backend->Render(MakeCatalog({}), settings, emptyFrame).HasError(), "uninitialized backend Render returns Failure");
        Expect(backend->UploadCatalog(MakeCatalog({})).HasError(), "uninitialized backend UploadCatalog returns Failure");
        Expect(backend->Shutdown().HasValue(), "uninitialized backend Shutdown returns Success");
        Expect(InitializeRenderer(r, rig.Device.Get(), rig.Context.Get()), "purity test init");
        const auto snap = backend->ReadStatistics();
        Expect(snap == DiagnosticsSnapshot{}, "initial DiagnosticsSnapshot equals defaults");
        r.Shutdown();
    }
}

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("D3D11StarRendererTests starting (real WARP)\n");
    Rig rig;
    if (!rig.Init())
    {
        std::printf("FATAL: WARP D3D11CreateDevice failed\n");
        return 2;
    }
    std::printf("WARP device feature check OK\n");

    std::printf("CASE 1 ReflectionAndLayout\n");
    TestReflectionAndLayout();
    std::printf("CASE 2 PurityAndMethodContracts\n");
    TestPurityAndMethodContracts(rig);
    std::printf("CASE 3 CenteredPsfAndFlux\n");
    TestCenteredPsfAndFlux(rig);
    std::printf("CASE 4 ColorFadeBackground\n");
    TestColorFadeBackgroundAndMotionBlend(rig);
    std::printf("CASE 5 EmptyCatalogAndUploadOnlyOnChange\n");
    TestEmptyCatalogAndUploadOnlyOnChange(rig);
    std::printf("CASE 6 MotionVectors\n");
    TestMotionVectors(rig);
    std::printf("CASE 7 DepthBehavior\n");
    TestDepthBehavior(rig);
    std::printf("CASE 8 MatrixPackingFovAndPoison\n");
    TestMatrixPackingFovAndPoison(rig);
    std::printf("CASE 9 FullStateRestoreAndRefcounts\n");
    TestFullStateRestoreAndRefcounts(rig);
    std::printf("CASE 10 StageShaderFallback\n");
    TestStageShaderFallback(rig);
    std::printf("CASE 11 ZeroSteadyStateAllocation\n");
    TestZeroSteadyStateAllocation(rig);
    std::printf("CASE 12 InvalidInputsAndPreservation\n");
    TestInvalidInputsAndPreservation(rig);
    std::printf("CASE 13 PartialInitMapFaultAndDeviceLoss\n");
    TestPartialInitMapFaultAndDeviceLoss(rig);
    std::printf("CASE 14 DestructorReleasesResources\n");
    TestDestructorReleasesResources(rig);
    std::printf("CASE 15 AlignmentImageCapture\n");
    TestAlignmentImageCapture(rig);
    std::printf("CASE 16 CloudTransmittance\n");
    TestCloudTransmittance(rig);

    std::printf("D3D11StarRendererTests cases=%zu checks=%zu failures=%zu\n", g_cases, g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
