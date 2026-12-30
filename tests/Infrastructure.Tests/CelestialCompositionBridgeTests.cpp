#include "Infrastructure/F4SE/CelestialCompositionBridge.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>

namespace
{
    using namespace StarrySkies;

    static_assert(sizeof(CsCelestialCompositionFrame) == 96);
    static_assert(sizeof(CsCelestialCompositionRegistration) == 24);
    static_assert(offsetof(CsCelestialCompositionFrame, CloudTransmittance) == 64);
    static_assert(offsetof(CsCelestialCompositionFrame, SceneColor) == 72);
    static_assert(offsetof(CsCelestialCompositionFrame, MotionVectors) == 80);
    static_assert(offsetof(CsCelestialCompositionFrame, Depth) == 88);

    std::size_t g_checks = 0;
    std::size_t g_failures = 0;
    bool g_acceptRegistration = true;
    CsCelestialCompositionRegistration g_registration{};
    CsCelestialCompositionCallback g_unregisteredCallback = nullptr;
    void* g_unregisteredUser = nullptr;

    void Expect(bool condition, const char* detail)
    {
        ++g_checks;
        if (!condition)
        {
            ++g_failures;
            std::printf("FAIL: %s\n", detail);
        }
    }

    void DummyCallback(const CsCelestialCompositionFrame*, void*)
    {
    }

    bool FakeRegister(const CsCelestialCompositionRegistration* registration)
    {
        if (registration != nullptr)
        {
            g_registration = *registration;
        }
        return g_acceptRegistration;
    }

    bool FakeUnregister(CsCelestialCompositionCallback callback, void* user)
    {
        g_unregisteredCallback = callback;
        g_unregisteredUser = user;
        return g_acceptRegistration;
    }

    CsCelestialCompositionFrame MakeSource()
    {
        CsCelestialCompositionFrame source{};
        source.Size = sizeof(source);
        source.Version = CsCelestialCompositionApiVersion;
        source.EngineFrame = 73;
        source.Flags = CsCelestialCompositionFlagCloudTransmittanceValid
            | CsCelestialCompositionFlagSceneColorValid
            | CsCelestialCompositionFlagMotionVectorsValid
            | CsCelestialCompositionFlagDepthValid
            | CsCelestialCompositionFlagLinearPreTonemap;
        source.RenderWidth = 640;
        source.RenderHeight = 360;
        source.OutputWidth = 2560;
        source.OutputHeight = 1440;
        source.TransmittanceWidth = 2560;
        source.TransmittanceHeight = 1440;
        source.OutputViewport[2] = 2560.0F;
        source.OutputViewport[3] = 1440.0F;
        source.OutputViewport[4] = 0.01F;
        source.OutputViewport[5] = 1.0F;
        source.CloudTransmittance = reinterpret_cast<ID3D11ShaderResourceView*>(0x1000);
        source.SceneColor = reinterpret_cast<ID3D11RenderTargetView*>(0x2000);
        source.MotionVectors = reinterpret_cast<ID3D11RenderTargetView*>(0x3000);
        source.Depth = reinterpret_cast<ID3D11DepthStencilView*>(0x4000);
        return source;
    }

    void TestRegistry()
    {
        int user = 0;
        Expect(!RegisterCelestialComposition({}, &DummyCallback, &user), "empty API registration rejected");
        Expect(!UnregisterCelestialComposition({}, &DummyCallback, &user), "empty API unregistration rejected");

        CelestialCompositionApi api{&FakeRegister, &FakeUnregister};
        Expect(!RegisterCelestialComposition(api, nullptr, &user), "null callback registration rejected");
        Expect(RegisterCelestialComposition(api, &DummyCallback, &user), "valid registration succeeds");
        Expect(g_registration.Size == sizeof(g_registration)
            && g_registration.Version == CsCelestialCompositionApiVersion
            && g_registration.Callback == &DummyCallback && g_registration.User == &user,
            "registration ABI fields forwarded");

        g_acceptRegistration = false;
        Expect(!RegisterCelestialComposition(api, &DummyCallback, &user), "provider registration failure returned");
        Expect(!UnregisterCelestialComposition(api, &DummyCallback, &user), "provider unregistration failure returned");
        g_acceptRegistration = true;
        Expect(UnregisterCelestialComposition(api, &DummyCallback, &user), "valid unregistration succeeds");
        Expect(g_unregisteredCallback == &DummyCallback && g_unregisteredUser == &user,
            "unregistration callback identity forwarded");
    }

