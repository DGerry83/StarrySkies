#include "Infrastructure/Rendering/D3D11BloomPipeline.h"

#include "Core/Rendering/RenderSettingsValidator.h"
#include "Infrastructure/Rendering/D3D11StateScope.h"

#include <cmath>
#include <cstring>
#include <optional>
#include <utility>

namespace
{
    using Microsoft::WRL::ComPtr;
    using namespace StarrySkies;

    static_assert(sizeof(BloomCompositeConstantsData) == 48);
    static_assert(alignof(BloomCompositeConstantsData) == 16);
    static_assert(offsetof(BloomCompositeConstantsData, ScreenSize) == 0);
    static_assert(offsetof(BloomCompositeConstantsData, InvScreenSize) == 8);
    static_assert(offsetof(BloomCompositeConstantsData, BloomThreshold) == 16);
    static_assert(offsetof(BloomCompositeConstantsData, BloomIntensity) == 20);
    static_assert(offsetof(BloomCompositeConstantsData, ExtinctionPreview) == 24);
    static_assert(offsetof(BloomCompositeConstantsData, DimmingPreview) == 28);
    static_assert(offsetof(BloomCompositeConstantsData, EnableTonemapping) == 32);
    static_assert(offsetof(BloomCompositeConstantsData, OutputSrgb) == 36);
    static_assert(offsetof(BloomCompositeConstantsData, ReservedPad) == 40);

    static_assert(sizeof(SoftPrefilterConstantsData) == 48);
    static_assert(alignof(SoftPrefilterConstantsData) == 16);
    static_assert(offsetof(SoftPrefilterConstantsData, SourceSize) == 0);
    static_assert(offsetof(SoftPrefilterConstantsData, InvSourceSize) == 8);
    static_assert(offsetof(SoftPrefilterConstantsData, BloomThreshold) == 16);
    static_assert(offsetof(SoftPrefilterConstantsData, BloomKnee) == 20);
    static_assert(offsetof(SoftPrefilterConstantsData, OutputSize) == 24);
    static_assert(offsetof(SoftPrefilterConstantsData, InvOutputSize) == 32);
    static_assert(offsetof(SoftPrefilterConstantsData, ReservedPad) == 40);

    static_assert(sizeof(SoftBlurConstantsData) == 16);
    static_assert(alignof(SoftBlurConstantsData) == 16);
    static_assert(offsetof(SoftBlurConstantsData, TexelSize) == 0);
    static_assert(offsetof(SoftBlurConstantsData, BloomSpread) == 8);
    static_assert(offsetof(SoftBlurConstantsData, Pad) == 12);

    constexpr float kSoftBloomKnee = 0.65F;
    constexpr float kSoftSpreadScale = 0.65F;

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
}

