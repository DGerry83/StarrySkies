#include <F4SE/Impl/PCH.hpp>

#include "Infrastructure/F4SE/EngineFrameReader.h"
#include "Infrastructure/F4SE/StarRenderHook.h"

#include <RE/B/BSGraphics_DepthStencilTarget.hpp>
#include <RE/B/BSGraphics_RenderTarget.hpp>
#include <RE/B/BSGraphics_RenderTargetData.hpp>
#include <RE/B/BSGraphics_RendererData.hpp>
#include <RE/B/BSGraphics_RendererShadowState.hpp>
#include <RE/B/BSGraphics_ViewData.hpp>
#include <RE/N/NiAVObject.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <type_traits>

namespace
{
    using namespace StarrySkies;
    using RE::BSGraphics::RenderTargetManager;
    using RE::BSGraphics::RendererData;
    using RE::BSGraphics::RendererShadowState;

    static_assert(std::is_trivially_copyable_v<SkyTransformSnapshot>);
    static_assert(std::is_trivially_copyable_v<ViewportSnapshot>);
    static_assert(std::is_trivially_copyable_v<RenderTargetSnapshot>);
    static_assert(std::is_trivially_copyable_v<EngineFrame>);
    static_assert(std::is_trivially_destructible_v<EngineFrame>);
    static_assert(sizeof(EngineFrame) < 1024);
    static_assert(EngineFrameReader::SceneColorLogicalId == 1);
    static_assert(EngineFrameReader::MotionLogicalId == 32);
    static_assert(EngineFrameReader::DepthLogicalId == 1);
    static_assert(EngineFrameReader::WorldTransformOffset == 0x70);
    static_assert(EngineFrameReader::PreviousWorldTransformOffset == 0xC0);

    int g_checks = 0;
    int g_failures = 0;
    int g_cases = 0;

    std::size_t g_comQueryCalls = 0;
    std::size_t g_comAddRefCalls = 0;
    std::size_t g_comReleaseCalls = 0;
    std::size_t g_comOtherCalls = 0;

    void Expect(bool condition, const char* detail)
    {
        ++g_checks;
        if (!condition)
        {
            ++g_failures;
            std::cout << "FAIL: " << detail << '\n';
        }
    }

    using FakeSlotFn = std::uintptr_t(__fastcall*)(void* self);

    struct FakeViewObject
    {
        FakeSlotFn* VTable;
        std::uintptr_t Padding[8]{};
    };

    std::uintptr_t __fastcall FakeQueryInterface(void* /*self*/)
    {
        ++g_comQueryCalls;
        return 0;
    }

    std::uintptr_t __fastcall FakeAddRef(void* /*self*/)
    {
        ++g_comAddRefCalls;
        return 1;
    }

    std::uintptr_t __fastcall FakeRelease(void* /*self*/)
    {
        ++g_comReleaseCalls;
        return 0;
    }

    std::uintptr_t __fastcall FakeOtherMethod(void* /*self*/)
    {
        ++g_comOtherCalls;
        return 0;
    }

    std::array<FakeSlotFn, 8> g_fakeSlots{
        &FakeQueryInterface,
        &FakeAddRef,
        &FakeRelease,
        &FakeOtherMethod,
        &FakeOtherMethod,
        &FakeOtherMethod,
        &FakeOtherMethod,
        &FakeOtherMethod
    };

    struct ViewSet
    {
        FakeViewObject Scene{ g_fakeSlots.data() };
        FakeViewObject DecoyScene{ g_fakeSlots.data() };
        FakeViewObject Motion{ g_fakeSlots.data() };
        FakeViewObject DecoyMotion{ g_fakeSlots.data() };
        FakeViewObject Depth{ g_fakeSlots.data() };
        FakeViewObject DepthArrayDecoy{ g_fakeSlots.data() };
        FakeViewObject SlotDecoy{ g_fakeSlots.data() };

        static REX::W32::ID3D11RenderTargetView* AsRtv(FakeViewObject& view)
        {
            return reinterpret_cast<REX::W32::ID3D11RenderTargetView*>(&view);
        }

        static REX::W32::ID3D11DepthStencilView* AsDsv(FakeViewObject& view)
        {
            return reinterpret_cast<REX::W32::ID3D11DepthStencilView*>(&view);
        }

