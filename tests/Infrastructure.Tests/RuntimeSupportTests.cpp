#include "Infrastructure/F4SE/RuntimeSupport.h"

#include <F4SE/Versions.hpp>

#include <REX/Version.hpp>
#include <REL/Runtime.hpp>

#include <iostream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
    using StarrySkies::RendererState;
    using StarrySkies::RuntimeFamily;
    using StarrySkies::RuntimeSupport;
    using StarrySkies::RuntimeSupportResult;

    static_assert(std::is_same_v<decltype(RuntimeFamily::OG), RuntimeFamily>);
    static_assert(static_cast<int>(RuntimeFamily::OG) != static_cast<int>(RuntimeFamily::AE));
    static_assert(static_cast<int>(RuntimeFamily::OG) != static_cast<int>(RuntimeFamily::Unsupported));
    static_assert(static_cast<int>(RuntimeFamily::AE) != static_cast<int>(RuntimeFamily::Unsupported));
    static_assert(std::is_trivially_copyable_v<RuntimeSupportResult>);
    static_assert(std::is_trivially_destructible_v<RuntimeSupportResult>);
    static_assert(std::is_copy_constructible_v<RuntimeSupportResult>);
    static_assert(std::is_copy_assignable_v<RuntimeSupportResult>);
    static_assert(std::is_nothrow_copy_constructible_v<RuntimeSupportResult>);
    static_assert(std::is_nothrow_copy_assignable_v<RuntimeSupportResult>);
    static_assert(std::is_empty_v<RuntimeSupport>);
    static_assert(noexcept(RuntimeSupport::Evaluate(REX::Version{})));
    static_assert(noexcept(std::declval<const RuntimeSupportResult&>().CanInstallOgType5Hook()));
    static_assert(noexcept(std::declval<const RuntimeSupportResult&>().CanInstallPostUpscaleHook()));

    static_assert(RuntimeSupportResult{ RuntimeFamily::OG, RendererState::Initializing }.CanInstallOgType5Hook());
    static_assert(RuntimeSupportResult{ RuntimeFamily::OG, RendererState::Initializing }.CanInstallPostUpscaleHook());
    static_assert(!RuntimeSupportResult{ RuntimeFamily::AE, RendererState::Initializing }.CanInstallPostUpscaleHook());
    static_assert(!RuntimeSupportResult{ RuntimeFamily::OG, RendererState::Active }.CanInstallPostUpscaleHook());
    static_assert(!RuntimeSupportResult{ RuntimeFamily::Unsupported, RendererState::Initializing }.CanInstallPostUpscaleHook());
    static_assert(!RuntimeSupportResult{ RuntimeFamily::AE, RendererState::Initializing }.CanInstallOgType5Hook());
    static_assert(RuntimeSupportResult{ RuntimeFamily::AE, RendererState::Initializing }.CanInstallType5Hook());
    static_assert(RuntimeSupportResult{ RuntimeFamily::OG, RendererState::Initializing }.CanInstallType5Hook());
    static_assert(!RuntimeSupportResult{ RuntimeFamily::Unsupported, RendererState::Initializing }.CanInstallType5Hook());
    static_assert(!RuntimeSupportResult{ RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime }.CanInstallOgType5Hook());
    static_assert(!RuntimeSupportResult{ RuntimeFamily::OG, RendererState::Active }.CanInstallOgType5Hook());

    int g_failures = 0;
    int g_checks = 0;
    int g_casesRun = 0;

    void Expect(bool condition, std::string_view detail)
    {
        ++g_checks;
        if (!condition)
        {
            ++g_failures;
            std::cout << "FAIL: " << detail << '\n';
        }
    }

    void ExpectCase(
        REX::Version version,
        RuntimeFamily expectedFamily,
        RendererState expectedState,
        bool expectedHook,
        std::string_view label)
    {
        ++g_casesRun;
        const auto result = RuntimeSupport::Evaluate(version);
        Expect(result.Family == expectedFamily, std::string(label) + ": family");
        Expect(result.State == expectedState, std::string(label) + ": state");
        Expect(result.CanInstallOgType5Hook() == expectedHook, std::string(label) + ": CanInstallOgType5Hook");
        Expect(result.CanInstallPostUpscaleHook() == expectedHook, std::string(label) + ": CanInstallPostUpscaleHook");
    }

    void TestSupportedRuntimes()
    {
        ++g_casesRun;
        ExpectCase(REX::Version{ 1, 10, 163, 0 }, RuntimeFamily::OG, RendererState::Initializing, true, "exact OG 1.10.163.0");
        ExpectCase(F4SE::RUNTIME_1_10_163.GetVersion(), RuntimeFamily::OG, RendererState::Initializing, true, "AV RUNTIME_1_10_163");
        ExpectCase(F4SE::RUNTIME_LATEST_OG.GetVersion(), RuntimeFamily::OG, RendererState::Initializing, true, "AV RUNTIME_LATEST_OG");

        ExpectCase(REX::Version{ 1, 11, 240, 0 }, RuntimeFamily::AE, RendererState::Initializing, false, "exact AE 1.11.240.0");
        ExpectCase(REL::CreateRuntime(1, 11, 240, 0).GetVersion(), RuntimeFamily::AE, RendererState::Initializing, false, "REL::CreateRuntime AE 1.11.240");
    }

    void TestNgRejected()
    {
        ExpectCase(F4SE::RUNTIME_1_10_984.GetVersion(), RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "NG RUNTIME_1_10_984");
        ExpectCase(F4SE::RUNTIME_LATEST_NG.GetVersion(), RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "NG RUNTIME_LATEST_NG (1.10.984)");
        ExpectCase(F4SE::RUNTIME_1_10_980.GetVersion(), RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "NG RUNTIME_1_10_980");
        ExpectCase(REX::Version{ 1, 10, 985, 0 }, RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "NG 1.10.985");
        ExpectCase(REX::Version{ 1, 10, 1000, 0 }, RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "NG 1.10.1000");
        ExpectCase(REX::Version{ 1, 10, 984, 1 }, RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "NG 1.10.984.1");
    }

    void TestOtherOgAeRejected()
    {
        ExpectCase(F4SE::RUNTIME_1_10_162.GetVersion(), RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "OG 1.10.162 (one patch below)");
        ExpectCase(REX::Version{ 1, 10, 164, 0 }, RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "OG 1.10.164 (one patch above)");
        ExpectCase(F4SE::RUNTIME_1_10_138.GetVersion(), RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "OG 1.10.138");
        ExpectCase(F4SE::RUNTIME_1_10_20.GetVersion(), RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "OG 1.10.20");
        ExpectCase(REX::Version{ 1, 10, 162, 9 }, RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "OG 1.10.162.9");

        ExpectCase(REX::Version{ 1, 11, 239, 0 }, RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "AE 1.11.239 (one patch below)");
        ExpectCase(REX::Version{ 1, 11, 241, 0 }, RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "AE 1.11.241 (one patch above)");
        ExpectCase(F4SE::RUNTIME_LATEST_AE.GetVersion(), RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "AV RUNTIME_LATEST_AE (1.11.191)");
        ExpectCase(F4SE::RUNTIME_1_11_137.GetVersion(), RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "AE 1.11.137");
        ExpectCase(F4SE::RUNTIME_1_11_191.GetVersion(), RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "AE 1.11.191");
    }

    void TestBuildComponentRejected()
    {
        ExpectCase(REX::Version{ 1, 10, 163, 1 }, RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "OG 1.10.163.1 nonzero build");
        ExpectCase(REX::Version{ 1, 10, 163, 15 }, RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "OG 1.10.163.15 nonzero build");
        ExpectCase(REX::Version{ 1, 11, 240, 1 }, RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "AE 1.11.240.1 nonzero build");
        ExpectCase(REX::Version{ 1, 11, 240, 65535 }, RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "AE 1.11.240.65535 nonzero build");
    }

    void TestVrRejected()
    {
        ExpectCase(F4SE::RUNTIME_VR_1_2_72.GetVersion(), RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "VR RUNTIME_VR_1_2_72");
        ExpectCase(F4SE::RUNTIME_LATEST_VR.GetVersion(), RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "VR RUNTIME_LATEST_VR");
        ExpectCase(REL::CreateVRRuntime(1, 2, 36, 0).GetVersion(), RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "VR 1.2.36");
        ExpectCase(REL::CreateVRRuntime(1, 2, 99, 4).GetVersion(), RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "VR 1.2.99.4");
    }

    void TestInvalidAndDefaultRejected()
    {
        ExpectCase(REX::Version{}, RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "default REX::Version");
        ExpectCase(REX::Version::MIN, RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "REX::Version::MIN");
        ExpectCase(REX::Version::MAX, RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "REX::Version::MAX");
        ExpectCase(REL::Runtime::INVALID.GetVersion(), RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "REL::Runtime::INVALID version");
        ExpectCase(REX::Version{ 0, 10, 163, 0 }, RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "major 0 version 0.10.163");
        ExpectCase(REX::Version{ 2, 10, 163, 0 }, RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "major 2 version 2.10.163");
        ExpectCase(REX::Version{ 1, 10, 0, 0 }, RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "patch 0 version 1.10.0");
        ExpectCase(REX::Version{ 0, 11, 240, 0 }, RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime, false, "major 0 version 0.11.240");
    }

    void TestDeterminismAndValueSemantics()
    {
        ++g_casesRun;
        const std::vector<REX::Version> inputs{
            REX::Version{ 1, 10, 163, 0 },
            REX::Version{ 1, 11, 240, 0 },
            F4SE::RUNTIME_1_10_984.GetVersion(),
            F4SE::RUNTIME_VR_1_2_72.GetVersion(),
            REX::Version{},
            REX::Version::MAX
        };

        for (const auto& version : inputs)
        {
            const auto first = RuntimeSupport::Evaluate(version);
            for (int i = 0; i < 16; ++i)
            {
                const auto again = RuntimeSupport::Evaluate(version);
                Expect(again == first, "repeated Evaluate returns equal result");
            }

            RuntimeSupportResult copied(first);
            Expect(copied == first, "copy-constructed result equals original");
            Expect(!(copied != first), "copy-constructed result != check");

            RuntimeSupportResult assigned{};
            assigned = first;
            Expect(assigned == first, "copy-assigned result equals original");

            const auto reEvaluated = RuntimeSupport::Evaluate(version);
            assigned = reEvaluated;
            Expect(assigned == first, "re-assigned result equals original");
        }

        const RuntimeSupportResult defaultResult{};
        Expect(defaultResult.Family == RuntimeFamily::Unsupported, "default result family Unsupported");
        Expect(defaultResult.State == RendererState::UnsupportedRuntime, "default result state UnsupportedRuntime");
        Expect(!defaultResult.CanInstallOgType5Hook(), "default result hook false");

        const RuntimeSupportResult ogResult{ RuntimeFamily::OG, RendererState::Initializing };
        const RuntimeSupportResult aeResult{ RuntimeFamily::AE, RendererState::Initializing };
        const RuntimeSupportResult unsupportedResult{ RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime };
        Expect(ogResult != aeResult, "OG and AE results compare unequal");
        Expect(aeResult != unsupportedResult, "AE and Unsupported results compare unequal");
        Expect(ogResult != unsupportedResult, "OG and Unsupported results compare unequal");

        RuntimeSupportResult mutated = ogResult;
        mutated.State = RendererState::VanillaFallback;
        Expect(mutated != ogResult, "state difference breaks equality");
        Expect(!mutated.CanInstallOgType5Hook(), "OG VanillaFallback state rejects hook");
        mutated.Family = RuntimeFamily::AE;
        mutated.State = RendererState::Initializing;
        Expect(!mutated.CanInstallOgType5Hook(), "AE Initializing rejects hook");
        mutated.State = RendererState::Active;
        Expect(!mutated.CanInstallOgType5Hook(), "AE Active rejects hook");
        mutated.Family = RuntimeFamily::Unsupported;
        mutated.State = RendererState::UnsupportedRuntime;
        Expect(!mutated.CanInstallOgType5Hook(), "Unsupported rejects hook");

        Expect(
            RendererState::UnsupportedRuntime == unsupportedResult.State
                && RuntimeSupportResult{ RuntimeFamily::OG, RendererState::UnsupportedRuntime }.CanInstallOgType5Hook() == false,
            "OG family with non-initializing state rejects hook");
    }
}

int main()
{
    TestSupportedRuntimes();
    TestNgRejected();
    TestOtherOgAeRejected();
    TestBuildComponentRejected();
    TestVrRejected();
    TestInvalidAndDefaultRejected();
    TestDeterminismAndValueSemantics();

    std::cout << "RuntimeSupportTests cases=" << g_casesRun
              << " checks=" << g_checks
              << " failures=" << g_failures << '\n';

    if (g_failures != 0)
    {
        std::cout << "RuntimeSupportTests FAILED\n";
        return 1;
    }

    std::cout << "PASS: RuntimeSupportTests\n";
    return 0;
}