namespace StarrySkies
{

D3D11BloomPipeline::D3D11BloomPipeline() noexcept = default;

D3D11BloomPipeline::~D3D11BloomPipeline()
{
    (void)Shutdown();
}

Result<Unit> D3D11BloomPipeline::Initialize(
    ID3D11Device* device,
    ID3D11DeviceContext* context,
    const D3D11BloomShaderBytecode& bytecode)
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
        || !HasBytecode(bytecode.ClassicCompositePixelData, bytecode.ClassicCompositePixelSize)
        || !HasBytecode(bytecode.SoftPrefilterPixelData, bytecode.SoftPrefilterPixelSize)
        || !HasBytecode(bytecode.BlurXPixelData, bytecode.BlurXPixelSize)
        || !HasBytecode(bytecode.BlurYPixelData, bytecode.BlurYPixelSize)
        || !HasBytecode(bytecode.SoftCompositePixelData, bytecode.SoftCompositePixelSize))
    {
        return Fail<Unit>(ErrorCode::InvalidArgument, "All six bloom shader bytecodes are required", "bytecode");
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
        return cleanupFailure(simulatedHr, "classicCompositePS", "Simulated classic composite PS creation failure");
    hr = device->CreatePixelShader(
        bytecode.ClassicCompositePixelData, bytecode.ClassicCompositePixelSize, nullptr, ClassicCompositePS_.GetAddressOf());
    if (FAILED(hr) || !ClassicCompositePS_)
        return cleanupFailure(FAILED(hr) ? hr : E_FAIL, "classicCompositePS", "CreatePixelShader failed");

    if (failStep(3U))
        return cleanupFailure(simulatedHr, "softPrefilterPS", "Simulated prefilter PS creation failure");
    hr = device->CreatePixelShader(
        bytecode.SoftPrefilterPixelData, bytecode.SoftPrefilterPixelSize, nullptr, SoftPrefilterPS_.GetAddressOf());
    if (FAILED(hr) || !SoftPrefilterPS_)
        return cleanupFailure(FAILED(hr) ? hr : E_FAIL, "softPrefilterPS", "CreatePixelShader failed");

    if (failStep(4U))
        return cleanupFailure(simulatedHr, "blurXPS", "Simulated BlurX PS creation failure");
    hr = device->CreatePixelShader(
        bytecode.BlurXPixelData, bytecode.BlurXPixelSize, nullptr, BlurXPS_.GetAddressOf());
    if (FAILED(hr) || !BlurXPS_)
        return cleanupFailure(FAILED(hr) ? hr : E_FAIL, "blurXPS", "CreatePixelShader failed");

    if (failStep(5U))
        return cleanupFailure(simulatedHr, "blurYPS", "Simulated BlurY PS creation failure");
    hr = device->CreatePixelShader(
        bytecode.BlurYPixelData, bytecode.BlurYPixelSize, nullptr, BlurYPS_.GetAddressOf());
    if (FAILED(hr) || !BlurYPS_)
        return cleanupFailure(FAILED(hr) ? hr : E_FAIL, "blurYPS", "CreatePixelShader failed");

    if (failStep(6U))
        return cleanupFailure(simulatedHr, "softCompositePS", "Simulated SoftComposite PS creation failure");
    hr = device->CreatePixelShader(
        bytecode.SoftCompositePixelData, bytecode.SoftCompositePixelSize, nullptr, SoftCompositePS_.GetAddressOf());
    if (FAILED(hr) || !SoftCompositePS_)
        return cleanupFailure(FAILED(hr) ? hr : E_FAIL, "softCompositePS", "CreatePixelShader failed");

    D3D11_BUFFER_DESC cbDesc{};
    cbDesc.ByteWidth = static_cast<UINT>(sizeof(BloomCompositeConstantsData));
    cbDesc.Usage = D3D11_USAGE_DYNAMIC;
    cbDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (failStep(7U))
        return cleanupFailure(simulatedHr, "compositeCB", "Simulated composite constant buffer creation failure");
    hr = device->CreateBuffer(&cbDesc, nullptr, CompositeCB_.GetAddressOf());
    if (FAILED(hr) || !CompositeCB_)
        return cleanupFailure(FAILED(hr) ? hr : E_FAIL, "compositeCB", "Composite constant buffer creation failed");

    cbDesc.ByteWidth = static_cast<UINT>(sizeof(SoftPrefilterConstantsData));
    if (failStep(8U))
        return cleanupFailure(simulatedHr, "prefilterCB", "Simulated prefilter constant buffer creation failure");
    hr = device->CreateBuffer(&cbDesc, nullptr, PrefilterCB_.GetAddressOf());
    if (FAILED(hr) || !PrefilterCB_)
        return cleanupFailure(FAILED(hr) ? hr : E_FAIL, "prefilterCB", "Prefilter constant buffer creation failed");

    cbDesc.ByteWidth = static_cast<UINT>(sizeof(SoftBlurConstantsData));
    if (failStep(9U))
        return cleanupFailure(simulatedHr, "blurCB", "Simulated blur constant buffer creation failure");
    hr = device->CreateBuffer(&cbDesc, nullptr, BlurCB_.GetAddressOf());
    if (FAILED(hr) || !BlurCB_)
        return cleanupFailure(FAILED(hr) ? hr : E_FAIL, "blurCB", "Blur constant buffer creation failed");

    if (failStep(10U))
        return cleanupFailure(simulatedHr, "linearSampler", "Simulated sampler creation failure");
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

    if (failStep(11U))
        return cleanupFailure(simulatedHr, "compositeBlend", "Simulated composite blend creation failure");
    D3D11_BLEND_DESC blendDesc{};
    blendDesc.AlphaToCoverageEnable = FALSE;
    blendDesc.IndependentBlendEnable = FALSE;
    blendDesc.RenderTarget[0].BlendEnable = TRUE;
    blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
    blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
    blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO;
    blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
    blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].RenderTargetWriteMask =
        D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE;
    hr = device->CreateBlendState(&blendDesc, CompositeBlend_.GetAddressOf());
    if (FAILED(hr) || !CompositeBlend_)
        return cleanupFailure(FAILED(hr) ? hr : E_FAIL, "compositeBlend", "CreateBlendState failed");

    if (failStep(12U))
        return cleanupFailure(simulatedHr, "bloomDepthState", "Simulated bloom depth state creation failure");
    D3D11_DEPTH_STENCIL_DESC depthDesc{};
    depthDesc.DepthEnable = FALSE;
    depthDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    depthDesc.DepthFunc = D3D11_COMPARISON_ALWAYS;
    depthDesc.StencilEnable = FALSE;
    depthDesc.StencilReadMask = D3D11_DEFAULT_STENCIL_READ_MASK;
    depthDesc.StencilWriteMask = D3D11_DEFAULT_STENCIL_WRITE_MASK;
    hr = device->CreateDepthStencilState(&depthDesc, BloomDepthState_.GetAddressOf());
    if (FAILED(hr) || !BloomDepthState_)
        return cleanupFailure(FAILED(hr) ? hr : E_FAIL, "bloomDepthState", "CreateDepthStencilState failed");

    if (failStep(13U))
        return cleanupFailure(simulatedHr, "rasterizerState", "Simulated pipeline rasterizer creation failure");
    D3D11_RASTERIZER_DESC rasterDesc{};
    rasterDesc.FillMode = D3D11_FILL_SOLID;
    rasterDesc.CullMode = D3D11_CULL_NONE;
    rasterDesc.DepthClipEnable = TRUE;
    hr = device->CreateRasterizerState(&rasterDesc, RasterizerState_.GetAddressOf());
    if (FAILED(hr) || !RasterizerState_)
        return cleanupFailure(FAILED(hr) ? hr : E_FAIL, "rasterizerState", "CreateRasterizerState failed");

    Initialized_ = true;
    DeviceLost_ = false;
    LastDeviceLostHr_ = 0;
    Prepared_ = false;
    FaultMapCalls_ = 0;
    return Result<Unit>::Success(Unit{});
}

