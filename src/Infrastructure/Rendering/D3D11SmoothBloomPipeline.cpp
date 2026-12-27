#include "Infrastructure/Rendering/D3D11SmoothBloomPipeline.h"

#include "Infrastructure/Rendering/D3D11StateScope.h"

#include <cstring>
#include <optional>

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

    bool HasBytecode(const void* data, std::size_t size) noexcept
    {
        return data != nullptr && size > 0;
    }

    template <typename T>
    bool ViewOnDevice(T* view, ID3D11Device* device) noexcept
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

    bool GetTexture2D(ID3D11RenderTargetView* rtv, ComPtr<ID3D11Texture2D>& outTex, D3D11_TEXTURE2D_DESC& desc) noexcept
    {
        if (rtv == nullptr)
        {
            return false;
        }
        ComPtr<ID3D11Resource> resource;
        rtv->GetResource(resource.GetAddressOf());
        if (!resource || FAILED(resource.As(&outTex)) || !outTex)
        {
            return false;
        }
        outTex->GetDesc(&desc);
        return desc.Width > 0 && desc.Height > 0;
    }

    bool GetTexture2D(ID3D11ShaderResourceView* srv, ComPtr<ID3D11Texture2D>& outTex, D3D11_TEXTURE2D_DESC& desc) noexcept
    {
        if (srv == nullptr)
        {
            return false;
        }
        ComPtr<ID3D11Resource> resource;
        srv->GetResource(resource.GetAddressOf());
        if (!resource || FAILED(resource.As(&outTex)) || !outTex)
        {
            return false;
        }
        outTex->GetDesc(&desc);
        return desc.Width > 0 && desc.Height > 0;
    }

    bool HasNoGsHsDs(ID3D11DeviceContext* context) noexcept
    {
        UINT instanceCount = 0;
        ID3D11GeometryShader* gs = nullptr;
        context->GSGetShader(&gs, nullptr, &instanceCount);
        if (gs != nullptr)
        {
            gs->Release();
            return false;
        }

        ID3D11HullShader* hs = nullptr;
        context->HSGetShader(&hs, nullptr, &instanceCount);
        if (hs != nullptr)
        {
            hs->Release();
            return false;
        }

        ID3D11DomainShader* ds = nullptr;
        context->DSGetShader(&ds, nullptr, &instanceCount);
        if (ds != nullptr)
        {
            ds->Release();
            return false;
        }
        return true;
    }

    std::uint32_t ComputeLevelCount(
        std::uint32_t baseWidth,
        std::uint32_t baseHeight,
        std::array<std::uint32_t, D3D11SmoothBloomPipeline::MaxLevels>& dimsW,
        std::array<std::uint32_t, D3D11SmoothBloomPipeline::MaxLevels>& dimsH) noexcept
    {
        for (std::uint32_t i = 0; i < D3D11SmoothBloomPipeline::MaxLevels; ++i)
        {
            dimsW[i] = (baseWidth >> i) == 0 ? 1U : (baseWidth >> i);
            dimsH[i] = (baseHeight >> i) == 0 ? 1U : (baseHeight >> i);
        }
        std::uint32_t count = D3D11SmoothBloomPipeline::MinLevels;
        while (count < D3D11SmoothBloomPipeline::MaxLevels)
        {
            const std::uint32_t nextW = dimsW[count];
            const std::uint32_t nextH = dimsH[count];
            const std::uint32_t minNext = nextW < nextH ? nextW : nextH;
            if (minNext < 8U)
            {
                break;
            }
            ++count;
        }
        return count;
    }
}