        void Wire(RendererData& rd, RenderTargetManager& mgr)
        {
            mgr.renderTargetIDs[EngineFrameReader::SceneColorLogicalId] = 7;
            rd.renderTargets[7].rtView = AsRtv(Scene);
            rd.renderTargets[1].rtView = AsRtv(DecoyScene);

            mgr.renderTargetIDs[EngineFrameReader::MotionLogicalId] = 40;
            rd.renderTargets[40].rtView = AsRtv(Motion);
            rd.renderTargets[32].rtView = AsRtv(DecoyMotion);

            mgr.depthStencilTargetIDs[EngineFrameReader::DepthLogicalId] = 5;
            rd.depthStencilTargets[5].dsView[0] = AsDsv(Depth);
            rd.depthStencilTargets[5].dsView[1] = AsDsv(DepthArrayDecoy);
            rd.depthStencilTargets[1].dsView[0] = AsDsv(SlotDecoy);
        }
    };

    const std::array<float, 16> kWorldRaw{
        1.25F, -2.5F, 3.75F, 0.0625F,
        -4.125F, 5.625F, -6.875F, -0.3125F,
        7.5F, -8.25F, 9.125F, 42.0F,
        10.5F, -11.25F, 12.75F, 1.5F
    };

    const std::array<float, 16> kPreviousRaw{
        -0.0F, 21.5F, -22.25F, -77.0F,
        23.125F, -24.625F, 25.875F, 0.0F,
        -26.5F, 27.75F, -28.125F, 123.0F,
        -30.25F, 31.5F, -32.75F, 0.75F
    };

    const std::array<float, 16> kProjRaw{
        1.001F, 0.0F, 0.125F, -0.25F,
        0.0F, 2.002F, -0.5F, 0.75F,
        -1.5F, 0.625F, 3.125F, 1.75F,
        0.0625F, -0.375F, -9.5F, 11.25F
    };

    const std::array<float, 3> kViewDir{ 0.25F, 0.5F, 0.75F };
    const std::array<float, 3> kViewRight{ -1.0F, 0.125F, 0.375F };
    const std::array<float, 3> kViewUp{ 0.625F, -0.75F, 0.875F };

    struct EngineFixture
    {
        alignas(16) std::array<std::byte, 0x120> Geometry{};
        std::array<std::byte, 0xB0> Property{};
        RendererShadowState Shadow{};
        RendererData Renderer{};
        RenderTargetManager Manager{};
        ViewSet Views{};
        StarRenderPassContext Context{};