Result<Unit> D3D11BloomPipeline::EnsurePrivateTargets(std::uint32_t width, std::uint32_t height)
{
    if (!Initialized_ || Device_ == nullptr || Context_ == nullptr)
    {
        return Fail<Unit>(ErrorCode::Unknown, "Bloom pipeline is not initialized", "bloomPipeline");
    }
    if (DeviceLost_)
    {
        return Fail<Unit>(ErrorCode::Unknown, "Bloom pipeline device removal latched", "device",
            static_cast<std::int64_t>(LastDeviceLostHr_));
    }
    if (width == 0 || height == 0)
    {
        return Fail<Unit>(ErrorCode::InvalidArgument, "Private target dimensions must be positive", "dimensions");
    }

    const std::uint32_t halfW = (width / 2U == 0U) ? 1U : (width / 2U);
    const std::uint32_t halfH = (height / 2U == 0U) ? 1U : (height / 2U);
    if (AllocatedWidth_ == width && AllocatedHeight_ == height
        && StarHdr_.Rtv && StarHdr_.Srv && SoftTemp_.Rtv && SoftTemp_.Srv && SoftBlur_.Rtv && SoftBlur_.Srv)
    {
        return Result<Unit>::Success(Unit{});
    }

    PrivateTarget candHdr, candTemp, candBlur;
    PrivateTarget* targets[3] = {&candHdr, &candTemp, &candBlur};
    const std::uint32_t dimsW[3] = {width, halfW, halfW};
    const std::uint32_t dimsH[3] = {height, halfH, halfH};

    std::uint32_t step = 0;
    for (int i = 0; i < 3; ++i)
    {
        PrivateTarget& t = *targets[i];
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = dimsW[i];
        desc.Height = dimsH[i];
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R11G11B10_FLOAT;
        desc.SampleDesc.Count = 1;
        desc.SampleDesc.Quality = 0;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

        ++step;
        if (FaultConfig_.FailTargetResourceIndex == step)
        {
            const HRESULT simHr = static_cast<HRESULT>(FaultConfig_.SimulatedFailureHresult);
            NoteD3DFailure(simHr);
            return Fail<Unit>(ErrorCode::Unknown, "Simulated private texture failure", "privateTarget", static_cast<std::int64_t>(simHr));
        }
        HRESULT hr = Device_->CreateTexture2D(&desc, nullptr, t.Texture.GetAddressOf());
        if (FAILED(hr) || !t.Texture)
        {
            hr = FAILED(hr) ? hr : E_FAIL;
            NoteD3DFailure(hr);
            return Fail<Unit>(ErrorCode::Unknown, "Private texture creation failed", "privateTarget", static_cast<std::int64_t>(hr));
        }

        ++step;
        if (FaultConfig_.FailTargetResourceIndex == step)
        {
            const HRESULT simHr = static_cast<HRESULT>(FaultConfig_.SimulatedFailureHresult);
            NoteD3DFailure(simHr);
            return Fail<Unit>(ErrorCode::Unknown, "Simulated private RTV failure", "privateTargetRtv", static_cast<std::int64_t>(simHr));
        }
        hr = Device_->CreateRenderTargetView(t.Texture.Get(), nullptr, t.Rtv.GetAddressOf());
        if (FAILED(hr) || !t.Rtv)
        {
            hr = FAILED(hr) ? hr : E_FAIL;
            NoteD3DFailure(hr);
            return Fail<Unit>(ErrorCode::Unknown, "Private RTV creation failed", "privateTargetRtv", static_cast<std::int64_t>(hr));
        }

        ++step;
        if (FaultConfig_.FailTargetResourceIndex == step)
        {
            const HRESULT simHr = static_cast<HRESULT>(FaultConfig_.SimulatedFailureHresult);
            NoteD3DFailure(simHr);
            return Fail<Unit>(ErrorCode::Unknown, "Simulated private SRV failure", "privateTargetSrv", static_cast<std::int64_t>(simHr));
        }
        hr = Device_->CreateShaderResourceView(t.Texture.Get(), nullptr, t.Srv.GetAddressOf());
        if (FAILED(hr) || !t.Srv)
        {
            hr = FAILED(hr) ? hr : E_FAIL;
            NoteD3DFailure(hr);
            return Fail<Unit>(ErrorCode::Unknown, "Private SRV creation failed", "privateTargetSrv", static_cast<std::int64_t>(hr));
        }
    }

    StarHdr_ = std::move(candHdr);
    SoftTemp_ = std::move(candTemp);
    SoftBlur_ = std::move(candBlur);
    AllocatedWidth_ = width;
    AllocatedHeight_ = height;
    Prepared_ = false;
    return Result<Unit>::Success(Unit{});
}