    void ExpectRejected(const CsCelestialCompositionFrame& source, const EngineFrame& base, const char* detail)
    {
        EngineFrame destination = base;
        Expect(!ApplyCelestialCompositionFrame(source, destination) && destination == base, detail);
    }

    void TestFrameApplication()
    {
        const CsCelestialCompositionFrame valid = MakeSource();
        EngineFrame base{};
        base.Sequence = 99;
        base.Targets.Width = 640;
        base.Targets.Height = 360;
        base.IsValid = true;

        EngineFrame destination = base;
        Expect(ApplyCelestialCompositionFrame(valid, destination), "valid CS frame applied");
        Expect(destination.Sequence == base.Sequence && destination.IsValid,
            "existing frame identity and transforms preserved");
        Expect(destination.Targets.SceneColorRtv == valid.SceneColor
            && destination.Targets.MotionRtv == valid.MotionVectors
            && destination.Targets.DepthDsv == valid.Depth
            && destination.Targets.HasSceneColor && destination.Targets.HasMotion && destination.Targets.HasDepth,
            "borrowed output views applied");
        Expect(destination.Targets.Width == 2560 && destination.Targets.Height == 1440
            && destination.Viewport.Width == 2560.0F && destination.Viewport.Height == 1440.0F
            && destination.Viewport.MinDepth == 0.01F && destination.Viewport.MaxDepth == 1.0F,
            "output extent and viewport applied");
        Expect(destination.CloudTransmittance.IsValid
            && destination.CloudTransmittance.Srv == valid.CloudTransmittance
            && std::abs(destination.CloudTransmittance.UvScaleX - 0.25F) < 1e-6F
            && std::abs(destination.CloudTransmittance.UvScaleY - 0.25F) < 1e-6F,
            "active render rectangle converted to mask UV scale");

        CsCelestialCompositionFrame source = valid;
        source.Size -= 4;
        ExpectRejected(source, base, "short ABI frame rejected without mutation");
        source = valid;
        source.Version = 2;
        ExpectRejected(source, base, "unknown ABI version rejected");
        source = valid;
        source.EngineFrame = 0;
        ExpectRejected(source, base, "zero engine frame rejected");
        source = valid;
        source.Flags &= ~CsCelestialCompositionFlagCloudTransmittanceValid;
        ExpectRejected(source, base, "invalid cloud mask flag rejected");
        source = valid;
        source.Flags &= ~CsCelestialCompositionFlagLinearPreTonemap;
        ExpectRejected(source, base, "non-linear frame rejected");
        source = valid;
        source.CloudTransmittance = nullptr;
        ExpectRejected(source, base, "null cloud mask rejected");
        source = valid;
        source.SceneColor = nullptr;
        ExpectRejected(source, base, "null scene view rejected");
        source = valid;
        source.MotionVectors = nullptr;
        ExpectRejected(source, base, "null motion view rejected");
        source = valid;
        source.Depth = nullptr;
        ExpectRejected(source, base, "null depth view rejected");
        source = valid;
        source.RenderWidth = 0;
        ExpectRejected(source, base, "zero active width rejected");
        source = valid;
        source.OutputHeight = 0;
        ExpectRejected(source, base, "zero output height rejected");
        source = valid;
        source.TransmittanceWidth = 0;
        ExpectRejected(source, base, "zero mask width rejected");
        source = valid;
        source.RenderWidth = source.TransmittanceWidth + 1;
        ExpectRejected(source, base, "active rectangle larger than mask rejected");
        source = valid;
        source.OutputViewport[0] = std::numeric_limits<float>::quiet_NaN();
        ExpectRejected(source, base, "nonfinite viewport rejected");
        source = valid;
        source.OutputViewport[2] = 0.0F;
        ExpectRejected(source, base, "zero viewport width rejected");
        source = valid;
        source.OutputViewport[4] = 0.9F;
        source.OutputViewport[5] = 0.8F;
        ExpectRejected(source, base, "reversed depth range rejected");
    }
}

int main()
{
    TestRegistry();
    TestFrameApplication();
    std::printf("CelestialCompositionBridgeTests checks=%zu failures=%zu\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
