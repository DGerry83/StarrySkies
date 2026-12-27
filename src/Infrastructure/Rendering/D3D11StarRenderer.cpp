#include "Infrastructure/Rendering/D3D11StarRenderer.h"

#include "Core/Catalog/CatalogRotation.h"
#include "Core/Catalog/CatalogValidator.h"
#include "Core/Rendering/RenderSettingsValidator.h"
#include "Infrastructure/Rendering/D3D11StateScope.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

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

    static_assert(sizeof(StarSplatConstantsData) == 272);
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

    static_assert(std::is_trivially_copyable_v<RenderMetrics>);
    static_assert(std::is_trivially_copyable_v<DiagnosticsSnapshot>);
    static_assert(std::is_trivially_copyable_v<RenderTargetSnapshot>);

    constexpr std::size_t kMaxCatalogStars =
        (std::numeric_limits<std::uint32_t>::max)() / sizeof(GpuStarData);
    constexpr float kMinFovScale = 1e-8F;

    Error MakeError(
        ErrorCode code,
        const char* message,
        const char* field,
        std::optional<std::int64_t> platformCode = std::nullopt)
    {
        Error error{};
        error.Code = code;
        error.Message = message != nullptr ? message : "";
        if (field != nullptr)
        {
            error.Field = std::string(field);
        }
        error.PlatformCode = platformCode;
        return error;
    }

    template <typename T>
    Result<T> Fail(
        ErrorCode code,
        const char* message,
        const char* field = nullptr,
        std::optional<std::int64_t> platformCode = std::nullopt)
    {
        return Result<T>::Failure(MakeError(code, message, field, platformCode));
    }

    bool MatrixAllFinite(const Mat4& matrix) noexcept
    {
        for (float value : matrix.Values)
        {
            if (!std::isfinite(value))
            {
                return false;
            }
        }
        return true;
    }

    bool SkyRotationFinite(const SkyTransformSnapshot& sky) noexcept
    {
        for (std::size_t row = 0; row < 3; ++row)
        {
            for (std::size_t col = 0; col < 3; ++col)
            {
                if (!std::isfinite(sky.RotationRows[row][col]))
                {
                    return false;
                }
            }
        }
        return true;
    }

    bool ViewportValid(const ViewportSnapshot& viewport) noexcept
    {
        return std::isfinite(viewport.TopLeftX) && std::isfinite(viewport.TopLeftY)
            && std::isfinite(viewport.Width) && std::isfinite(viewport.Height)
            && std::isfinite(viewport.MinDepth) && std::isfinite(viewport.MaxDepth)
            && viewport.Width > 0.0F && viewport.Height > 0.0F
            && viewport.MinDepth >= 0.0F && viewport.MinDepth <= 1.0F
            && viewport.MaxDepth >= 0.0F && viewport.MaxDepth <= 1.0F
            && viewport.MinDepth <= viewport.MaxDepth;
    }

    bool ComputeInvTanHalfFovY(const Mat4& viewProj, float& out) noexcept
    {
        const float* m = viewProj.Values.data();
        const double yx = static_cast<double>(m[1]);
        const double yy = static_cast<double>(m[5]);
        const double yz = static_cast<double>(m[9]);
        const double wx = static_cast<double>(m[3]);
        const double wy = static_cast<double>(m[7]);
        const double wz = static_cast<double>(m[11]);

        const double wLength = std::sqrt(wx * wx + wy * wy + wz * wz);
        if (!std::isfinite(wLength) || wLength <= 1e-8)
        {
            return false;
        }

        const double forwardX = wx / wLength;
        const double forwardY = wy / wLength;
        const double forwardZ = wz / wLength;
        const double scaledUpX = yx / wLength;
        const double scaledUpY = yy / wLength;
        const double scaledUpZ = yz / wLength;
        const double centerOffset = scaledUpX * forwardX + scaledUpY * forwardY + scaledUpZ * forwardZ;

        const double upX = scaledUpX - centerOffset * forwardX;
        const double upY = scaledUpY - centerOffset * forwardY;
        const double upZ = scaledUpZ - centerOffset * forwardZ;
        const double scale = std::sqrt(upX * upX + upY * upY + upZ * upZ);
        if (!std::isfinite(scale) || scale <= 1e-8)
        {
            return false;
        }

        out = static_cast<float>(scale);
        return std::isfinite(out) && out > kMinFovScale;
    }

    bool ViewOnDevice(ID3D11RenderTargetView* view, ID3D11Device* device) noexcept
    {
        if (view == nullptr || device == nullptr)
        {
            return false;
        }
        ID3D11Device* viewDevice = nullptr;
        view->GetDevice(&viewDevice);
        const bool match = viewDevice == device;
        if (viewDevice != nullptr)
        {
            viewDevice->Release();
        }
        return match;
    }

    bool ViewOnDevice(ID3D11DepthStencilView* view, ID3D11Device* device) noexcept
    {
        if (view == nullptr || device == nullptr)
        {
            return false;
        }
        ID3D11Device* viewDevice = nullptr;
        view->GetDevice(&viewDevice);
        const bool match = viewDevice == device;
        if (viewDevice != nullptr)
        {
            viewDevice->Release();
        }
        return match;
    }

    void FillSkyRows(const SkyTransformSnapshot& sky, float* row0, float* row1, float* row2) noexcept
    {
        float* rows[3] = {row0, row1, row2};
        for (std::size_t r = 0; r < 3; ++r)
        {
            rows[r][0] = sky.RotationRows[r][0];
            rows[r][1] = sky.RotationRows[r][1];
            rows[r][2] = sky.RotationRows[r][2];
            rows[r][3] = 0.0F;
        }
    }
}