Result<Unit> D3D11BloomPipeline::PrepareFrame(
    const RenderSettings& settings,
    std::uint32_t width,
    std::uint32_t height)
{
    Prepared_ = false;
    if (!Initialized_ || Device_ == nullptr || Context_ == nullptr)
    {
        return Fail<Unit>(ErrorCode::Unknown, "Bloom pipeline is not initialized", "bloomPipeline");
    }
    if (DeviceLost_)
    {
        return Fail<Unit>(ErrorCode::Unknown, "Bloom pipeline device removal latched", "device",
            static_cast<std::int64_t>(LastDeviceLostHr_));
    }
    if (!settings.IsFinite() || !RenderSettingsValidator::Validate(settings).IsValid()
        || settings.BloomMode != BloomMode::Custom)
    {
        return Fail<Unit>(ErrorCode::InvalidArgument, "PrepareFrame requires valid Custom settings", "settings");
    }
    if (width == 0 || height == 0)
    {
        return Fail<Unit>(ErrorCode::InvalidArgument, "Frame dimensions must be positive", "dimensions");
    }

    Result<Unit> ensured = EnsurePrivateTargets(width, height);
    if (ensured.HasError())
    {
        return ensured;
    }

    const float targetW = static_cast<float>(width);
    const float targetH = static_cast<float>(height);

    BloomCompositeConstantsData comp{};
    comp.ScreenSize[0] = targetW;
    comp.ScreenSize[1] = targetH;
    comp.InvScreenSize[0] = 1.0F / targetW;
    comp.InvScreenSize[1] = 1.0F / targetH;
    comp.BloomThreshold = settings.BloomThreshold;
    comp.BloomIntensity = settings.BloomIntensity;
    comp.ExtinctionPreview = settings.Extinction;
    comp.DimmingPreview = settings.Dimming;
    comp.EnableTonemapping = 0;
    comp.OutputSrgb = 0;
    Result<Unit> compMap = MapConstantBuffer(CompositeCB_.Get(), &comp, sizeof(comp));
    if (compMap.HasError())
    {
        return compMap;
    }

    if (settings.BloomPipeline == CustomBloomPipeline::SoftHdr && settings.BloomIntensity > 0.0F)
    {
        const std::uint32_t halfW = (width / 2U == 0U) ? 1U : (width / 2U);
        const std::uint32_t halfH = (height / 2U == 0U) ? 1U : (height / 2U);
        const float halfWf = static_cast<float>(halfW);
        const float halfHf = static_cast<float>(halfH);

        SoftPrefilterConstantsData pre{};
        pre.SourceSize[0] = targetW;
        pre.SourceSize[1] = targetH;
        pre.InvSourceSize[0] = 1.0F / targetW;
        pre.InvSourceSize[1] = 1.0F / targetH;
        pre.BloomThreshold = settings.BloomThreshold;
        pre.BloomKnee = kSoftBloomKnee;
        pre.OutputSize[0] = halfWf;
        pre.OutputSize[1] = halfHf;
        pre.InvOutputSize[0] = 1.0F / halfWf;
        pre.InvOutputSize[1] = 1.0F / halfHf;
        Result<Unit> preMap = MapConstantBuffer(PrefilterCB_.Get(), &pre, sizeof(pre));
        if (preMap.HasError())
        {
            return preMap;
        }

        SoftBlurConstantsData blur{};
        blur.TexelSize[0] = 1.0F / halfWf;
        blur.TexelSize[1] = 1.0F / halfHf;
        blur.BloomSpread = (settings.BloomIntensity / 2.0F) * kSoftSpreadScale;
        blur.Pad = 0.0F;
        Result<Unit> blurMap = MapConstantBuffer(BlurCB_.Get(), &blur, sizeof(blur));
        if (blurMap.HasError())
        {
            return blurMap;
        }
    }

    PreparedSettings_ = settings;
    PreparedWidth_ = width;
    PreparedHeight_ = height;
    Prepared_ = true;
    return Result<Unit>::Success(Unit{});
}