        EngineFixture()
        {
            Geometry.fill(std::byte{ 0 });
            std::memcpy(Geometry.data() + 0x70, kWorldRaw.data(), sizeof(kWorldRaw));
            std::memcpy(Geometry.data() + 0xC0, kPreviousRaw.data(), sizeof(kPreviousRaw));

            std::memcpy(Shadow.cameraData.projMat.data(), kProjRaw.data(), 16);
            std::memcpy(Shadow.cameraData.projMat.data() + 1, kProjRaw.data() + 4, 16);
            std::memcpy(Shadow.cameraData.projMat.data() + 2, kProjRaw.data() + 8, 16);
            std::memcpy(Shadow.cameraData.projMat.data() + 3, kProjRaw.data() + 12, 16);
            std::memcpy(Shadow.cameraData.viewProjUnjittered.data(), kProjRaw.data(), sizeof(kProjRaw));
            std::memcpy(Shadow.cameraData.previousViewProjUnjittered.data(), kProjRaw.data(), sizeof(kProjRaw));
            std::memcpy(&Shadow.cameraData.viewDir, kViewDir.data(), sizeof(kViewDir));
            std::memcpy(&Shadow.cameraData.viewRight, kViewRight.data(), sizeof(kViewRight));
            std::memcpy(&Shadow.cameraData.viewUp, kViewUp.data(), sizeof(kViewUp));

            Shadow.viewport.topLeftX = 3.5F;
            Shadow.viewport.topLeftY = 4.5F;
            Shadow.viewport.width = 1920.0F;
            Shadow.viewport.height = 1080.0F;
            Shadow.viewport.minDepth = 0.25F;
            Shadow.viewport.maxDepth = 0.75F;

            Renderer.shadowState = &Shadow;
            Views.Wire(Renderer, Manager);

            const std::array<float, 4> fade{ 1.0F, 0.9F, 0.8F, 0.75F };
            std::memcpy(Property.data() + 0x70, fade.data(), fade.size() * sizeof(float));
            Context.Pass = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x10000));
            Context.Shader = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x20000));
            Context.Property = Property.data();
            Context.Geometry = Geometry.data();
            Context.Technique = StarRenderHook::SkyTechnique;
            Context.SkyObjectType = StarRenderHook::SkyObjectTypeValue;
            Context.FrameSequence = 424242;
            Context.PropertyVtable = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x7FF7130991E8ULL));
            Context.IsSkyShaderProperty = true;
        }
    };

    bool CheckDefaultInvalidFrame(const EngineFrame& frame, std::uint64_t expectedSequence)
    {
        EngineFrame expected{};
        expected.Sequence = expectedSequence;
        return frame == expected;
    }

    bool CheckTargetOnlyValidExcept(const EngineFrame& frame, int whichInvalid)
    {
        return frame.Targets.HasSceneColor == (whichInvalid != 0)
            && frame.Targets.HasMotion == (whichInvalid != 1)
            && frame.Targets.HasDepth == (whichInvalid != 2)
            && frame.IsValid == false;
    }

    void TestSlotResolverBounds()
    {
        ++g_cases;
        std::array<std::uint32_t, 100> ids{};
        ids[1] = 7;
        ids[32] = 40;
        Expect(EngineFrameReader::ResolveTargetSlotIndex(ids.data(), ids.size(), 1, 101) == 7,
            "logical 1 resolves to mapped physical slot 7");
        Expect(EngineFrameReader::ResolveTargetSlotIndex(ids.data(), ids.size(), 32, 101) == 40,
            "logical 32 resolves to mapped physical slot 40");
        Expect(EngineFrameReader::ResolveTargetSlotIndex(ids.data(), ids.size(), 0, 101) == 0,
            "physical slot 0 is valid when mapped to 0");

        ids[2] = 101;
        ids[3] = 0xFFFFFFFFU;
        Expect(EngineFrameReader::ResolveTargetSlotIndex(ids.data(), ids.size(), 2, 101)
            == EngineFrameReader::InvalidSlotIndex, "physical slot == targetCount rejected");
        Expect(EngineFrameReader::ResolveTargetSlotIndex(ids.data(), ids.size(), 3, 101)
            == EngineFrameReader::InvalidSlotIndex, "physical sentinel 0xFFFFFFFF rejected");
        Expect(EngineFrameReader::ResolveTargetSlotIndex(ids.data(), ids.size(), 100, 101)
            == EngineFrameReader::InvalidSlotIndex, "logical index == slotCount rejected before map read");
        Expect(EngineFrameReader::ResolveTargetSlotIndex(ids.data(), ids.size(), 0xFFFFFFFFU, 101)
            == EngineFrameReader::InvalidSlotIndex, "huge logical index rejected");
        Expect(EngineFrameReader::ResolveTargetSlotIndex(nullptr, ids.size(), 1, 101)
            == EngineFrameReader::InvalidSlotIndex, "null slot map rejected");
        Expect(EngineFrameReader::ResolveTargetSlotIndex(ids.data(), 0, 1, 101)
            == EngineFrameReader::InvalidSlotIndex, "zero slotCount rejected");
        Expect(EngineFrameReader::ResolveTargetSlotIndex(ids.data(), ids.size(), 1, 0)
            == EngineFrameReader::InvalidSlotIndex, "zero targetCount rejects mapped physical 7");
    }

    void TestFullValidRawCopyAndTargetResolution()
    {
        ++g_cases;
        EngineFixture fx;
        Expect(fx.Renderer.renderTargets.size() == 101, "AV renderTargets array size 101");
        Expect(fx.Renderer.depthStencilTargets.size() == 13, "AV depthStencilTargets array size 13");
        Expect(fx.Manager.renderTargetIDs.size() == 100, "AV renderTargetIDs map size 100");
        Expect(fx.Manager.depthStencilTargetIDs.size() == 12, "AV depthStencilTargetIDs map size 12");
        Expect(g_fakeSlots[1] != g_fakeSlots[2], "AddRef and Release trap vtable slots are distinct");

        fx.Renderer.shadowState = reinterpret_cast<RendererShadowState*>(static_cast<std::uintptr_t>(0x1B70));
        const EngineFrame frame = EngineFrameReader::Read(fx.Context, &fx.Renderer, &fx.Manager, &fx.Shadow);
        Expect(frame.Sequence == 424242, "frame sequence copied from pass context");
        Expect(std::memcmp(frame.CurrentSkyTransform.RotationRows.data(), kWorldRaw.data(), 12 * sizeof(float)) == 0,
            "current rotation raw 3x4 rows bit-exact including w lanes");
        Expect(std::memcmp(frame.CurrentSkyTransform.Translation.data(), kWorldRaw.data() + 12, 3 * sizeof(float)) == 0,
            "current translation raw 3 floats bit-exact");
        Expect(std::memcmp(&frame.CurrentSkyTransform.Scale, kWorldRaw.data() + 15, sizeof(float)) == 0,
            "current scale bit-exact");
        Expect(std::memcmp(frame.PreviousSkyTransform.RotationRows.data(), kPreviousRaw.data(), 12 * sizeof(float)) == 0,
            "previous rotation raw 3x4 rows bit-exact including -0.0 sign bit");
        Expect(std::memcmp(frame.PreviousSkyTransform.Translation.data(), kPreviousRaw.data() + 12, 3 * sizeof(float)) == 0,
            "previous translation raw bit-exact");
        Expect(std::memcmp(&frame.PreviousSkyTransform.Scale, kPreviousRaw.data() + 15, sizeof(float)) == 0,
            "previous scale bit-exact");
        Expect(std::memcmp(frame.CameraProjection.Values.data(), kProjRaw.data(), 16 * sizeof(float)) == 0,
            "projection 16 floats copied verbatim from ViewData::projMat without conversion");
        Expect(std::memcmp(frame.CurrentViewProjection.Values.data(), kProjRaw.data(), sizeof(kProjRaw)) == 0
            && std::memcmp(frame.PreviousViewProjection.Values.data(), kProjRaw.data(), sizeof(kProjRaw)) == 0,
            "current and previous unjittered view-projection matrices copied verbatim");
        Expect(std::memcmp(&frame.CameraForward, kViewDir.data(), sizeof(kViewDir)) == 0
            && std::memcmp(&frame.CameraRight, kViewRight.data(), sizeof(kViewRight)) == 0
            && std::memcmp(&frame.CameraUp, kViewUp.data(), sizeof(kViewUp)) == 0,
            "camera forward/right/up vectors copied from ViewData without conversion");
        const std::array<float, 4> expectedFade{ 1.0F, 0.9F, 0.8F, 0.75F };
        Expect(frame.SkyColorFade == expectedFade, "sky color and fade copied from property +0x70");
        Expect(frame.Viewport.TopLeftX == 3.5F && frame.Viewport.TopLeftY == 4.5F
            && frame.Viewport.Width == 1920.0F && frame.Viewport.Height == 1080.0F
            && frame.Viewport.MinDepth == 0.25F && frame.Viewport.MaxDepth == 0.75F,
            "viewport copied verbatim from shadowState+0x90");
        Expect(frame.Targets.Width == 1920 && frame.Targets.Height == 1080, "target dimensions from validated viewport");
        Expect(static_cast<const void*>(frame.Targets.SceneColorRtv) == static_cast<const void*>(&fx.Views.Scene),
            "scene color RTV from physical slot 7 rtView +0x10");
        Expect(static_cast<const void*>(frame.Targets.MotionRtv) == static_cast<const void*>(&fx.Views.Motion),
            "motion RTV from physical slot 40 rtView (not logical slot 32 decoy)");
        Expect(static_cast<const void*>(frame.Targets.DepthDsv) == static_cast<const void*>(&fx.Views.Depth),
            "depth DSV from physical slot 5 dsView[0] +0x08 (not dsView[1] or slot 1)");
        Expect(frame.Targets.HasSceneColor && frame.Targets.HasMotion && frame.Targets.HasDepth,
            "all three target validity flags true");
        Expect(frame.HasTransforms && frame.HasProjection && frame.HasViewport && frame.IsValid,
            "all frame validity flags and IsValid true");

        EngineFrame copy = frame;
        Expect(copy == frame, "EngineFrame value equality");
        copy.Targets.Width = 1280;
        Expect(!(copy == frame), "EngineFrame inequality on target dimension difference");
        Expect(g_comQueryCalls == 0 && g_comAddRefCalls == 0 && g_comReleaseCalls == 0 && g_comOtherCalls == 0,
            "zero COM ownership or vtable calls during valid frame read");
    }

    void TestInvalidSlotsAndNullViews()
    {
        ++g_cases;
        const std::array<std::uint32_t, 3> badScene{ 101U, 0xFFFFFFFFU, 1000U };
        for (const auto badIndex : badScene)
        {
            EngineFixture fx;
            fx.Manager.renderTargetIDs[EngineFrameReader::SceneColorLogicalId] = badIndex;
            const auto frame = EngineFrameReader::Read(fx.Context, &fx.Renderer, &fx.Manager, &fx.Shadow);
            Expect(frame.Targets.SceneColorRtv == nullptr && !frame.Targets.HasSceneColor,
                "scene out-of-bounds physical index produces null/invalid scene view");
            Expect(!frame.IsValid && CheckTargetOnlyValidExcept(frame, 0), "scene invalid does not affect motion/depth flags");
        }

        {
            EngineFixture fx;
            fx.Renderer.renderTargets[7].rtView = nullptr;
            const auto frame = EngineFrameReader::Read(fx.Context, &fx.Renderer, &fx.Manager, &fx.Shadow);
            Expect(frame.Targets.SceneColorRtv == nullptr && !frame.Targets.HasSceneColor && !frame.IsValid,
                "null scene rtView pointer invalidates scene only");
        }

        for (const auto badIndex : badScene)
        {
            EngineFixture fx;
            fx.Manager.renderTargetIDs[EngineFrameReader::MotionLogicalId] = badIndex;
            const auto frame = EngineFrameReader::Read(fx.Context, &fx.Renderer, &fx.Manager, &fx.Shadow);
            Expect(frame.Targets.MotionRtv == nullptr && !frame.Targets.HasMotion,
                "motion out-of-bounds physical index produces null/invalid motion view");
            Expect(!frame.IsValid && CheckTargetOnlyValidExcept(frame, 1), "motion invalid does not affect scene/depth flags");
        }

        {
            EngineFixture fx;
            fx.Renderer.renderTargets[40].rtView = nullptr;
            const auto frame = EngineFrameReader::Read(fx.Context, &fx.Renderer, &fx.Manager, &fx.Shadow);
            Expect(frame.Targets.MotionRtv == nullptr && !frame.Targets.HasMotion && !frame.IsValid,
                "null motion rtView pointer invalidates motion only");
        }

        for (const auto badIndex : std::array<std::uint32_t, 3>{ 13U, 0xFFFFFFFFU, 9999U })
        {
            EngineFixture fx;
            fx.Manager.depthStencilTargetIDs[EngineFrameReader::DepthLogicalId] = badIndex;
            const auto frame = EngineFrameReader::Read(fx.Context, &fx.Renderer, &fx.Manager, &fx.Shadow);
            Expect(frame.Targets.DepthDsv == nullptr && !frame.Targets.HasDepth,
                "depth out-of-bounds physical index produces null/invalid depth view");
            Expect(!frame.IsValid && CheckTargetOnlyValidExcept(frame, 2), "depth invalid does not affect scene/motion flags");
        }

        {
            EngineFixture fx;
            fx.Renderer.depthStencilTargets[5].dsView[0] = nullptr;
            const auto frame = EngineFrameReader::Read(fx.Context, &fx.Renderer, &fx.Manager, &fx.Shadow);
            Expect(frame.Targets.DepthDsv == nullptr && !frame.Targets.HasDepth && !frame.IsValid,
                "null dsView[0] does not fall back to non-null dsView[1]");
        }

        {
            EngineFixture fx;
            fx.Manager.renderTargetIDs[EngineFrameReader::SceneColorLogicalId] = 0;
            fx.Renderer.renderTargets[0].rtView = ViewSet::AsRtv(fx.Views.Scene);
            const auto frame = EngineFrameReader::Read(fx.Context, &fx.Renderer, &fx.Manager, &fx.Shadow);
            Expect(frame.Targets.HasSceneColor && static_cast<const void*>(frame.Targets.SceneColorRtv) == static_cast<const void*>(&fx.Views.Scene),
                "physical slot 0 is accepted as in-bounds");
        }

        Expect(g_comQueryCalls == 0 && g_comAddRefCalls == 0 && g_comReleaseCalls == 0 && g_comOtherCalls == 0,
            "zero COM calls on invalid slot/view paths");
    }

    void TestNullEnginePointersAndViewportValidation()
    {
        ++g_cases;
        {
            EngineFixture fx;
            const auto frame = EngineFrameReader::Read(fx.Context, nullptr, &fx.Manager, &fx.Shadow);
            Expect(frame.HasTransforms && frame.HasProjection && frame.HasViewport,
                "null rendererData leaves explicit shadow-state camera data valid");
            Expect(!frame.Targets.HasSceneColor && !frame.Targets.HasMotion && !frame.Targets.HasDepth && !frame.IsValid,
                "null rendererData invalidates targets and overall frame");
        }
        {
            EngineFixture fx;
            fx.Renderer.shadowState = nullptr;
            const auto frame = EngineFrameReader::Read(fx.Context, &fx.Renderer, &fx.Manager, nullptr);
            Expect(frame.HasTransforms && !frame.HasProjection && !frame.HasViewport, "null shadowState invalidates projection/viewport");
            Expect(frame.Targets.HasSceneColor && frame.Targets.HasMotion && frame.Targets.HasDepth && !frame.IsValid,
                "null shadowState still resolves valid array targets but overall frame invalid");
            Expect(frame.Targets.Width == 0 && frame.Targets.Height == 0, "width/height zero when viewport unavailable");
        }
        {
            EngineFixture fx;
            const auto frame = EngineFrameReader::Read(fx.Context, &fx.Renderer, nullptr, &fx.Shadow);
            Expect(frame.HasTransforms && frame.HasProjection && frame.HasViewport, "null manager keeps non-target parts valid");
            Expect(!frame.Targets.HasSceneColor && !frame.Targets.HasMotion && !frame.Targets.HasDepth && !frame.IsValid,
                "null manager invalidates all targets and IsValid");
            Expect(frame.Targets.SceneColorRtv == nullptr && frame.Targets.MotionRtv == nullptr
                && frame.Targets.DepthDsv == nullptr, "null manager leaves borrowed view pointers null");
        }

        const float nan = std::numeric_limits<float>::quiet_NaN();
        const float inf = std::numeric_limits<float>::infinity();
        struct ViewportCase
        {
            float Width;
            float Height;
            float MinDepth;
            float MaxDepth;
        };
        const std::array<ViewportCase, 11> invalidViewports{
            ViewportCase{ 0.0F, 1080.0F, 0.0F, 1.0F },
            ViewportCase{ -100.0F, 1080.0F, 0.0F, 1.0F },
            ViewportCase{ 1920.0F, 0.0F, 0.0F, 1.0F },
            ViewportCase{ 1920.0F, -1.0F, 0.0F, 1.0F },
            ViewportCase{ nan, 1080.0F, 0.0F, 1.0F },
            ViewportCase{ 1920.0F, inf, 0.0F, 1.0F },
            ViewportCase{ 4294967296.0F, 1080.0F, 0.0F, 1.0F },
            ViewportCase{ 1e30F, 1080.0F, 0.0F, 1.0F },
            ViewportCase{ 1920.0F, 1080.0F, nan, 1.0F },
            ViewportCase{ 1920.0F, 1080.0F, 0.0F, inf },
            ViewportCase{ 1920.0F, 1080.0F, -inf, 1.0F }
        };

        for (const auto& vc : invalidViewports)
        {
            EngineFixture fx;
            fx.Shadow.viewport.width = vc.Width;
            fx.Shadow.viewport.height = vc.Height;
            fx.Shadow.viewport.minDepth = vc.MinDepth;
            fx.Shadow.viewport.maxDepth = vc.MaxDepth;
            const auto frame = EngineFrameReader::Read(fx.Context, &fx.Renderer, &fx.Manager, &fx.Shadow);
            Expect(!frame.HasViewport && !frame.IsValid, "invalid viewport dimensions/depth invalidate viewport and frame");
            Expect(frame.Targets.Width == 0 && frame.Targets.Height == 0, "invalid viewport produces zero target dimensions");
            Expect(std::memcmp(&frame.Viewport.Width, &vc.Width, sizeof(float)) == 0
                && std::memcmp(&frame.Viewport.MinDepth, &vc.MinDepth, sizeof(float)) == 0,
                "raw viewport values still copied verbatim when marked invalid (bitwise NaN-safe)");
            Expect(frame.HasTransforms && frame.HasProjection, "invalid viewport does not clear transform/projection validity");
        }

        {
            EngineFixture fx;
            fx.Shadow.viewport.topLeftX = -12.5F;
            fx.Shadow.viewport.minDepth = 0.0F;
            fx.Shadow.viewport.maxDepth = 0.0F;
            const auto frame = EngineFrameReader::Read(fx.Context, &fx.Renderer, &fx.Manager, &fx.Shadow);
            Expect(frame.HasViewport && frame.IsValid && frame.Viewport.TopLeftX == -12.5F,
                "negative origin and finite zero depth range accepted");
        }
    }

    void TestEligibilityGuardAndNoInvalidDereference()
    {
        ++g_cases;
        const void* const bogusGeometry = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x1));
        const auto* const bogusRenderer = reinterpret_cast<const RendererData*>(static_cast<std::uintptr_t>(0x1));
        const auto* const bogusManager = reinterpret_cast<const RenderTargetManager*>(static_cast<std::uintptr_t>(0x1));

        std::array<StarRenderPassContext, 9> ineligible{};
        for (std::size_t i = 1; i < ineligible.size(); ++i)
        {
            auto& ctx = ineligible[i];
            ctx.Pass = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x10000));
            ctx.Shader = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x10000));
            ctx.Property = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x10000));
            ctx.Geometry = bogusGeometry;
            ctx.Technique = 3;
            ctx.SkyObjectType = 5;
            ctx.FrameSequence = static_cast<std::uint64_t>(10 + i);
            ctx.PropertyVtable = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x7000));
            ctx.IsSkyShaderProperty = true;
        }
        ineligible[1].Pass = nullptr;
        ineligible[2].Shader = nullptr;
        ineligible[3].Property = nullptr;
        ineligible[4].Geometry = nullptr;
        ineligible[5].Technique = 2;
        ineligible[6].SkyObjectType = 4;
        ineligible[7].IsSkyShaderProperty = false;
        ineligible[7].PropertyVtable = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x9999));
        ineligible[8].IsSkyShaderProperty = false;
        ineligible[8].PropertyVtable = nullptr;

        for (const auto& ctx : ineligible)
        {
            Expect(!StarRenderHook::IsEligiblePass(ctx), "ineligible context rejected by IsEligiblePass");
            const auto frame = EngineFrameReader::Read(ctx, bogusRenderer, bogusManager, nullptr);
            Expect(CheckDefaultInvalidFrame(frame, ctx.FrameSequence),
                "ineligible context with bogus geometry/engine pointers dereferences nothing and returns default invalid frame");
        }

        const auto prodIneligibleFrame = EngineFrameReader::Read(ineligible[5]);
        Expect(CheckDefaultInvalidFrame(prodIneligibleFrame, ineligible[5].FrameSequence),
            "production Read overload checks eligibility before AV singleton address resolution");
        const auto prodWrongVtableFrame = EngineFrameReader::Read(ineligible[7]);
        Expect(CheckDefaultInvalidFrame(prodWrongVtableFrame, ineligible[7].FrameSequence),
            "production Read overload rejects property-vtable identity mismatch before singleton resolution");

        alignas(16) std::array<std::byte, 0x100> rawPass{};
        alignas(16) std::array<std::byte, 0xC0> rawProperty{};
        alignas(16) std::array<std::byte, 0x120> rawGeometry{};
        std::memcpy(rawGeometry.data() + 0x70, kWorldRaw.data(), sizeof(kWorldRaw));
        std::memcpy(rawGeometry.data() + 0xC0, kPreviousRaw.data(), sizeof(kPreviousRaw));

        const void* shaderPtr = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x555000));
        const void* propertyPtr = rawProperty.data();
        const void* geometryPtr = rawGeometry.data();
        const void* skyVtable = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x7FF71BC991E8ULL));
        const void* otherVtable = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x7FF71BC99000ULL));
        std::uint32_t technique = 3;
        std::uint32_t skyType = 5;
        std::memcpy(rawProperty.data(), &skyVtable, sizeof(skyVtable));
        std::memcpy(rawPass.data() + 0x08, &shaderPtr, sizeof(shaderPtr));
        std::memcpy(rawPass.data() + 0x10, &propertyPtr, sizeof(propertyPtr));
        std::memcpy(rawPass.data() + 0x18, &geometryPtr, sizeof(geometryPtr));
        std::memcpy(rawPass.data() + 0x48, &technique, sizeof(technique));
        std::memcpy(rawProperty.data() + 0xA8, &skyType, sizeof(skyType));

        EngineFixture fx;
        const auto passCtx = StarRenderHook::BuildPassContext(rawPass.data(), 808, skyVtable);
        Expect(passCtx.IsSkyShaderProperty && passCtx.PropertyVtable == skyVtable,
            "BuildPassContext records matching property vtable identity");
        const auto pipelineFrame = EngineFrameReader::Read(passCtx, &fx.Renderer, &fx.Manager, &fx.Shadow);
        Expect(StarRenderHook::IsEligiblePass(passCtx) && pipelineFrame.IsValid && pipelineFrame.Sequence == 808,
            "raw pass BuildPassContext to EngineFrameReader pipeline produces valid frame");
        Expect(std::memcmp(pipelineFrame.CurrentSkyTransform.RotationRows.data(), kWorldRaw.data(), 48) == 0,
            "pipeline world transform from raw Geometry+0x70");

        technique = 4;
        std::memcpy(rawPass.data() + 0x48, &technique, sizeof(technique));
        const auto techniqueCtx = StarRenderHook::BuildPassContext(rawPass.data(), 809, skyVtable);
        Expect(!StarRenderHook::IsEligiblePass(techniqueCtx), "BuildPassContext technique != 3 ineligible");
        const auto techniqueFrame = EngineFrameReader::Read(techniqueCtx, &fx.Renderer, &fx.Manager, &fx.Shadow);
        Expect(CheckDefaultInvalidFrame(techniqueFrame, 809), "technique-ineligible context skips frame read");

        technique = 3;
        std::memcpy(rawPass.data() + 0x48, &technique, sizeof(technique));
        skyType = 6;
        std::memcpy(rawProperty.data() + 0xA8, &skyType, sizeof(skyType));
        const auto typeCtx = StarRenderHook::BuildPassContext(rawPass.data(), 810, skyVtable);
        Expect(typeCtx.SkyObjectType == 6 && typeCtx.IsSkyShaderProperty && !StarRenderHook::IsEligiblePass(typeCtx)
            && !EngineFrameReader::Read(typeCtx, &fx.Renderer, &fx.Manager, &fx.Shadow).IsValid,
            "skyObjectType != 5 on matching vtable is read but ineligible and skips frame read");

        skyType = 5;
        std::memcpy(rawProperty.data() + 0xA8, &skyType, sizeof(skyType));
        const void* wrongVptr = otherVtable;
        std::memcpy(rawProperty.data(), &wrongVptr, sizeof(wrongVptr));
        const auto wrongVtableCtx = StarRenderHook::BuildPassContext(rawPass.data(), 811, skyVtable);
        Expect(!wrongVtableCtx.IsSkyShaderProperty && wrongVtableCtx.SkyObjectType == 0
            && !StarRenderHook::IsEligiblePass(wrongVtableCtx)
            && CheckDefaultInvalidFrame(EngineFrameReader::Read(wrongVtableCtx, &fx.Renderer, &fx.Manager, &fx.Shadow), wrongVtableCtx.FrameSequence),
            "wrong property vtable leaves skyObjectType unread and reader returns default invalid frame");

        const auto nullExpectedVtableCtx = StarRenderHook::BuildPassContext(rawPass.data(), 812, nullptr);
        Expect(!nullExpectedVtableCtx.IsSkyShaderProperty && nullExpectedVtableCtx.SkyObjectType == 0
            && CheckDefaultInvalidFrame(EngineFrameReader::Read(nullExpectedVtableCtx, &fx.Renderer, &fx.Manager, &fx.Shadow), 812),
            "null expected vtable never reads +0xA8 and produces default invalid frame");

        Expect(g_comQueryCalls == 0 && g_comAddRefCalls == 0 && g_comReleaseCalls == 0 && g_comOtherCalls == 0,
            "zero COM ownership calls across all frame reader tests");
    }

    void TestAeTargetMapOffsets()
    {
        ++g_cases;
        EngineFixture fx;
        fx.Manager.renderTargetIDs[EngineFrameReader::SceneColorLogicalId] = 0xFFFFFFFFU;
        fx.Manager.renderTargetIDs[EngineFrameReader::MotionLogicalId] = 0xFFFFFFFFU;
        fx.Manager.depthStencilTargetIDs[EngineFrameReader::DepthLogicalId] = 0xFFFFFFFFU;
        auto* bytes = reinterpret_cast<std::byte*>(&fx.Manager);
        *reinterpret_cast<std::uint32_t*>(bytes + 0xDF4 + EngineFrameReader::SceneColorLogicalId * sizeof(std::uint32_t)) = 7;
        *reinterpret_cast<std::uint32_t*>(bytes + 0xDF4 + EngineFrameReader::MotionLogicalId * sizeof(std::uint32_t)) = 40;
        *reinterpret_cast<std::uint32_t*>(bytes + 0xF88 + EngineFrameReader::DepthLogicalId * sizeof(std::uint32_t)) = 5;
        const auto frame = EngineFrameReader::Read(fx.Context, &fx.Renderer, &fx.Manager, &fx.Shadow, true);
        Expect(frame.IsValid, "AE target maps at 0xDF4/0xF88 produce a valid frame");
        Expect(frame.Targets.SceneColorRtv == &fx.Views.Scene && frame.Targets.MotionRtv == &fx.Views.Motion
            && frame.Targets.DepthDsv == &fx.Views.Depth, "AE maps resolve the injected scene/motion/depth views");
    }
}

int main()
{
    TestSlotResolverBounds();
    TestFullValidRawCopyAndTargetResolution();
    TestAeTargetMapOffsets();
    TestInvalidSlotsAndNullViews();
    TestNullEnginePointersAndViewportValidation();
    TestEligibilityGuardAndNoInvalidDereference();

    std::cout << "EngineFrameReaderTests cases=" << g_cases
              << " checks=" << g_checks
              << " failures=" << g_failures
              << " com_addref_calls=" << g_comAddRefCalls
              << " com_release_calls=" << g_comReleaseCalls
              << " com_other_calls=" << (g_comQueryCalls + g_comOtherCalls) << '\n';

    if (g_failures != 0)
    {
        std::cout << "EngineFrameReaderTests FAILED\n";
        return 1;
    }

    std::cout << "PASS: EngineFrameReaderTests\n";
    return 0;
}