namespace StarrySkies
{

D3D11StarRenderer::D3D11StarRenderer() noexcept = default;

D3D11StarRenderer::~D3D11StarRenderer()
{
    (void)Shutdown();
}

Result<Unit> D3D11StarRenderer::Initialize(
    ID3D11Device* device,
    ID3D11DeviceContext* context,
    const D3D11StarShaderBytecode& bytecode)
{
    (void)Shutdown();

    if (device == nullptr || context == nullptr)
    {
        return Fail<Unit>(ErrorCode::InvalidArgument, "Device and context must be non-null", "device");
    }
    if (bytecode.VertexData == nullptr || bytecode.VertexSize == 0
        || bytecode.PixelData == nullptr || bytecode.PixelSize == 0)
    {
        return Fail<Unit>(ErrorCode::InvalidArgument, "Shader bytecode must be non-null and non-empty", "bytecode");
    }

    Device_ = device;
    Context_ = context;
    const auto cleanupFailure = [this](HRESULT hr, const char* field, const char* message) -> Result<Unit>
    {
        (void)Shutdown();
        return Fail<Unit>(ErrorCode::Unknown, message, field, static_cast<std::int64_t>(hr));
    };

    const auto failInitStep = [this](std::uint32_t index) -> bool
    {
        return FaultConfig_.FailInitResourceIndex != 0 && FaultConfig_.FailInitResourceIndex == index;
    };
    const HRESULT simulatedHr = static_cast<HRESULT>(FaultConfig_.SimulatedFailureHresult);

    if (failInitStep(1U))
    {
        return cleanupFailure(simulatedHr, "vertexShader", "Simulated vertex shader creation failure");
    }
    HRESULT hr = device->CreateVertexShader(
        bytecode.VertexData, bytecode.VertexSize, nullptr, StarSplatVS_.GetAddressOf());
    if (FAILED(hr) || StarSplatVS_ == nullptr)
    {
        return cleanupFailure(FAILED(hr) ? hr : E_FAIL, "vertexShader", "CreateVertexShader failed");
    }

    if (failInitStep(2U))
    {
        return cleanupFailure(simulatedHr, "pixelShader", "Simulated pixel shader creation failure");
    }
    hr = device->CreatePixelShader(
        bytecode.PixelData, bytecode.PixelSize, nullptr, StarSplatPS_.GetAddressOf());
    if (FAILED(hr) || StarSplatPS_ == nullptr)
    {
        return cleanupFailure(FAILED(hr) ? hr : E_FAIL, "pixelShader", "CreatePixelShader failed");
    }

    if (failInitStep(3U))
    {
        return cleanupFailure(simulatedHr, "constantBuffer", "Simulated constant buffer creation failure");
    }
    D3D11_BUFFER_DESC cbDesc{};
    cbDesc.ByteWidth = static_cast<UINT>(sizeof(StarSplatConstantsData));
    cbDesc.Usage = D3D11_USAGE_DYNAMIC;
    cbDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    hr = device->CreateBuffer(&cbDesc, nullptr, ConstantBuffer_.GetAddressOf());
    if (FAILED(hr) || ConstantBuffer_ == nullptr)
    {
        return cleanupFailure(FAILED(hr) ? hr : E_FAIL, "constantBuffer", "Constant buffer CreateBuffer failed");
    }

    if (failInitStep(4U))
    {
        return cleanupFailure(simulatedHr, "blendState", "Simulated blend state creation failure");
    }
    D3D11_BLEND_DESC blendDesc{};
    blendDesc.AlphaToCoverageEnable = FALSE;
    blendDesc.IndependentBlendEnable = FALSE;
    for (auto& target : blendDesc.RenderTarget)
    {
        target.BlendEnable = TRUE;
        target.SrcBlend = D3D11_BLEND_SRC_ALPHA;
        target.DestBlend = D3D11_BLEND_ONE;
        target.BlendOp = D3D11_BLEND_OP_ADD;
        target.SrcBlendAlpha = D3D11_BLEND_ONE;
        target.DestBlendAlpha = D3D11_BLEND_ONE;
        target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
        target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    }
    hr = device->CreateBlendState(&blendDesc, BlendState_.GetAddressOf());
    if (FAILED(hr) || BlendState_ == nullptr)
    {
        return cleanupFailure(FAILED(hr) ? hr : E_FAIL, "blendState", "CreateBlendState failed");
    }

    if (failInitStep(5U))
    {
        return cleanupFailure(simulatedHr, "depthStencilState", "Simulated depth-stencil state creation failure");
    }
    D3D11_DEPTH_STENCIL_DESC depthDesc{};
    depthDesc.DepthEnable = TRUE;
    depthDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    depthDesc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    depthDesc.StencilEnable = FALSE;
    depthDesc.StencilReadMask = D3D11_DEFAULT_STENCIL_READ_MASK;
    depthDesc.StencilWriteMask = D3D11_DEFAULT_STENCIL_WRITE_MASK;
    hr = device->CreateDepthStencilState(&depthDesc, DepthStencilState_.GetAddressOf());
    if (FAILED(hr) || DepthStencilState_ == nullptr)
    {
        return cleanupFailure(FAILED(hr) ? hr : E_FAIL, "depthStencilState", "CreateDepthStencilState failed");
    }

    if (failInitStep(6U))
    {
        return cleanupFailure(simulatedHr, "rasterizerState", "Simulated rasterizer state creation failure");
    }
    D3D11_RASTERIZER_DESC rasterDesc{};
    rasterDesc.FillMode = D3D11_FILL_SOLID;
    rasterDesc.CullMode = D3D11_CULL_NONE;
    rasterDesc.DepthClipEnable = TRUE;
    hr = device->CreateRasterizerState(&rasterDesc, RasterizerState_.GetAddressOf());
    if (FAILED(hr) || RasterizerState_ == nullptr)
    {
        return cleanupFailure(FAILED(hr) ? hr : E_FAIL, "rasterizerState", "CreateRasterizerState failed");
    }

    const auto pairState = [](const void* data, std::size_t size) -> int
    {
        if (data == nullptr && size == 0) return 0;
        if (data != nullptr && size > 0) return 1;
        return -1;
    };
    const std::array<std::pair<const void*, std::size_t>, 6> bloomPairs{{
        {bytecode.FullscreenVertexData, bytecode.FullscreenVertexSize},
        {bytecode.ClassicCompositePixelData, bytecode.ClassicCompositePixelSize},
        {bytecode.SoftPrefilterPixelData, bytecode.SoftPrefilterPixelSize},
        {bytecode.BlurXPixelData, bytecode.BlurXPixelSize},
        {bytecode.BlurYPixelData, bytecode.BlurYPixelSize},
        {bytecode.SoftCompositePixelData, bytecode.SoftCompositePixelSize}}};
    int presentPairs = 0;
    bool anyInvalidPair = false;
    for (const auto& pair : bloomPairs)
    {
        const int st = pairState(pair.first, pair.second);
        if (st == 1) ++presentPairs;
        else if (st < 0) anyInvalidPair = true;
    }
    if (anyInvalidPair || (presentPairs != 0 && presentPairs != 6))
    {
        return cleanupFailure(E_INVALIDARG, "bytecode", "Partial bloom shader bytecode configuration");
    }
    if (presentPairs == 6)
    {
        D3D11BloomShaderBytecode pipelineBytecode{};
        pipelineBytecode.FullscreenVertexData = bytecode.FullscreenVertexData;
        pipelineBytecode.FullscreenVertexSize = bytecode.FullscreenVertexSize;
        pipelineBytecode.ClassicCompositePixelData = bytecode.ClassicCompositePixelData;
        pipelineBytecode.ClassicCompositePixelSize = bytecode.ClassicCompositePixelSize;
        pipelineBytecode.SoftPrefilterPixelData = bytecode.SoftPrefilterPixelData;
        pipelineBytecode.SoftPrefilterPixelSize = bytecode.SoftPrefilterPixelSize;
        pipelineBytecode.BlurXPixelData = bytecode.BlurXPixelData;
        pipelineBytecode.BlurXPixelSize = bytecode.BlurXPixelSize;
        pipelineBytecode.BlurYPixelData = bytecode.BlurYPixelData;
        pipelineBytecode.BlurYPixelSize = bytecode.BlurYPixelSize;
        pipelineBytecode.SoftCompositePixelData = bytecode.SoftCompositePixelData;
        pipelineBytecode.SoftCompositePixelSize = bytecode.SoftCompositePixelSize;

        D3D11BloomFaultConfig pipelineFault{};
        pipelineFault.SimulatedFailureHresult = FaultConfig_.SimulatedFailureHresult;
        if (FaultConfig_.FailInitResourceIndex >= 7U)
        {
            pipelineFault.FailInitResourceIndex = FaultConfig_.FailInitResourceIndex - 6U;
        }
        BloomPipeline_.SetFaultConfigForTesting(pipelineFault);
        Result<Unit> pipelineInit = BloomPipeline_.Initialize(device, context, pipelineBytecode);
        BloomPipeline_.SetFaultConfigForTesting(D3D11BloomFaultConfig{});
        if (pipelineInit.HasError())
        {
            Error error = std::move(pipelineInit.Error());
            (void)Shutdown();
            return Result<Unit>::Failure(std::move(error));
        }
    }

    Initialized_ = true;
    DeviceLost_ = false;
    LastDeviceLostHr_ = 0;
    Stats_ = DiagnosticsSnapshot{};
    FaultMapCalls_ = 0;
    return Result<Unit>::Success(Unit{});
}

Result<Unit> D3D11StarRenderer::UploadCatalog(const Catalog& catalog)
{
    if (!Initialized_ || Device_ == nullptr || Context_ == nullptr)
    {
        return Fail<Unit>(ErrorCode::Unknown, "Renderer is not initialized", "renderer");
    }
    if (DeviceLost_)
    {
        const HRESULT code = LastDeviceLostHr_ != 0 ? LastDeviceLostHr_ : static_cast<HRESULT>(DXGI_ERROR_DEVICE_REMOVED);
        return Fail<Unit>(ErrorCode::Unknown, "Device removal latched", "device", static_cast<std::int64_t>(code));
    }

    const ValidationResult validation = CatalogValidator::Validate(catalog);
    if (!validation.IsValid())
    {
        return Fail<Unit>(ErrorCode::InvalidArgument, "Catalog failed validation", "catalog");
    }
    if (catalog.Stars.size() > kMaxCatalogStars)
    {
        return Fail<Unit>(ErrorCode::InvalidArgument, "Catalog exceeds maximum structured buffer size", "catalog.Stars");
    }

    const std::size_t count = catalog.Stars.size();
    if (count == 0)
    {
        CatalogSrv_.Reset();
        CatalogBuffer_.Reset();
        CatalogCount_ = 0;
        CachedCatalog_ = catalog;
        HasUploadedCatalog_ = true;
        Stats_.CatalogStarCount = 0;
        return Result<Unit>::Success(Unit{});
    }

    std::vector<GpuStarData> gpuStars(count);
    for (std::size_t i = 0; i < count; ++i)
    {
        const StarRecord& star = catalog.Stars[i];
        GpuStarData& out = gpuStars[i];
        out.SourceId = static_cast<std::uint32_t>(star.Id.Value & 0xFFFFFFFFULL);
        out.DistancePc = star.DistancePc;
        out.SpectralType = static_cast<std::uint32_t>(star.Spectral);
        out.Flags = star.Hero ? 1U : 0U;
        const Vector3 rotated = RotateCatalogDirection(star.Direction, catalog.Metadata.Rotation);
        out.Direction[0] = rotated.X;
        out.Direction[1] = rotated.Y;
        out.Direction[2] = rotated.Z;
        out.ApparentMagnitude = star.ApparentMagnitude;
        out.Color[0] = star.Color.R;
        out.Color[1] = star.Color.G;
        out.Color[2] = star.Color.B;
        out.TemperatureK = star.TemperatureK;
    }

    D3D11_BUFFER_DESC bufferDesc{};
    bufferDesc.ByteWidth = static_cast<UINT>(count * sizeof(GpuStarData));
    bufferDesc.Usage = D3D11_USAGE_DEFAULT;
    bufferDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    bufferDesc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    bufferDesc.StructureByteStride = static_cast<UINT>(sizeof(GpuStarData));

    D3D11_SUBRESOURCE_DATA initialData{};
    initialData.pSysMem = gpuStars.data();

    ComPtr<ID3D11Buffer> candidateBuffer;
    HRESULT hr = Device_->CreateBuffer(&bufferDesc, &initialData, candidateBuffer.GetAddressOf());
    if (FAILED(hr) || candidateBuffer == nullptr)
    {
        hr = FAILED(hr) ? hr : E_FAIL;
        NoteD3DFailure(hr);
        return Fail<Unit>(ErrorCode::Unknown, "Catalog buffer creation failed", "catalogBuffer", static_cast<std::int64_t>(hr));
    }

    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
    srvDesc.Format = DXGI_FORMAT_UNKNOWN;
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX;
    srvDesc.BufferEx.FirstElement = 0;
    srvDesc.BufferEx.NumElements = static_cast<UINT>(count);
    srvDesc.BufferEx.Flags = 0;

    ComPtr<ID3D11ShaderResourceView> candidateSrv;
    hr = Device_->CreateShaderResourceView(candidateBuffer.Get(), &srvDesc, candidateSrv.GetAddressOf());
    if (FAILED(hr) || candidateSrv == nullptr)
    {
        hr = FAILED(hr) ? hr : E_FAIL;
        NoteD3DFailure(hr);
        return Fail<Unit>(ErrorCode::Unknown, "Catalog SRV creation failed", "catalogSrv", static_cast<std::int64_t>(hr));
    }

    CatalogBuffer_ = std::move(candidateBuffer);
    CatalogSrv_ = std::move(candidateSrv);
    CatalogCount_ = static_cast<std::uint32_t>(count);
    CachedCatalog_ = catalog;
    HasUploadedCatalog_ = true;
    Stats_.CatalogStarCount = CatalogCount_;
    return Result<Unit>::Success(Unit{});
}

Result<Unit> D3D11StarRenderer::Resize(const RenderTargetSnapshot& targetSnapshot)
{
    if (targetSnapshot.Width == 0 || targetSnapshot.Height == 0)
    {
        return Fail<Unit>(ErrorCode::InvalidArgument, "Target dimensions must be positive", "targetSnapshot");
    }
    TargetWidth_ = targetSnapshot.Width;
    TargetHeight_ = targetSnapshot.Height;
    TargetDimensionsValid_ = true;
    Stats_.TargetWidth = TargetWidth_;
    Stats_.TargetHeight = TargetHeight_;
    Stats_.TargetDimensionsValid = true;
    return Result<Unit>::Success(Unit{});
}

Result<RenderMetrics> D3D11StarRenderer::Render(
    const Catalog& catalog,
    const RenderSettings& settings,
    const EngineFrame& frame)
{
    if (!Initialized_ || Device_ == nullptr || Context_ == nullptr)
    {
        return Fail<RenderMetrics>(ErrorCode::Unknown, "Renderer is not initialized", "renderer");
    }
    if (DeviceLost_)
    {
        Stats_.DeviceLost = true;
        const HRESULT code = LastDeviceLostHr_ != 0 ? LastDeviceLostHr_ : static_cast<HRESULT>(DXGI_ERROR_DEVICE_REMOVED);
        return Fail<RenderMetrics>(ErrorCode::Unknown, "Device removal latched", "device", static_cast<std::int64_t>(code));
    }

    D3D11StateScope scope(Context_);
    if (!scope.IsCaptured())
    {
        return Fail<RenderMetrics>(ErrorCode::Unknown, "D3D11 state capture failed", "context");
    }

    {
        UINT instanceCount = 0;
        ID3D11GeometryShader* gs = nullptr;
        Context_->GSGetShader(&gs, nullptr, &instanceCount);
        if (gs != nullptr)
        {
            gs->Release();
            return Fail<RenderMetrics>(ErrorCode::Unknown, "Non-null geometry shader bound; vanilla fallback", "gs");
        }

        ID3D11HullShader* hs = nullptr;
        Context_->HSGetShader(&hs, nullptr, &instanceCount);
        if (hs != nullptr)
        {
            hs->Release();
            return Fail<RenderMetrics>(ErrorCode::Unknown, "Non-null hull shader bound; vanilla fallback", "hs");
        }

        ID3D11DomainShader* ds = nullptr;
        Context_->DSGetShader(&ds, nullptr, &instanceCount);
        if (ds != nullptr)
        {
            ds->Release();
            return Fail<RenderMetrics>(ErrorCode::Unknown, "Non-null domain shader bound; vanilla fallback", "ds");
        }
    }

    if (!settings.IsFinite()
        || !RenderSettingsValidator::Validate(settings).IsValid()
        || settings.BloomMode != BloomMode::Game)
    {
        return Fail<RenderMetrics>(ErrorCode::InvalidArgument, "Render settings failed validation", "settings");
    }

    if (!frame.IsValid || !frame.HasTransforms || !frame.HasProjection || !frame.HasViewport
        || !frame.Targets.HasSceneColor || !frame.Targets.HasMotion || !frame.Targets.HasDepth
        || frame.Targets.SceneColorRtv == nullptr || frame.Targets.MotionRtv == nullptr
        || frame.Targets.DepthDsv == nullptr
        || frame.Targets.Width == 0 || frame.Targets.Height == 0
        || !ViewportValid(frame.Viewport)
        || !MatrixAllFinite(frame.CurrentViewProjection)
        || !MatrixAllFinite(frame.PreviousViewProjection)
        || !SkyRotationFinite(frame.CurrentSkyTransform)
        || !SkyRotationFinite(frame.PreviousSkyTransform))
    {
        return Fail<RenderMetrics>(ErrorCode::InvalidArgument, "Engine frame failed validation", "frame");
    }
    for (float fade : frame.SkyColorFade)
    {
        if (!std::isfinite(fade))
        {
            return Fail<RenderMetrics>(ErrorCode::InvalidArgument, "Sky color/fade must be finite", "frame.SkyColorFade");
        }
    }

    float invTanHalfFovY = 0.0F;
    if (!ComputeInvTanHalfFovY(frame.CurrentViewProjection, invTanHalfFovY))
    {
        return Fail<RenderMetrics>(ErrorCode::InvalidArgument, "Invalid perspective FOV scale in view-projection", "frame.CurrentViewProjection");
    }

    ID3D11RenderTargetView* const sceneRtv =
        reinterpret_cast<ID3D11RenderTargetView*>(const_cast<void*>(frame.Targets.SceneColorRtv));
    ID3D11RenderTargetView* const motionRtv =
        reinterpret_cast<ID3D11RenderTargetView*>(const_cast<void*>(frame.Targets.MotionRtv));
    ID3D11DepthStencilView* const dsv =
        reinterpret_cast<ID3D11DepthStencilView*>(const_cast<void*>(frame.Targets.DepthDsv));

    if (!ViewOnDevice(sceneRtv, Device_) || !ViewOnDevice(motionRtv, Device_) || !ViewOnDevice(dsv, Device_))
    {
        return Fail<RenderMetrics>(ErrorCode::InvalidArgument, "Borrowed render views do not belong to renderer device", "frame.Targets");
    }

    bool uploadedThisCall = false;
    if (!HasUploadedCatalog_ || !(catalog == CachedCatalog_))
    {
        Result<Unit> upload = UploadCatalog(catalog);
        if (upload.HasError())
        {
            return Result<RenderMetrics>::Failure(std::move(upload.Error()));
        }
        uploadedThisCall = true;
    }

    StarSplatConstantsData constants{};
    std::memcpy(constants.CurrentViewProj, frame.CurrentViewProjection.Values.data(), sizeof(constants.CurrentViewProj));
    std::memcpy(constants.PreviousViewProj, frame.PreviousViewProjection.Values.data(), sizeof(constants.PreviousViewProj));
    FillSkyRows(frame.CurrentSkyTransform, constants.CurrentSkyRow0, constants.CurrentSkyRow1, constants.CurrentSkyRow2);
    FillSkyRows(frame.PreviousSkyTransform, constants.PreviousSkyRow0, constants.PreviousSkyRow1, constants.PreviousSkyRow2);
    constants.TargetSize[0] = static_cast<float>(frame.Targets.Width);
    constants.TargetSize[1] = static_cast<float>(frame.Targets.Height);
    constants.InvTanHalfFovY = invTanHalfFovY;
    constants.StarSizeMode = static_cast<std::int32_t>(settings.SizeMode);
    constants.Exposure = settings.Exposure;
    constants.AngularSigmaArcmin = settings.AngularSigma;
    constants.LegacyPixelSigma = settings.LegacyPixelSigma;
    constants.CatalogCount = CatalogCount_;
    std::memcpy(constants.FadeRGBA, frame.SkyColorFade.data(), sizeof(constants.FadeRGBA));

    ++FaultMapCalls_;
    if (FaultConfig_.FailMapCallIndex != 0 && FaultConfig_.FailMapCallIndex == FaultMapCalls_)
    {
        const HRESULT simulatedHr = static_cast<HRESULT>(FaultConfig_.SimulatedFailureHresult);
        NoteD3DFailure(simulatedHr);
        return Fail<RenderMetrics>(ErrorCode::Unknown, "Constant buffer Map failed (simulated)", "constantBuffer.Map", static_cast<std::int64_t>(simulatedHr));
    }

    D3D11_MAPPED_SUBRESOURCE mapped{};
    HRESULT hr = Context_->Map(ConstantBuffer_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    if (FAILED(hr))
    {
        NoteD3DFailure(hr);
        return Fail<RenderMetrics>(ErrorCode::Unknown, "Constant buffer Map failed", "constantBuffer.Map", static_cast<std::int64_t>(hr));
    }
    if (mapped.pData == nullptr)
    {
        Context_->Unmap(ConstantBuffer_.Get(), 0);
        NoteD3DFailure(E_FAIL);
        return Fail<RenderMetrics>(ErrorCode::Unknown, "Constant buffer Map returned null pointer", "constantBuffer.Map", static_cast<std::int64_t>(E_FAIL));
    }
    std::memcpy(mapped.pData, &constants, sizeof(constants));
    Context_->Unmap(ConstantBuffer_.Get(), 0);

    Stats_.FrameSequence = frame.Sequence;
    Stats_.CatalogStarCount = CatalogCount_;
    Stats_.TargetWidth = frame.Targets.Width;
    Stats_.TargetHeight = frame.Targets.Height;
    Stats_.TargetDimensionsValid = true;
    Stats_.DeviceLost = false;

    RenderMetrics metrics{};
    metrics.FrameSequence = frame.Sequence;
    metrics.CatalogStarCount = CatalogCount_;
    metrics.TargetWidth = frame.Targets.Width;
    metrics.TargetHeight = frame.Targets.Height;
    metrics.UploadedCatalogThisCall = uploadedThisCall;

    if (CatalogCount_ == 0)
    {
        return Result<RenderMetrics>::Success(metrics);
    }

    const D3D11_VIEWPORT viewport{
        frame.Viewport.TopLeftX,
        frame.Viewport.TopLeftY,
        frame.Viewport.Width,
        frame.Viewport.Height,
        frame.Viewport.MinDepth,
        frame.Viewport.MaxDepth};
    const float blendFactor[4] = {1.0F, 1.0F, 1.0F, 1.0F};
    ID3D11RenderTargetView* rtvs[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
    rtvs[0] = sceneRtv;
    rtvs[1] = motionRtv;
    ID3D11Buffer* constantBuffer = ConstantBuffer_.Get();
    ID3D11ShaderResourceView* catalogSrv = CatalogSrv_.Get();

    Context_->RSSetViewports(1, &viewport);
    Context_->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rtvs, dsv);
    Context_->OMSetBlendState(BlendState_.Get(), blendFactor, 0xFFFFFFFFU);
    Context_->OMSetDepthStencilState(DepthStencilState_.Get(), 0);
    Context_->RSSetState(RasterizerState_.Get());
    Context_->IASetInputLayout(nullptr);
    Context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    Context_->VSSetConstantBuffers(0, 1, &constantBuffer);
    Context_->PSSetConstantBuffers(0, 1, &constantBuffer);
    Context_->VSSetShader(StarSplatVS_.Get(), nullptr, 0);
    Context_->PSSetShader(StarSplatPS_.Get(), nullptr, 0);
    Context_->VSSetShaderResources(0, 1, &catalogSrv);
    Context_->DrawInstanced(6, CatalogCount_, 0, 0);

    metrics.DidDraw = true;
    metrics.DrawnInstanceCount = CatalogCount_;
    return Result<RenderMetrics>::Success(metrics);
}

DiagnosticsSnapshot D3D11StarRenderer::ReadStatistics() const
{
    return Stats_;
}

Result<Unit> D3D11StarRenderer::Shutdown()
{
    (void)BloomPipeline_.Shutdown();
    CatalogSrv_.Reset();
    CatalogBuffer_.Reset();
    ConstantBuffer_.Reset();
    BlendState_.Reset();
    DepthStencilState_.Reset();
    RasterizerState_.Reset();
    StarSplatPS_.Reset();
    StarSplatVS_.Reset();

    Device_ = nullptr;
    Context_ = nullptr;
    CachedCatalog_ = Catalog{};
    HasUploadedCatalog_ = false;
    Initialized_ = false;
    DeviceLost_ = false;
    LastDeviceLostHr_ = 0;
    CatalogCount_ = 0;
    TargetWidth_ = 0;
    TargetHeight_ = 0;
    TargetDimensionsValid_ = false;
    FaultMapCalls_ = 0;
    Stats_ = DiagnosticsSnapshot{};
    return Result<Unit>::Success(Unit{});
}

void D3D11StarRenderer::SetFaultConfigForTesting(const D3D11StarFaultConfig& config) noexcept
{
    FaultConfig_ = config;
    FaultMapCalls_ = 0;
}

Result<RenderMetrics> D3D11StarRenderer::RenderPostExtraction(
    const Catalog& catalog,
    const RenderSettings& settings,
    const EngineFrame& frame)
{
    if (!Initialized_ || Device_ == nullptr || Context_ == nullptr)
    {
        return Fail<RenderMetrics>(ErrorCode::Unknown, "Renderer is not initialized", "renderer");
    }
    if (DeviceLost_)
    {
        Stats_.DeviceLost = true;
        const HRESULT code = LastDeviceLostHr_ != 0 ? LastDeviceLostHr_ : static_cast<HRESULT>(DXGI_ERROR_DEVICE_REMOVED);
        return Fail<RenderMetrics>(ErrorCode::Unknown, "Device removal latched", "device", static_cast<std::int64_t>(code));
    }

    D3D11StateScope scope(Context_);
    if (!scope.IsCaptured())
    {
        return Fail<RenderMetrics>(ErrorCode::Unknown, "D3D11 state capture failed", "context");
    }

    {
        UINT instanceCount = 0;
        ID3D11GeometryShader* gs = nullptr;
        Context_->GSGetShader(&gs, nullptr, &instanceCount);
        if (gs != nullptr)
        {
            gs->Release();
            return Fail<RenderMetrics>(ErrorCode::Unknown, "Non-null geometry shader bound; vanilla fallback", "gs");
        }
        ID3D11HullShader* hs = nullptr;
        Context_->HSGetShader(&hs, nullptr, &instanceCount);
        if (hs != nullptr)
        {
            hs->Release();
            return Fail<RenderMetrics>(ErrorCode::Unknown, "Non-null hull shader bound; vanilla fallback", "hs");
        }
        ID3D11DomainShader* ds = nullptr;
        Context_->DSGetShader(&ds, nullptr, &instanceCount);
        if (ds != nullptr)
        {
            ds->Release();
            return Fail<RenderMetrics>(ErrorCode::Unknown, "Non-null domain shader bound; vanilla fallback", "ds");
        }
    }

    if (!settings.IsFinite() || !RenderSettingsValidator::Validate(settings).IsValid()
        || (settings.BloomMode != BloomMode::Custom && settings.BloomMode != BloomMode::Off))
    {
        return Fail<RenderMetrics>(ErrorCode::InvalidArgument, "Post-extraction settings must be valid Custom or Off", "settings");
    }
    if (settings.BloomMode == BloomMode::Custom && !BloomPipeline_.IsInitialized())
    {
        return Fail<RenderMetrics>(ErrorCode::Unknown, "Bloom pipeline shaders are not initialized", "bloomPipeline");
    }

    if (!frame.HasTransforms || !frame.HasProjection
        || !frame.Targets.HasSceneColor || !frame.Targets.HasMotion || !frame.Targets.HasDepth
        || frame.Targets.SceneColorRtv == nullptr || frame.Targets.MotionRtv == nullptr
        || frame.Targets.DepthDsv == nullptr
        || frame.Targets.Width == 0 || frame.Targets.Height == 0
        || !MatrixAllFinite(frame.CurrentViewProjection)
        || !MatrixAllFinite(frame.PreviousViewProjection)
        || !SkyRotationFinite(frame.CurrentSkyTransform)
        || !SkyRotationFinite(frame.PreviousSkyTransform))
    {
        return Fail<RenderMetrics>(ErrorCode::InvalidArgument, "Post-extraction frame failed validation", "frame");
    }
    for (float fade : frame.SkyColorFade)
    {
        if (!std::isfinite(fade))
        {
            return Fail<RenderMetrics>(ErrorCode::InvalidArgument, "Sky color/fade must be finite", "frame.SkyColorFade");
        }
    }

    float invTanHalfFovY = 0.0F;
    if (!ComputeInvTanHalfFovY(frame.CurrentViewProjection, invTanHalfFovY))
    {
        return Fail<RenderMetrics>(ErrorCode::InvalidArgument, "Invalid perspective FOV scale in view-projection", "frame.CurrentViewProjection");
    }

    ID3D11RenderTargetView* const sceneRtv =
        reinterpret_cast<ID3D11RenderTargetView*>(const_cast<void*>(frame.Targets.SceneColorRtv));
    ID3D11RenderTargetView* const motionRtv =
        reinterpret_cast<ID3D11RenderTargetView*>(const_cast<void*>(frame.Targets.MotionRtv));
    ID3D11DepthStencilView* const dsv =
        reinterpret_cast<ID3D11DepthStencilView*>(const_cast<void*>(frame.Targets.DepthDsv));

    if (!ViewOnDevice(sceneRtv, Device_) || !ViewOnDevice(motionRtv, Device_) || !ViewOnDevice(dsv, Device_))
    {
        return Fail<RenderMetrics>(ErrorCode::InvalidArgument, "Borrowed render views do not belong to renderer device", "frame.Targets");
    }

    std::uint32_t targetW = 0;
    std::uint32_t targetH = 0;
    {
        ID3D11Resource* sceneResource = nullptr;
        sceneRtv->GetResource(&sceneResource);
        if (sceneResource == nullptr)
        {
            return Fail<RenderMetrics>(ErrorCode::InvalidArgument, "Scene RTV resource is null", "frame.Targets.SceneColorRtv");
        }
        D3D11_RESOURCE_DIMENSION dimension = D3D11_RESOURCE_DIMENSION_UNKNOWN;
        sceneResource->GetType(&dimension);
        if (dimension == D3D11_RESOURCE_DIMENSION_TEXTURE2D)
        {
            D3D11_TEXTURE2D_DESC textureDesc{};
            static_cast<ID3D11Texture2D*>(sceneResource)->GetDesc(&textureDesc);
            targetW = textureDesc.Width;
            targetH = textureDesc.Height;
        }
        sceneResource->Release();
    }
    if (targetW == 0 || targetH == 0)
    {
        return Fail<RenderMetrics>(ErrorCode::InvalidArgument, "Scene RTV is not a valid 2D target", "frame.Targets.SceneColorRtv");
    }

    bool uploadedThisCall = false;
    if (!HasUploadedCatalog_ || !(catalog == CachedCatalog_))
    {
        Result<Unit> upload = UploadCatalog(catalog);
        if (upload.HasError())
        {
            return Result<RenderMetrics>::Failure(std::move(upload.Error()));
        }
        uploadedThisCall = true;
    }

    StarSplatConstantsData constants{};
    std::memcpy(constants.CurrentViewProj, frame.CurrentViewProjection.Values.data(), sizeof(constants.CurrentViewProj));
    std::memcpy(constants.PreviousViewProj, frame.PreviousViewProjection.Values.data(), sizeof(constants.PreviousViewProj));
    FillSkyRows(frame.CurrentSkyTransform, constants.CurrentSkyRow0, constants.CurrentSkyRow1, constants.CurrentSkyRow2);
    FillSkyRows(frame.PreviousSkyTransform, constants.PreviousSkyRow0, constants.PreviousSkyRow1, constants.PreviousSkyRow2);
    constants.TargetSize[0] = static_cast<float>(targetW);
    constants.TargetSize[1] = static_cast<float>(targetH);
    constants.InvTanHalfFovY = invTanHalfFovY;
    constants.StarSizeMode = static_cast<std::int32_t>(settings.SizeMode);
    constants.Exposure = settings.Exposure;
    constants.AngularSigmaArcmin = settings.AngularSigma;
    constants.LegacyPixelSigma = settings.LegacyPixelSigma;
    constants.CatalogCount = CatalogCount_;
    std::memcpy(constants.FadeRGBA, frame.SkyColorFade.data(), sizeof(constants.FadeRGBA));

    const bool isCustom = settings.BloomMode == BloomMode::Custom;
    if (isCustom)
    {
        Result<Unit> prepared = BloomPipeline_.PrepareFrame(settings, targetW, targetH);
        if (prepared.HasError())
        {
            return Result<RenderMetrics>::Failure(std::move(prepared.Error()));
        }
    }

    Result<Unit> mappedSplat = MapPostSplatConstants(constants);
    if (mappedSplat.HasError())
    {
        return Result<RenderMetrics>::Failure(std::move(mappedSplat.Error()));
    }

    Stats_.FrameSequence = frame.Sequence;
    Stats_.CatalogStarCount = CatalogCount_;
    Stats_.TargetWidth = targetW;
    Stats_.TargetHeight = targetH;
    Stats_.TargetDimensionsValid = true;
    Stats_.DeviceLost = false;

    RenderMetrics metrics{};
    metrics.FrameSequence = frame.Sequence;
    metrics.CatalogStarCount = CatalogCount_;
    metrics.TargetWidth = targetW;
    metrics.TargetHeight = targetH;
    metrics.UploadedCatalogThisCall = uploadedThisCall;

    if (!isCustom)
    {
        BloomPipeline_.ReleasePrivateTargets();
    }

    if (CatalogCount_ == 0)
    {
        return Result<RenderMetrics>::Success(metrics);
    }

    const D3D11_VIEWPORT viewport{0.0F, 0.0F, static_cast<float>(targetW), static_cast<float>(targetH), 0.0F, 1.0F};
    const float blendFactor[4] = {1.0F, 1.0F, 1.0F, 1.0F};
    ID3D11RenderTargetView* rtvs[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
    ID3D11Buffer* constantBuffer = ConstantBuffer_.Get();
    ID3D11ShaderResourceView* catalogSrv = CatalogSrv_.Get();

    Context_->RSSetViewports(1, &viewport);
    Context_->OMSetBlendState(BlendState_.Get(), blendFactor, 0xFFFFFFFFU);
    Context_->OMSetDepthStencilState(DepthStencilState_.Get(), 0);
    Context_->RSSetState(RasterizerState_.Get());
    Context_->IASetInputLayout(nullptr);
    Context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    Context_->VSSetConstantBuffers(0, 1, &constantBuffer);
    Context_->PSSetConstantBuffers(0, 1, &constantBuffer);
    Context_->VSSetShader(StarSplatVS_.Get(), nullptr, 0);
    Context_->PSSetShader(StarSplatPS_.Get(), nullptr, 0);

    if (isCustom)
    {
        ID3D11RenderTargetView* privateHdrRtv = BloomPipeline_.GetStarHdrRtv();
        if (privateHdrRtv == nullptr)
        {
            return Fail<RenderMetrics>(ErrorCode::Unknown, "Private star HDR target is missing", "privateHdrRtv");
        }
        ID3D11ShaderResourceView* nullSrvs[2] = {nullptr, nullptr};
        Context_->PSSetShaderResources(0, 2, nullSrvs);
        const float hdrClear[4] = {0.0F, 0.0F, 0.0F, 0.0F};
        Context_->ClearRenderTargetView(privateHdrRtv, hdrClear);

        rtvs[0] = privateHdrRtv;
        rtvs[1] = motionRtv;
        Context_->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rtvs, dsv);
        Context_->VSSetShaderResources(0, 1, &catalogSrv);
        Context_->DrawInstanced(6, CatalogCount_, 0, 0);

        Context_->PSSetShaderResources(0, 2, nullSrvs);
        Result<Unit> executed = BloomPipeline_.ExecuteCustomPasses(sceneRtv, targetW, targetH, settings);
        if (executed.HasError())
        {
            return Result<RenderMetrics>::Failure(std::move(executed.Error()));
        }
    }
    else
    {
        rtvs[0] = sceneRtv;
        rtvs[1] = motionRtv;
        Context_->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rtvs, dsv);
        Context_->VSSetShaderResources(0, 1, &catalogSrv);
        Context_->DrawInstanced(6, CatalogCount_, 0, 0);
    }

    const HRESULT removedHr = Device_->GetDeviceRemovedReason();
    if (FAILED(removedHr))
    {
        NoteD3DFailure(removedHr);
        return Fail<RenderMetrics>(ErrorCode::Unknown, "Device removed during post-extraction rendering", "device",
            static_cast<std::int64_t>(removedHr));
    }

    metrics.DidDraw = true;
    metrics.DrawnInstanceCount = CatalogCount_;
    return Result<RenderMetrics>::Success(metrics);
}

Result<Unit> D3D11StarRenderer::MapPostSplatConstants(const StarSplatConstantsData& constants)
{
    ++FaultMapCalls_;
    if (FaultConfig_.FailMapCallIndex != 0 && FaultConfig_.FailMapCallIndex == FaultMapCalls_)
    {
        const HRESULT simulatedHr = static_cast<HRESULT>(FaultConfig_.SimulatedFailureHresult);
        NoteD3DFailure(simulatedHr);
        return Fail<Unit>(ErrorCode::Unknown, "Splat constant buffer Map failed (simulated)", "constantBuffer.Map",
            static_cast<std::int64_t>(simulatedHr));
    }

    D3D11_MAPPED_SUBRESOURCE mapped{};
    const HRESULT hr = Context_->Map(ConstantBuffer_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    if (FAILED(hr))
    {
        NoteD3DFailure(hr);
        return Fail<Unit>(ErrorCode::Unknown, "Splat constant buffer Map failed", "constantBuffer.Map",
            static_cast<std::int64_t>(hr));
    }
    if (mapped.pData == nullptr)
    {
        Context_->Unmap(ConstantBuffer_.Get(), 0);
        NoteD3DFailure(E_FAIL);
        return Fail<Unit>(ErrorCode::Unknown, "Splat constant buffer Map returned null", "constantBuffer.Map",
            static_cast<std::int64_t>(E_FAIL));
    }
    std::memcpy(mapped.pData, &constants, sizeof(constants));
    Context_->Unmap(ConstantBuffer_.Get(), 0);
    return Result<Unit>::Success(Unit{});
}

D3D11BloomPipeline& D3D11StarRenderer::GetBloomPipeline() noexcept { return BloomPipeline_; }
const D3D11BloomPipeline& D3D11StarRenderer::GetBloomPipeline() const noexcept { return BloomPipeline_; }

void D3D11StarRenderer::NoteD3DFailure(HRESULT hr) noexcept
{
    Stats_.LastPlatformCode = static_cast<std::int64_t>(hr);
    Stats_.LastPlatformCodeValid = true;

    const bool removedHr = hr == static_cast<HRESULT>(DXGI_ERROR_DEVICE_REMOVED)
        || hr == static_cast<HRESULT>(DXGI_ERROR_DEVICE_RESET)
        || hr == static_cast<HRESULT>(DXGI_ERROR_DEVICE_HUNG);
    HRESULT reason = S_OK;
    if (Device_ != nullptr)
    {
        reason = Device_->GetDeviceRemovedReason();
    }
    if (removedHr || FAILED(reason))
    {
        DeviceLost_ = true;
        LastDeviceLostHr_ = FAILED(reason) ? reason : hr;
    }
    Stats_.DeviceLost = DeviceLost_;
}

}