Result<Unit> D3D11BloomPipeline::ExecuteCustomPasses(
    ID3D11RenderTargetView* sceneRtv,
    std::uint32_t width,
    std::uint32_t height,
    const RenderSettings& settings)
{
    if (!Initialized_ || Device_ == nullptr || Context_ == nullptr)
    {
        return Fail<Unit>(ErrorCode::Unknown, "Bloom pipeline is not initialized", "bloomPipeline");
    }
    if (DeviceLost_)
    {
        return Fail<Unit>(ErrorCode::Unknown, "Bloom pipeline device removal latched", "device",
            static_cast<std::int64_t>(LastDeviceLostHr_));
    }
    if (!Prepared_ || !(settings == PreparedSettings_) || width != PreparedWidth_ || height != PreparedHeight_
        || width != AllocatedWidth_ || height != AllocatedHeight_
        || settings.BloomMode != BloomMode::Custom || !StarHdr_.Rtv || !StarHdr_.Srv || !SoftTemp_.Rtv || !SoftTemp_.Srv
        || !SoftBlur_.Rtv || !SoftBlur_.Srv)
    {
        return Fail<Unit>(ErrorCode::InvalidArgument, "ExecuteCustomPasses requires matching prior PrepareFrame", "state");
    }

    if (!ViewOnDevice(sceneRtv, Device_))
    {
        Prepared_ = false;
        return Fail<Unit>(ErrorCode::InvalidArgument, "Composite scene RTV is null or on another device", "sceneRtv");
    }

    D3D11StateScope scope(Context_);
    if (!scope.IsCaptured())
    {
        Prepared_ = false;
        return Fail<Unit>(ErrorCode::Unknown, "D3D11 state capture failed in bloom pipeline", "context");
    }

    {
        UINT instanceCount = 0;
        ID3D11GeometryShader* gs = nullptr;
        Context_->GSGetShader(&gs, nullptr, &instanceCount);
        if (gs != nullptr)
        {
            gs->Release();
            Prepared_ = false;
            return Fail<Unit>(ErrorCode::Unknown, "Non-null GS bound during bloom pipeline", "gs");
        }
        ID3D11HullShader* hs = nullptr;
        Context_->HSGetShader(&hs, nullptr, &instanceCount);
        if (hs != nullptr)
        {
            hs->Release();
            Prepared_ = false;
            return Fail<Unit>(ErrorCode::Unknown, "Non-null HS bound during bloom pipeline", "hs");
        }
        ID3D11DomainShader* ds = nullptr;
        Context_->DSGetShader(&ds, nullptr, &instanceCount);
        if (ds != nullptr)
        {
            ds->Release();
            Prepared_ = false;
            return Fail<Unit>(ErrorCode::Unknown, "Non-null DS bound during bloom pipeline", "ds");
        }
    }

    const float targetW = static_cast<float>(width);
    const float targetH = static_cast<float>(height);
    const std::uint32_t halfW = (width / 2U == 0U) ? 1U : (width / 2U);
    const std::uint32_t halfH = (height / 2U == 0U) ? 1U : (height / 2U);
    const D3D11_VIEWPORT fullViewport{0.0F, 0.0F, targetW, targetH, 0.0F, 1.0F};
    const D3D11_VIEWPORT halfViewport{0.0F, 0.0F, static_cast<float>(halfW), static_cast<float>(halfH), 0.0F, 1.0F};
    const float blendFactor[4] = {1.0F, 1.0F, 1.0F, 1.0F};
    ID3D11ShaderResourceView* nullSrv = nullptr;
    ID3D11Buffer* nullVsCb = nullptr;
    ID3D11SamplerState* sampler = LinearSampler_.Get();

    Context_->IASetInputLayout(nullptr);
    Context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    Context_->VSSetShader(FullscreenVS_.Get(), nullptr, 0);
    Context_->VSSetConstantBuffers(0, 1, &nullVsCb);
    Context_->PSSetSamplers(0, 1, &sampler);
    Context_->OMSetDepthStencilState(BloomDepthState_.Get(), 0);
    Context_->RSSetState(RasterizerState_.Get());
    Context_->PSSetShaderResources(0, 1, &nullSrv);

    const auto bindOnlyRtv = [this](ID3D11RenderTargetView* rtv) noexcept
    {
        ID3D11RenderTargetView* rtvs[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
        rtvs[0] = rtv;
        Context_->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rtvs, nullptr);
    };

    const bool softNonZero = settings.BloomPipeline == CustomBloomPipeline::SoftHdr && settings.BloomIntensity > 0.0F;
    if (softNonZero)
    {
        ID3D11RenderTargetView* tempRtv = SoftTemp_.Rtv.Get();
        ID3D11ShaderResourceView* hdrSrv = StarHdr_.Srv.Get();
        ID3D11Buffer* preCb = PrefilterCB_.Get();

        Context_->RSSetViewports(1, &halfViewport);
        bindOnlyRtv(tempRtv);
        Context_->OMSetBlendState(nullptr, blendFactor, 0xFFFFFFFFU);
        Context_->PSSetShaderResources(0, 1, &hdrSrv);
        Context_->PSSetConstantBuffers(0, 1, &preCb);
        Context_->PSSetShader(SoftPrefilterPS_.Get(), nullptr, 0);
        Context_->Draw(3, 0);

        ID3D11RenderTargetView* blurRtv = SoftBlur_.Rtv.Get();
        ID3D11ShaderResourceView* tempSrv = SoftTemp_.Srv.Get();
        ID3D11Buffer* blurCb = BlurCB_.Get();

        Context_->PSSetShaderResources(0, 1, &nullSrv);
        bindOnlyRtv(blurRtv);
        Context_->OMSetBlendState(nullptr, blendFactor, 0xFFFFFFFFU);
        Context_->PSSetShaderResources(0, 1, &tempSrv);
        Context_->PSSetConstantBuffers(0, 1, &blurCb);
        Context_->PSSetShader(BlurXPS_.Get(), nullptr, 0);
        Context_->Draw(3, 0);

        ID3D11ShaderResourceView* blurSrv = SoftBlur_.Srv.Get();

        Context_->PSSetShaderResources(0, 1, &nullSrv);
        bindOnlyRtv(tempRtv);
        Context_->OMSetBlendState(nullptr, blendFactor, 0xFFFFFFFFU);
        Context_->PSSetShaderResources(0, 1, &blurSrv);
        Context_->PSSetShader(BlurYPS_.Get(), nullptr, 0);
        Context_->Draw(3, 0);
    }

    {
        ID3D11ShaderResourceView* nullPair[2] = {nullptr, nullptr};
        Context_->PSSetShaderResources(0, 2, nullPair);

        Context_->RSSetViewports(1, &fullViewport);
        bindOnlyRtv(sceneRtv);
        Context_->OMSetBlendState(CompositeBlend_.Get(), blendFactor, 0xFFFFFFFFU);
        Context_->VSSetShader(FullscreenVS_.Get(), nullptr, 0);

        ID3D11Buffer* compCb = CompositeCB_.Get();
        Context_->PSSetConstantBuffers(0, 1, &compCb);

        if (settings.BloomPipeline == CustomBloomPipeline::SoftHdr)
        {
            ID3D11ShaderResourceView* softTempSrv = SoftTemp_.Srv.Get();
            ID3D11ShaderResourceView* hdrSrv = StarHdr_.Srv.Get();
            ID3D11ShaderResourceView* srvs[2] = {hdrSrv, (settings.BloomIntensity == 0.0F) ? hdrSrv : softTempSrv};
            Context_->PSSetShaderResources(0, 2, srvs);
            Context_->PSSetShader(SoftCompositePS_.Get(), nullptr, 0);
        }
        else
        {
            ID3D11ShaderResourceView* hdrSrv = StarHdr_.Srv.Get();
            Context_->PSSetShaderResources(0, 1, &hdrSrv);
            Context_->PSSetShader(ClassicCompositePS_.Get(), nullptr, 0);
        }
        Context_->Draw(3, 0);
    }

    Prepared_ = false;
    const HRESULT removedHr = Device_->GetDeviceRemovedReason();
    if (FAILED(removedHr))
    {
        NoteD3DFailure(removedHr);
        return Fail<Unit>(ErrorCode::Unknown, "Device removed during custom bloom passes", "device",
            static_cast<std::int64_t>(removedHr));
    }
    return Result<Unit>::Success(Unit{});
}