namespace StarrySkies
{

D3D11SmoothBloomPipeline::D3D11SmoothBloomPipeline() noexcept = default;

D3D11SmoothBloomPipeline::~D3D11SmoothBloomPipeline()
{
    (void)Shutdown();
}

Result<Unit> D3D11SmoothBloomPipeline::Initialize(
    ID3D11Device* device,
    ID3D11DeviceContext* context,
    const D3D11SmoothBloomShaderBytecode& bytecode)
{
    (void)Shutdown();

    if (device == nullptr || context == nullptr || context->GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE)
    {
        return Fail<Unit>(ErrorCode::InvalidArgument, "Immediate context and device must be non-null", "context");
    }
    ComPtr<ID3D11Device> contextDevice;
    context->GetDevice(contextDevice.GetAddressOf());
    if (contextDevice.Get() != device)
    {
        return Fail<Unit>(ErrorCode::InvalidArgument, "Context belongs to a different device", "context");
    }

    if (!HasBytecode(bytecode.FullscreenVertexData, bytecode.FullscreenVertexSize)
        || !HasBytecode(bytecode.DownsamplePixelData, bytecode.DownsamplePixelSize)
        || !HasBytecode(bytecode.UpsamplePixelData, bytecode.UpsamplePixelSize))
    {
        return Fail<Unit>(ErrorCode::InvalidArgument, "All three smooth bloom shader bytecodes are required", "bytecode");
    }

    Device_ = device;
    Context_ = context;

    const auto failStep = [this](std::uint32_t index) -> bool
    {
        return FaultConfig_.FailInitResourceIndex != 0 && FaultConfig_.FailInitResourceIndex == index;
    };
    const HRESULT simulatedHr = static_cast<HRESULT>(FaultConfig_.SimulatedFailureHresult);
    const auto cleanupFailure = [this](HRESULT hr, const char* field, const char* message) -> Result<Unit>
    {
        NoteD3DFailure(hr);
        (void)Shutdown();
        return Fail<Unit>(ErrorCode::Unknown, message, field, static_cast<std::int64_t>(hr));
    };

    if (failStep(1U))
        return cleanupFailure(simulatedHr, "fullscreenVS", "Simulated fullscreen VS creation failure");
    HRESULT hr = device->CreateVertexShader(
        bytecode.FullscreenVertexData, bytecode.FullscreenVertexSize, nullptr, FullscreenVS_.GetAddressOf());
    if (FAILED(hr) || !FullscreenVS_)
        return cleanupFailure(FAILED(hr) ? hr : E_FAIL, "fullscreenVS", "CreateVertexShader failed");

    if (failStep(2U))
        return cleanupFailure(simulatedHr, "downsamplePS", "Simulated downsample PS creation failure");
    hr = device->CreatePixelShader(
        bytecode.DownsamplePixelData, bytecode.DownsamplePixelSize, nullptr, DownsamplePS_.GetAddressOf());
    if (FAILED(hr) || !DownsamplePS_)
        return cleanupFailure(FAILED(hr) ? hr : E_FAIL, "downsamplePS", "CreatePixelShader downsample failed");

    if (failStep(3U))
        return cleanupFailure(simulatedHr, "upsamplePS", "Simulated upsample PS creation failure");
    hr = device->CreatePixelShader(
        bytecode.UpsamplePixelData, bytecode.UpsamplePixelSize, nullptr, UpsamplePS_.GetAddressOf());
    if (FAILED(hr) || !UpsamplePS_)
        return cleanupFailure(FAILED(hr) ? hr : E_FAIL, "upsamplePS", "CreatePixelShader upsample failed");

    D3D11_BUFFER_DESC cbDesc{};
    cbDesc.ByteWidth = sizeof(SmoothDownsampleConstantsData);
    cbDesc.Usage = D3D11_USAGE_DYNAMIC;
    cbDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    for (std::uint32_t i = 0; i < MaxLevels; ++i)
    {
        if (failStep(4U + i))
            return cleanupFailure(simulatedHr, "downCB", "Simulated downsample CB creation failure");
        hr = device->CreateBuffer(&cbDesc, nullptr, DownCB_[i].GetAddressOf());
        if (FAILED(hr) || !DownCB_[i])
            return cleanupFailure(FAILED(hr) ? hr : E_FAIL, "downCB", "Downsample constant buffer creation failed");
    }

    cbDesc.ByteWidth = sizeof(SmoothUpsampleConstantsData);
    for (std::uint32_t i = 0; i < MaxLevels; ++i)
    {
        if (failStep(11U + i))
            return cleanupFailure(simulatedHr, "upCB", "Simulated upsample CB creation failure");
        hr = device->CreateBuffer(&cbDesc, nullptr, UpCB_[i].GetAddressOf());
        if (FAILED(hr) || !UpCB_[i])
            return cleanupFailure(FAILED(hr) ? hr : E_FAIL, "upCB", "Upsample constant buffer creation failed");
    }

    if (failStep(18U))
        return cleanupFailure(simulatedHr, "linearSampler", "Simulated linear sampler creation failure");
    D3D11_SAMPLER_DESC samplerDesc{};
    samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
    samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
    hr = device->CreateSamplerState(&samplerDesc, LinearSampler_.GetAddressOf());
    if (FAILED(hr) || !LinearSampler_)
        return cleanupFailure(FAILED(hr) ? hr : E_FAIL, "linearSampler", "CreateSamplerState failed");

    if (failStep(19U))
        return cleanupFailure(simulatedHr, "depthState", "Simulated bloom depth state creation failure");
    D3D11_DEPTH_STENCIL_DESC depthDesc{};
    depthDesc.DepthEnable = FALSE;
    depthDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    depthDesc.DepthFunc = D3D11_COMPARISON_ALWAYS;
    depthDesc.StencilEnable = FALSE;
    depthDesc.StencilReadMask = D3D11_DEFAULT_STENCIL_READ_MASK;
    depthDesc.StencilWriteMask = D3D11_DEFAULT_STENCIL_WRITE_MASK;
    hr = device->CreateDepthStencilState(&depthDesc, DepthState_.GetAddressOf());
    if (FAILED(hr) || !DepthState_)
        return cleanupFailure(FAILED(hr) ? hr : E_FAIL, "depthState", "CreateDepthStencilState failed");

    if (failStep(20U))
        return cleanupFailure(simulatedHr, "rasterizerState", "Simulated bloom rasterizer creation failure");
    D3D11_RASTERIZER_DESC rasterDesc{};
    rasterDesc.FillMode = D3D11_FILL_SOLID;
    rasterDesc.CullMode = D3D11_CULL_NONE;
    rasterDesc.DepthClipEnable = TRUE;
    hr = device->CreateRasterizerState(&rasterDesc, RasterizerState_.GetAddressOf());
    if (FAILED(hr) || !RasterizerState_)
        return cleanupFailure(FAILED(hr) ? hr : E_FAIL, "rasterizerState", "CreateRasterizerState failed");

    Initialized_ = true;
    DeviceLost_ = false;
    HalfOutputValid_ = false;
    LastDeviceLostHr_ = 0;
    LastPlatformCode_ = 0;
    HasLastPlatformCode_ = false;
    TargetTextureCreations_ = 0;
    SceneSrvCreations_ = 0;
    FaultMapCalls_ = 0;
    return Result<Unit>::Success(Unit{});
}

Result<Unit> D3D11SmoothBloomPipeline::EnsureTargets(std::uint32_t baseWidth, std::uint32_t baseHeight)
{
    if (!Initialized_ || Device_ == nullptr || Context_ == nullptr)
    {
        return Fail<Unit>(ErrorCode::Unknown, "Smooth bloom pipeline is not initialized", "smoothBloomPipeline");
    }
    if (DeviceLost_)
    {
        return Fail<Unit>(ErrorCode::Unknown, "Smooth bloom pipeline device removal latched", "device",
            static_cast<std::int64_t>(LastDeviceLostHr_));
    }
    if (baseWidth == 0 || baseHeight == 0)
    {
        return Fail<Unit>(ErrorCode::InvalidArgument, "Base target dimensions must be positive", "baseDimensions");
    }

    std::array<std::uint32_t, MaxLevels> dimsW{};
    std::array<std::uint32_t, MaxLevels> dimsH{};
    const std::uint32_t levels = ComputeLevelCount(baseWidth, baseHeight, dimsW, dimsH);

    bool complete = true;
    for (std::uint32_t i = 0; i < levels; ++i)
    {
        if (!ChainA_[i].Texture || !ChainA_[i].Rtv || !ChainA_[i].Srv)
        {
            complete = false;
        }
    }
    for (std::uint32_t i = 0; i + 1 < levels; ++i)
    {
        if (!ChainB_[i].Texture || !ChainB_[i].Rtv || !ChainB_[i].Srv)
        {
            complete = false;
        }
    }
    if (complete && BaseWidth_ == baseWidth && BaseHeight_ == baseHeight && LevelCount_ == levels)
    {
        return Result<Unit>::Success(Unit{});
    }

    std::array<float, MaxLevels> nextWeights{};
    double doubleWeights[MaxLevels]{};
    double weight = 1.0;
    double weightSum = 0.0;
    for (std::uint32_t i = levels; i-- > 1U;)
    {
        doubleWeights[i] = weight;
        weightSum += weight;
        weight *= 1.5;
    }
    for (std::uint32_t i = 1; i < levels; ++i)
    {
        doubleWeights[i] /= weightSum;
    }
    for (std::uint32_t i = 0; i < levels; ++i)
    {
        nextWeights[i] = static_cast<float>(doubleWeights[i]);
    }

    std::array<Target, MaxLevels> candA{};
    std::array<Target, MaxLevels> candB{};
    std::uint32_t step = 0;
    const HRESULT simulatedHr = static_cast<HRESULT>(FaultConfig_.SimulatedFailureHresult);

    const auto createTarget = [this, &step, simulatedHr](
        std::uint32_t w, std::uint32_t h, Target& out) -> HRESULT
    {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = w;
        desc.Height = h;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R11G11B10_FLOAT;
        desc.SampleDesc.Count = 1;
        desc.SampleDesc.Quality = 0;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

        ++step;
        if (FaultConfig_.FailTargetResourceIndex != 0 && FaultConfig_.FailTargetResourceIndex == step)
            return static_cast<HRESULT>(simulatedHr);
        HRESULT hr = Device_->CreateTexture2D(&desc, nullptr, out.Texture.GetAddressOf());
        if (FAILED(hr) || !out.Texture)
            return FAILED(hr) ? hr : E_FAIL;

        ++step;
        if (FaultConfig_.FailTargetResourceIndex != 0 && FaultConfig_.FailTargetResourceIndex == step)
            return static_cast<HRESULT>(simulatedHr);
        hr = Device_->CreateRenderTargetView(out.Texture.Get(), nullptr, out.Rtv.GetAddressOf());
        if (FAILED(hr) || !out.Rtv)
            return FAILED(hr) ? hr : E_FAIL;

        ++step;
        if (FaultConfig_.FailTargetResourceIndex != 0 && FaultConfig_.FailTargetResourceIndex == step)
            return static_cast<HRESULT>(simulatedHr);
        hr = Device_->CreateShaderResourceView(out.Texture.Get(), nullptr, out.Srv.GetAddressOf());
        if (FAILED(hr) || !out.Srv)
            return FAILED(hr) ? hr : E_FAIL;

        ++TargetTextureCreations_;
        return S_OK;
    };

    for (std::uint32_t i = 0; i < levels; ++i)
    {
        const HRESULT hr = createTarget(dimsW[i], dimsH[i], candA[i]);
        if (FAILED(hr))
        {
            NoteD3DFailure(hr);
            return Fail<Unit>(ErrorCode::Unknown, "Smooth bloom downsample target creation failed", "chainA",
                static_cast<std::int64_t>(hr));
        }
    }
    for (std::uint32_t i = 0; i + 1 < levels; ++i)
    {
        const HRESULT hr = createTarget(dimsW[i], dimsH[i], candB[i]);
        if (FAILED(hr))
        {
            NoteD3DFailure(hr);
            return Fail<Unit>(ErrorCode::Unknown, "Smooth bloom upsample target creation failed", "chainB",
                static_cast<std::int64_t>(hr));
        }
    }

    ChainA_ = std::move(candA);
    ChainB_ = std::move(candB);
    LevelDimsW_ = dimsW;
    LevelDimsH_ = dimsH;
    Weights_ = nextWeights;
    BaseWidth_ = baseWidth;
    BaseHeight_ = baseHeight;
    LevelCount_ = levels;
    HalfOutputValid_ = false;
    return Result<Unit>::Success(Unit{});
}

Result<Unit> D3D11SmoothBloomPipeline::RenderQuarter(
    ID3D11ShaderResourceView* inputSrv,
    ID3D11RenderTargetView* outputGameRtv)
{
    if (outputGameRtv == nullptr)
    {
        return Fail<Unit>(ErrorCode::InvalidArgument, "Quarter output RTV must be non-null", "outputGameRtv");
    }
    return RenderQuarterInternal(inputSrv, outputGameRtv, nullptr);
}

Result<Unit> D3D11SmoothBloomPipeline::RenderQuarterToTexture(
    ID3D11ShaderResourceView* inputSrv,
    ID3D11ShaderResourceView** outFinalSrv)
{
    return RenderQuarterInternal(inputSrv, nullptr, outFinalSrv);
}

Result<Unit> D3D11SmoothBloomPipeline::RenderQuarterRtvToTexture(
    ID3D11RenderTargetView* inputRtv,
    ID3D11ShaderResourceView** outFinalSrv)
{
    if (!Initialized_ || Device_ == nullptr || Context_ == nullptr)
    {
        return Fail<Unit>(ErrorCode::Unknown, "Smooth bloom pipeline is not initialized", "smoothBloomPipeline");
    }
    if (DeviceLost_)
    {
        return Fail<Unit>(ErrorCode::Unknown, "Smooth bloom pipeline device removal latched", "device",
            static_cast<std::int64_t>(LastDeviceLostHr_));
    }
    if (inputRtv == nullptr || !ViewOnDevice(inputRtv, Device_))
    {
        return Fail<Unit>(ErrorCode::InvalidArgument, "Quarter input RTV must belong to pipeline device", "inputRtv");
    }

    ComPtr<ID3D11Texture2D> inputTex;
    D3D11_TEXTURE2D_DESC inputDesc{};
    if (!GetTexture2D(inputRtv, inputTex, inputDesc))
    {
        return Fail<Unit>(ErrorCode::InvalidArgument, "Quarter input RTV has no valid texture", "inputRtv");
    }
    if (inputDesc.Format != DXGI_FORMAT_R11G11B10_FLOAT
        || (inputDesc.BindFlags & D3D11_BIND_SHADER_RESOURCE) == 0)
    {
        return Fail<Unit>(ErrorCode::InvalidArgument, "Quarter input RTV texture must be shader-readable R11G11B10_FLOAT", "inputRtv");
    }

    if (QuarterTexture_.Get() != inputTex.Get() || !QuarterSrv_)
    {
        const HRESULT simulatedHr = static_cast<HRESULT>(FaultConfig_.SimulatedFailureHresult);
        if (FaultConfig_.FailSceneSrvCallIndex != 0 && FaultConfig_.FailSceneSrvCallIndex == 1U)
        {
            NoteD3DFailure(simulatedHr);
            return Fail<Unit>(ErrorCode::Unknown, "Simulated quarter scene SRV creation failure", "quarterSrv",
                static_cast<std::int64_t>(simulatedHr));
        }
        D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
        srvDesc.Format = inputDesc.Format;
        srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        srvDesc.Texture2D.MostDetailedMip = 0;
        srvDesc.Texture2D.MipLevels = 1;
        ComPtr<ID3D11ShaderResourceView> candidate;
        const HRESULT hr = Device_->CreateShaderResourceView(inputTex.Get(), &srvDesc, candidate.GetAddressOf());
        if (FAILED(hr) || !candidate)
        {
            const HRESULT realHr = FAILED(hr) ? hr : E_FAIL;
            NoteD3DFailure(realHr);
            return Fail<Unit>(ErrorCode::Unknown, "Quarter input SRV creation failed", "quarterSrv",
                static_cast<std::int64_t>(realHr));
        }
        QuarterTexture_ = inputTex;
        QuarterSrv_ = std::move(candidate);
        ++SceneSrvCreations_;
    }

    return RenderQuarterToTexture(QuarterSrv_.Get(), outFinalSrv);
}

Result<Unit> D3D11SmoothBloomPipeline::RenderQuarterInternal(
    ID3D11ShaderResourceView* inputSrv,
    ID3D11RenderTargetView* outputGameRtv,
    ID3D11ShaderResourceView** outFinalSrv)
{
    if (!Initialized_ || Device_ == nullptr || Context_ == nullptr)
    {
        return Fail<Unit>(ErrorCode::Unknown, "Smooth bloom pipeline is not initialized", "smoothBloomPipeline");
    }
    if (DeviceLost_)
    {
        return Fail<Unit>(ErrorCode::Unknown, "Smooth bloom pipeline device removal latched", "device",
            static_cast<std::int64_t>(LastDeviceLostHr_));
    }
    if (inputSrv == nullptr || !ViewOnDevice(inputSrv, Device_)
        || (outputGameRtv != nullptr && !ViewOnDevice(outputGameRtv, Device_)))
    {
        return Fail<Unit>(ErrorCode::InvalidArgument, "Quarter input SRV and optional output RTV must belong to pipeline device", "views");
    }

    ComPtr<ID3D11Texture2D> inputTex;
    D3D11_TEXTURE2D_DESC inputDesc{};
    if (!GetTexture2D(inputSrv, inputTex, inputDesc))
    {
        return Fail<Unit>(ErrorCode::InvalidArgument, "Quarter input SRV has no valid texture", "inputSrv");
    }
    D3D11_TEXTURE2D_DESC outputDesc = inputDesc;
    if (outputGameRtv != nullptr)
    {
        ComPtr<ID3D11Texture2D> outputTex;
        if (!GetTexture2D(outputGameRtv, outputTex, outputDesc))
        {
            return Fail<Unit>(ErrorCode::InvalidArgument, "Quarter output RTV has no valid texture", "outputGameRtv");
        }
    }

    Result<Unit> ensured = EnsureTargets(inputDesc.Width, inputDesc.Height);
    if (ensured.HasError())
    {
        return ensured;
    }

    Result<Unit> rendered = RunPyramid(
        inputSrv, inputDesc.Width, inputDesc.Height,
        outputGameRtv, outputDesc.Width, outputDesc.Height,
        outputGameRtv == nullptr, 0.2F, 1.0F);
    if (rendered.HasError())
    {
        return rendered;
    }

    if (outputGameRtv == nullptr)
    {
        HalfOutputValid_ = true;
        if (outFinalSrv != nullptr)
        {
            *outFinalSrv = ChainB_[0].Srv.Get();
        }
    }
    return Result<Unit>::Success(Unit{});
}

Result<Unit> D3D11SmoothBloomPipeline::RenderHalf(
    ID3D11RenderTargetView* fullSceneRtv,
    ID3D11ShaderResourceView** outFinalSrv,
    float threshold,
    float scale)
{
    if (!Initialized_ || Device_ == nullptr || Context_ == nullptr)
    {
        return Fail<Unit>(ErrorCode::Unknown, "Smooth bloom pipeline is not initialized", "smoothBloomPipeline");
    }
    if (DeviceLost_)
    {
        return Fail<Unit>(ErrorCode::Unknown, "Smooth bloom pipeline device removal latched", "device",
            static_cast<std::int64_t>(LastDeviceLostHr_));
    }
    if (fullSceneRtv == nullptr || !ViewOnDevice(fullSceneRtv, Device_))
    {
        return Fail<Unit>(ErrorCode::InvalidArgument, "Half scene RTV must belong to pipeline device", "fullSceneRtv");
    }

    ComPtr<ID3D11Texture2D> sceneTex;
    D3D11_TEXTURE2D_DESC sceneDesc{};
    if (!GetTexture2D(fullSceneRtv, sceneTex, sceneDesc))
    {
        return Fail<Unit>(ErrorCode::InvalidArgument, "Half scene RTV has no valid texture", "fullSceneRtv");
    }
    if (sceneDesc.Format != DXGI_FORMAT_R11G11B10_FLOAT
        || (sceneDesc.BindFlags & D3D11_BIND_SHADER_RESOURCE) == 0)
    {
        return Fail<Unit>(ErrorCode::InvalidArgument, "Half scene RTV texture must be shader-readable R11G11B10_FLOAT", "fullSceneRtv");
    }

    ComPtr<ID3D11ShaderResourceView> candSceneSrv;
    const bool cacheMiss = SceneTexture_.Get() != sceneTex.Get() || !SceneSrv_;
    if (cacheMiss)
    {
        const HRESULT simulatedHr = static_cast<HRESULT>(FaultConfig_.SimulatedFailureHresult);
        if (FaultConfig_.FailSceneSrvCallIndex != 0 && FaultConfig_.FailSceneSrvCallIndex == 1U)
        {
            NoteD3DFailure(simulatedHr);
            return Fail<Unit>(ErrorCode::Unknown, "Simulated half scene SRV creation failure", "sceneSrv",
                static_cast<std::int64_t>(simulatedHr));
        }
        D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
        srvDesc.Format = sceneDesc.Format;
        srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        srvDesc.Texture2D.MostDetailedMip = 0;
        srvDesc.Texture2D.MipLevels = 1;
        const HRESULT hr = Device_->CreateShaderResourceView(sceneTex.Get(), &srvDesc, candSceneSrv.GetAddressOf());
        if (FAILED(hr) || !candSceneSrv)
        {
            const HRESULT realHr = FAILED(hr) ? hr : E_FAIL;
            NoteD3DFailure(realHr);
            return Fail<Unit>(ErrorCode::Unknown, "Half scene SRV creation failed", "sceneSrv",
                static_cast<std::int64_t>(realHr));
        }
    }

    const std::uint32_t halfW = sceneDesc.Width / 2U == 0U ? 1U : sceneDesc.Width / 2U;
    const std::uint32_t halfH = sceneDesc.Height / 2U == 0U ? 1U : sceneDesc.Height / 2U;
    Result<Unit> ensured = EnsureTargets(halfW, halfH);
    if (ensured.HasError())
    {
        return ensured;
    }

    if (cacheMiss)
    {
        SceneTexture_ = sceneTex;
        SceneSrv_ = std::move(candSceneSrv);
        ++SceneSrvCreations_;
    }

    Result<Unit> rendered = RunPyramid(
        SceneSrv_.Get(), sceneDesc.Width, sceneDesc.Height,
        nullptr, halfW, halfH, false, threshold, scale);
    if (rendered.HasError())
    {
        return rendered;
    }

    HalfOutputValid_ = true;
    if (outFinalSrv != nullptr)
    {
        *outFinalSrv = ChainB_[0].Srv.Get();
    }
    return Result<Unit>::Success(Unit{});
}

Result<Unit> D3D11SmoothBloomPipeline::ResolveToGameRtv(
    ID3D11ShaderResourceView* inputSrv,
    ID3D11RenderTargetView* outputGameRtv)
{
    if (!Initialized_ || Device_ == nullptr || Context_ == nullptr)
    {
        return Fail<Unit>(ErrorCode::Unknown, "Smooth bloom pipeline is not initialized", "smoothBloomPipeline");
    }
    if (DeviceLost_)
    {
        return Fail<Unit>(ErrorCode::Unknown, "Smooth bloom pipeline device removal latched", "device",
            static_cast<std::int64_t>(LastDeviceLostHr_));
    }
    if (inputSrv == nullptr || outputGameRtv == nullptr
        || !ViewOnDevice(inputSrv, Device_) || !ViewOnDevice(outputGameRtv, Device_))
    {
        return Fail<Unit>(ErrorCode::InvalidArgument, "Resolve input SRV and output RTV must belong to pipeline device", "views");
    }

    ComPtr<ID3D11Texture2D> inputTex;
    D3D11_TEXTURE2D_DESC inputDesc{};
    ComPtr<ID3D11Texture2D> outputTex;
    D3D11_TEXTURE2D_DESC outputDesc{};
    if (!GetTexture2D(inputSrv, inputTex, inputDesc) || !GetTexture2D(outputGameRtv, outputTex, outputDesc))
    {
        return Fail<Unit>(ErrorCode::InvalidArgument, "Resolve views must reference valid textures", "views");
    }
    if (inputDesc.Width == outputDesc.Width && inputDesc.Height == outputDesc.Height
        && inputDesc.Format == outputDesc.Format)
    {
        Context_->CopyResource(outputTex.Get(), inputTex.Get());
        const HRESULT reason = Device_->GetDeviceRemovedReason();
        if (FAILED(reason))
        {
            NoteD3DFailure(reason);
            return Fail<Unit>(ErrorCode::Unknown, "Device removed during smooth bloom copy", "device",
                static_cast<std::int64_t>(reason));
        }
        return Result<Unit>::Success(Unit{});
    }

    SmoothDownsampleConstantsData constants{};
    constants.InvSourceSize[0] = 1.0F / static_cast<float>(inputDesc.Width);
    constants.InvSourceSize[1] = 1.0F / static_cast<float>(inputDesc.Height);
    constants.InvDestSize[0] = 1.0F / static_cast<float>(outputDesc.Width);
    constants.InvDestSize[1] = 1.0F / static_cast<float>(outputDesc.Height);
    constants.Threshold = 0.0F;
    constants.Reserved[0] = 1.0F;

    D3D11StateScope scope(Context_);
    if (!scope.IsCaptured())
    {
        return Fail<Unit>(ErrorCode::Unknown, "D3D11 state capture failed", "context");
    }
    if (!HasNoGsHsDs(Context_))
    {
        return Fail<Unit>(ErrorCode::Unknown, "Non-null GS/HS/DS bound; original bloom fallback", "gsHsDs");
    }

    FaultMapCalls_ = 0;
    Result<Unit> mapped = MapConstantBuffer(DownCB_[0].Get(), &constants, sizeof(constants));
    if (mapped.HasError())
    {
        return mapped;
    }

    ID3D11ShaderResourceView* const nullSrvs[2] = { nullptr, nullptr };
    const float blendFactor[4] = { 1.0F, 1.0F, 1.0F, 1.0F };
    ID3D11SamplerState* const sampler = LinearSampler_.Get();
    ID3D11Buffer* const constantBuffer = DownCB_[0].Get();
    ID3D11RenderTargetView* rtvs[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
    rtvs[0] = outputGameRtv;

    Context_->VSSetShader(FullscreenVS_.Get(), nullptr, 0);
    Context_->PSSetShader(DownsamplePS_.Get(), nullptr, 0);
    Context_->IASetInputLayout(nullptr);
    Context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    Context_->IASetIndexBuffer(nullptr, DXGI_FORMAT_UNKNOWN, 0);
    Context_->OMSetBlendState(nullptr, blendFactor, 0xFFFFFFFFU);
    Context_->OMSetDepthStencilState(DepthState_.Get(), 0);
    Context_->RSSetState(RasterizerState_.Get());
    Context_->RSSetScissorRects(0, nullptr);
    Context_->PSSetSamplers(0, 1, &sampler);
    Context_->PSSetConstantBuffers(0, 1, &constantBuffer);
    Context_->PSSetShaderResources(0, 2, nullSrvs);
    Context_->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rtvs, nullptr);
    Context_->PSSetShaderResources(0, 1, &inputSrv);

    const D3D11_VIEWPORT viewport{
        0.0F, 0.0F,
        static_cast<float>(outputDesc.Width), static_cast<float>(outputDesc.Height),
        0.0F, 1.0F};
    Context_->RSSetViewports(1, &viewport);
    Context_->Draw(3, 0);

    Context_->PSSetShaderResources(0, 2, nullSrvs);
    ID3D11RenderTargetView* const noRtvs[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
    Context_->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, noRtvs, nullptr);

    const HRESULT reason = Device_->GetDeviceRemovedReason();
    if (FAILED(reason))
    {
        NoteD3DFailure(reason);
        return Fail<Unit>(ErrorCode::Unknown, "Device removed during smooth bloom resolve", "device",
            static_cast<std::int64_t>(reason));
    }
    return Result<Unit>::Success(Unit{});
}

Result<Unit> D3D11SmoothBloomPipeline::MapConstantBuffer(
    ID3D11Buffer* buffer,
    const void* data,
    std::size_t byteCount)
{
    ++FaultMapCalls_;
    if (FaultConfig_.FailMapCallIndex != 0 && FaultConfig_.FailMapCallIndex == FaultMapCalls_)
    {
        const HRESULT simulatedHr = static_cast<HRESULT>(FaultConfig_.SimulatedFailureHresult);
        NoteD3DFailure(simulatedHr);
        return Fail<Unit>(ErrorCode::Unknown, "Constant buffer Map failed (simulated)", "constantBuffer.Map",
            static_cast<std::int64_t>(simulatedHr));
    }

    D3D11_MAPPED_SUBRESOURCE mapped{};
    const HRESULT hr = Context_->Map(buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    if (FAILED(hr))
    {
        NoteD3DFailure(hr);
        return Fail<Unit>(ErrorCode::Unknown, "Constant buffer Map failed", "constantBuffer.Map",
            static_cast<std::int64_t>(hr));
    }
    if (mapped.pData == nullptr)
    {
        Context_->Unmap(buffer, 0);
        NoteD3DFailure(E_FAIL);
        return Fail<Unit>(ErrorCode::Unknown, "Constant buffer Map returned null pointer", "constantBuffer.Map",
            static_cast<std::int64_t>(E_FAIL));
    }
    std::memcpy(mapped.pData, data, byteCount);
    Context_->Unmap(buffer, 0);
    return Result<Unit>::Success(Unit{});
}

Result<Unit> D3D11SmoothBloomPipeline::RunPyramid(
    ID3D11ShaderResourceView* levelZeroSrcSrv,
    std::uint32_t levelZeroSrcW,
    std::uint32_t levelZeroSrcH,
    ID3D11RenderTargetView* quarterOutputRtv,
    std::uint32_t quarterOutputW,
    std::uint32_t quarterOutputH,
    bool skipLevelZero,
    float levelZeroThreshold,
    float levelZeroScale)
{
    const bool toQuarterOutput = quarterOutputRtv != nullptr;
    const std::uint32_t levels = LevelCount_;

    std::array<SmoothDownsampleConstantsData, MaxLevels> downConsts{};
    std::array<SmoothUpsampleConstantsData, MaxLevels> upConsts{};
    std::array<std::uint32_t, MaxLevels> upDestW{};
    std::array<std::uint32_t, MaxLevels> upDestH{};

    for (std::uint32_t i = 0; i < levels; ++i)
    {
        const std::uint32_t srcW = i == 0 ? levelZeroSrcW : LevelDimsW_[i - 1U];
        const std::uint32_t srcH = i == 0 ? levelZeroSrcH : LevelDimsH_[i - 1U];
        downConsts[i].InvSourceSize[0] = 1.0F / static_cast<float>(srcW);
        downConsts[i].InvSourceSize[1] = 1.0F / static_cast<float>(srcH);
        downConsts[i].InvDestSize[0] = 1.0F / static_cast<float>(LevelDimsW_[i]);
        downConsts[i].InvDestSize[1] = 1.0F / static_cast<float>(LevelDimsH_[i]);
        downConsts[i].Threshold = i == 0 ? levelZeroThreshold : 0.0F;
        downConsts[i].Reserved[0] = i == 0 ? levelZeroScale : 1.0F;
    }

    for (std::uint32_t k = 0; k + 1 < levels; ++k)
    {
        const std::uint32_t j = levels - 2U - k;
        const bool finalToQuarter = toQuarterOutput && j == 0;
        const std::uint32_t destW = finalToQuarter ? quarterOutputW : LevelDimsW_[j];
        const std::uint32_t destH = finalToQuarter ? quarterOutputH : LevelDimsH_[j];
        upDestW[k] = destW;
        upDestH[k] = destH;

        const std::uint32_t coarseW = k == 0 ? LevelDimsW_[levels - 1U] : LevelDimsW_[j + 1U];
        const std::uint32_t coarseH = k == 0 ? LevelDimsH_[levels - 1U] : LevelDimsH_[j + 1U];
        upConsts[k].InvCoarserSize[0] = 1.0F / static_cast<float>(coarseW);
        upConsts[k].InvCoarserSize[1] = 1.0F / static_cast<float>(coarseH);
        upConsts[k].InvDestSize[0] = 1.0F / static_cast<float>(destW);
        upConsts[k].InvDestSize[1] = 1.0F / static_cast<float>(destH);
        upConsts[k].OriginalWeight = Weights_[j];
        upConsts[k].CoarseWeight = k == 0 ? Weights_[levels - 1U] : 1.0F;
    }

    D3D11StateScope scope(Context_);
    if (!scope.IsCaptured())
    {
        return Fail<Unit>(ErrorCode::Unknown, "D3D11 state capture failed", "context");
    }
    if (!HasNoGsHsDs(Context_))
    {
        return Fail<Unit>(ErrorCode::Unknown, "Non-null GS/HS/DS bound; original bloom fallback", "gsHsDs");
    }

    FaultMapCalls_ = 0;
    for (std::uint32_t i = 0; i < levels; ++i)
    {
        Result<Unit> mapped = MapConstantBuffer(DownCB_[i].Get(), &downConsts[i], sizeof(SmoothDownsampleConstantsData));
        if (mapped.HasError())
        {
            return mapped;
        }
    }
    for (std::uint32_t k = 0; k + 1 < levels; ++k)
    {
        Result<Unit> mapped = MapConstantBuffer(UpCB_[k].Get(), &upConsts[k], sizeof(SmoothUpsampleConstantsData));
        if (mapped.HasError())
        {
            return mapped;
        }
    }

    ID3D11ShaderResourceView* const nullSrvs[2] = { nullptr, nullptr };
    const float blendFactor[4] = { 1.0F, 1.0F, 1.0F, 1.0F };
    ID3D11SamplerState* const sampler = LinearSampler_.Get();

    Context_->VSSetShader(FullscreenVS_.Get(), nullptr, 0);
    Context_->IASetInputLayout(nullptr);
    Context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    Context_->IASetIndexBuffer(nullptr, DXGI_FORMAT_UNKNOWN, 0);
    Context_->OMSetBlendState(nullptr, blendFactor, 0xFFFFFFFFU);
    Context_->OMSetDepthStencilState(DepthState_.Get(), 0);
    Context_->RSSetState(RasterizerState_.Get());
    Context_->RSSetScissorRects(0, nullptr);
    Context_->PSSetSamplers(0, 1, &sampler);

    const auto drawPass = [this, &nullSrvs](
        ID3D11RenderTargetView* rtv,
        std::uint32_t w,
        std::uint32_t h,
        ID3D11ShaderResourceView* srv0,
        ID3D11ShaderResourceView* srv1,
        ID3D11PixelShader* ps,
        ID3D11Buffer* cb)
    {
        Context_->PSSetShaderResources(0, 2, nullSrvs);
        ID3D11RenderTargetView* rtvs[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
        rtvs[0] = rtv;
        Context_->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rtvs, nullptr);

        ID3D11ShaderResourceView* srvs[2] = { srv0, srv1 };
        Context_->PSSetShader(ps, nullptr, 0);
        Context_->PSSetConstantBuffers(0, 1, &cb);
        Context_->PSSetShaderResources(0, 2, srvs);

        D3D11_VIEWPORT vp{};
        vp.Width = static_cast<float>(w);
        vp.Height = static_cast<float>(h);
        vp.MinDepth = 0.0F;
        vp.MaxDepth = 1.0F;
        Context_->RSSetViewports(1, &vp);
        Context_->Draw(3, 0);
    };

    for (std::uint32_t i = skipLevelZero ? 1U : 0U; i < levels; ++i)
    {
        ID3D11ShaderResourceView* src = i == 0 || (skipLevelZero && i == 1)
            ? levelZeroSrcSrv
            : ChainA_[i - 1U].Srv.Get();
        drawPass(ChainA_[i].Rtv.Get(), LevelDimsW_[i], LevelDimsH_[i],
            src, nullptr, DownsamplePS_.Get(), DownCB_[i].Get());
    }

    for (std::uint32_t k = 0; k + 1 < levels; ++k)
    {
        const std::uint32_t j = levels - 2U - k;
        const bool finalToQuarter = toQuarterOutput && j == 0;
        ID3D11RenderTargetView* dst = finalToQuarter ? quarterOutputRtv : ChainB_[j].Rtv.Get();
        ID3D11ShaderResourceView* srv1 = k == 0 ? ChainA_[levels - 1U].Srv.Get() : ChainB_[j + 1U].Srv.Get();
        ID3D11ShaderResourceView* srv0 = skipLevelZero && j == 0
            ? levelZeroSrcSrv
            : ChainA_[j].Srv.Get();
        drawPass(dst, upDestW[k], upDestH[k],
            srv0, srv1, UpsamplePS_.Get(), UpCB_[k].Get());
    }

    Context_->PSSetShaderResources(0, 2, nullSrvs);
    ID3D11RenderTargetView* const noRtvs[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
    Context_->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, noRtvs, nullptr);

    const HRESULT reason = Device_->GetDeviceRemovedReason();
    if (FAILED(reason))
    {
        NoteD3DFailure(reason);
        return Fail<Unit>(ErrorCode::Unknown, "Device removed during smooth bloom passes", "device",
            static_cast<std::int64_t>(reason));
    }
    return Result<Unit>::Success(Unit{});
}

Result<Unit> D3D11SmoothBloomPipeline::Shutdown()
{
    for (auto& target : ChainA_)
    {
        target.Srv.Reset();
        target.Rtv.Reset();
        target.Texture.Reset();
    }
    for (auto& target : ChainB_)
    {
        target.Srv.Reset();
        target.Rtv.Reset();
        target.Texture.Reset();
    }
    SceneSrv_.Reset();
    SceneTexture_.Reset();
    QuarterSrv_.Reset();
    QuarterTexture_.Reset();

    for (auto& cb : DownCB_)
    {
        cb.Reset();
    }
    for (auto& cb : UpCB_)
    {
        cb.Reset();
    }
    RasterizerState_.Reset();
    DepthState_.Reset();
    LinearSampler_.Reset();
    UpsamplePS_.Reset();
    DownsamplePS_.Reset();
    FullscreenVS_.Reset();

    Device_ = nullptr;
    Context_ = nullptr;
    Initialized_ = false;
    DeviceLost_ = false;
    HalfOutputValid_ = false;
    LastDeviceLostHr_ = 0;
    BaseWidth_ = 0;
    BaseHeight_ = 0;
    LevelCount_ = 0;
    LevelDimsW_.fill(0);
    LevelDimsH_.fill(0);
    Weights_.fill(0.0F);
    FaultMapCalls_ = 0;
    return Result<Unit>::Success(Unit{});
}

void D3D11SmoothBloomPipeline::SetFaultConfigForTesting(const D3D11SmoothBloomFaultConfig& config) noexcept
{
    FaultConfig_ = config;
    FaultMapCalls_ = 0;
}

bool D3D11SmoothBloomPipeline::IsInitialized() const noexcept
{
    return Initialized_;
}

bool D3D11SmoothBloomPipeline::IsDeviceLost() const noexcept
{
    return DeviceLost_;
}

std::uint32_t D3D11SmoothBloomPipeline::GetBaseWidth() const noexcept
{
    return BaseWidth_;
}

std::uint32_t D3D11SmoothBloomPipeline::GetBaseHeight() const noexcept
{
    return BaseHeight_;
}

std::uint32_t D3D11SmoothBloomPipeline::GetLevelCount() const noexcept
{
    return LevelCount_;
}

std::uint32_t D3D11SmoothBloomPipeline::GetLevelWidth(std::size_t level) const noexcept
{
    return level < LevelCount_ ? LevelDimsW_[level] : 0U;
}

std::uint32_t D3D11SmoothBloomPipeline::GetLevelHeight(std::size_t level) const noexcept
{
    return level < LevelCount_ ? LevelDimsH_[level] : 0U;
}

float D3D11SmoothBloomPipeline::GetLevelWeight(std::size_t level) const noexcept
{
    return level < LevelCount_ ? Weights_[level] : 0.0F;
}

const std::array<float, D3D11SmoothBloomPipeline::MaxLevels>& D3D11SmoothBloomPipeline::GetLevelWeights() const noexcept
{
    return Weights_;
}

ID3D11ShaderResourceView* D3D11SmoothBloomPipeline::GetFinalOutputSrv() const noexcept
{
    return (HalfOutputValid_ && LevelCount_ > 0 && ChainB_[0].Srv) ? ChainB_[0].Srv.Get() : nullptr;
}

std::uint64_t D3D11SmoothBloomPipeline::GetTargetTextureCreationCount() const noexcept
{
    return TargetTextureCreations_;
}

std::uint64_t D3D11SmoothBloomPipeline::GetSceneSrvCreationCount() const noexcept
{
    return SceneSrvCreations_;
}

std::int64_t D3D11SmoothBloomPipeline::GetLastPlatformCode() const noexcept
{
    return LastPlatformCode_;
}

bool D3D11SmoothBloomPipeline::HasLastPlatformCode() const noexcept
{
    return HasLastPlatformCode_;
}

ID3D11RenderTargetView* D3D11SmoothBloomPipeline::GetDownsampleRtv(std::size_t level) const noexcept
{
    return level < LevelCount_ ? ChainA_[level].Rtv.Get() : nullptr;
}

ID3D11RenderTargetView* D3D11SmoothBloomPipeline::GetUpsampleRtv(std::size_t level) const noexcept
{
    return (level < MaxLevels && level + 1 < LevelCount_) ? ChainB_[level].Rtv.Get() : nullptr;
}

void D3D11SmoothBloomPipeline::NoteD3DFailure(HRESULT hr) noexcept
{
    LastPlatformCode_ = static_cast<std::int64_t>(hr);
    HasLastPlatformCode_ = true;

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
}

}