Result<Unit> D3D11BloomPipeline::MapConstantBuffer(ID3D11Buffer* buffer, const void* data, std::size_t byteCount)
{
    ++FaultMapCalls_;
    if (FaultConfig_.FailMapCallIndex != 0 && FaultConfig_.FailMapCallIndex == FaultMapCalls_)
    {
        const HRESULT simHr = static_cast<HRESULT>(FaultConfig_.SimulatedFailureHresult);
        NoteD3DFailure(simHr);
        return Fail<Unit>(ErrorCode::Unknown, "Simulated bloom constant Map failure", "bloomCB.Map",
            static_cast<std::int64_t>(simHr));
    }

    D3D11_MAPPED_SUBRESOURCE mapped{};
    const HRESULT hr = Context_->Map(buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    if (FAILED(hr))
    {
        NoteD3DFailure(hr);
        return Fail<Unit>(ErrorCode::Unknown, "Bloom constant buffer Map failed", "bloomCB.Map",
            static_cast<std::int64_t>(hr));
    }
    if (mapped.pData == nullptr)
    {
        Context_->Unmap(buffer, 0);
        NoteD3DFailure(E_FAIL);
        return Fail<Unit>(ErrorCode::Unknown, "Bloom constant buffer Map returned null", "bloomCB.Map",
            static_cast<std::int64_t>(E_FAIL));
    }
    std::memcpy(mapped.pData, data, byteCount);
    Context_->Unmap(buffer, 0);
    return Result<Unit>::Success(Unit{});
}

void D3D11BloomPipeline::ReleasePrivateTargets() noexcept
{
    StarHdr_.Srv.Reset();
    StarHdr_.Rtv.Reset();
    StarHdr_.Texture.Reset();
    SoftTemp_.Srv.Reset();
    SoftTemp_.Rtv.Reset();
    SoftTemp_.Texture.Reset();
    SoftBlur_.Srv.Reset();
    SoftBlur_.Rtv.Reset();
    SoftBlur_.Texture.Reset();
    AllocatedWidth_ = 0;
    AllocatedHeight_ = 0;
    Prepared_ = false;
}

Result<Unit> D3D11BloomPipeline::Shutdown()
{
    ReleasePrivateTargets();

    RasterizerState_.Reset();
    BloomDepthState_.Reset();
    CompositeBlend_.Reset();
    LinearSampler_.Reset();
    BlurCB_.Reset();
    PrefilterCB_.Reset();
    CompositeCB_.Reset();

    SoftCompositePS_.Reset();
    BlurYPS_.Reset();
    BlurXPS_.Reset();
    SoftPrefilterPS_.Reset();
    ClassicCompositePS_.Reset();
    FullscreenVS_.Reset();

    Device_ = nullptr;
    Context_ = nullptr;
    Initialized_ = false;
    DeviceLost_ = false;
    LastDeviceLostHr_ = 0;
    Prepared_ = false;
    PreparedSettings_ = RenderSettings{};
    PreparedWidth_ = 0;
    PreparedHeight_ = 0;
    FaultMapCalls_ = 0;
    return Result<Unit>::Success(Unit{});
}

void D3D11BloomPipeline::SetFaultConfigForTesting(const D3D11BloomFaultConfig& config) noexcept
{
    FaultConfig_ = config;
    FaultMapCalls_ = 0;
}

bool D3D11BloomPipeline::IsInitialized() const noexcept { return Initialized_; }
bool D3D11BloomPipeline::IsDeviceLost() const noexcept { return DeviceLost_; }
bool D3D11BloomPipeline::HasPrivateTargets() const noexcept
{
    return StarHdr_.Texture != nullptr && SoftTemp_.Texture != nullptr && SoftBlur_.Texture != nullptr;
}
ID3D11RenderTargetView* D3D11BloomPipeline::GetStarHdrRtv() const noexcept { return StarHdr_.Rtv.Get(); }
std::uint32_t D3D11BloomPipeline::AllocatedWidth() const noexcept { return AllocatedWidth_; }
std::uint32_t D3D11BloomPipeline::AllocatedHeight() const noexcept { return AllocatedHeight_; }

void D3D11BloomPipeline::NoteD3DFailure(HRESULT hr) noexcept
{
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
