#include "Infrastructure/F4SE/EngineFrameReader.h"
#include "Infrastructure/F4SE/StarRenderHook.h"

#include "Infrastructure/F4SE/RuntimeSupport.h"

#include <F4SE/Versions.hpp>

#include <Windows.h>

#include <REX/Version.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <type_traits>
#include <utility>

namespace
{
    using namespace StarrySkies;

    static_assert(StarRenderHook::OgHookRva == 0x287ede0);
    static_assert(StarRenderHook::OgContinuationRva == 0x287edef);
    static_assert(StarRenderHook::EntryPatchSize == 15);
    static_assert(StarRenderHook::AbsoluteJumpSize == 14);
    static_assert(StarRenderHook::TrampolineSize == 29);
    static_assert(std::is_trivially_copyable_v<StarRenderPassContext>);
    static_assert(std::is_trivially_destructible_v<StarRenderPassContext>);
    static_assert(noexcept(StarRenderHook::IsEligiblePass(std::declval<const StarRenderPassContext&>())));
    static_assert(noexcept(StarRenderHook::BuildPassContext(nullptr, 0)));

    int g_checks = 0;
    int g_failures = 0;
    int g_cases = 0;

    void Expect(bool condition, const char* detail)
    {
        ++g_checks;
        if (!condition)
        {
            ++g_failures;
            std::cout << "FAIL: " << detail << '\n';
        }
    }

    const void* TestSkyVtable() noexcept
    {
        return reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x7FF71BC991E8ULL));
    }

    const void* TestOtherVtable() noexcept
    {
        return reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x7FF71BC99000ULL));
    }

    struct PassBuffers
    {
        alignas(16) std::array<std::byte, 0x100> Pass{};
        alignas(16) std::array<std::byte, 32> Shader{};
        alignas(16) std::array<std::byte, 0xC0> Property{};
        alignas(16) std::array<std::byte, 0x120> Geometry{};

        void SetPointer(std::size_t offset, const void* value)
        {
            std::memcpy(Pass.data() + offset, &value, sizeof(value));
        }

        void SetTechnique(std::uint32_t value)
        {
            std::memcpy(Pass.data() + StarRenderHook::PassTechniqueOffset, &value, sizeof(value));
        }

        void SetVptr(const void* value)
        {
            std::memcpy(Property.data() + StarRenderHook::PropertyVptrOffset, &value, sizeof(value));
        }

        void SetSkyType(std::uint32_t value)
        {
            std::memcpy(Property.data() + StarRenderHook::PropertySkyObjectTypeOffset, &value, sizeof(value));
        }

        void Configure(
            bool withShader,
            bool withProperty,
            bool withGeometry,
            std::uint32_t technique,
            std::uint32_t skyType,
            const void* propertyVptr = TestSkyVtable())
        {
            SetPointer(StarRenderHook::PassShaderOffset, withShader ? Shader.data() : nullptr);
            SetPointer(StarRenderHook::PassPropertyOffset, withProperty ? Property.data() : nullptr);
            SetPointer(StarRenderHook::PassGeometryOffset, withGeometry ? Geometry.data() : nullptr);
            SetTechnique(technique);
            SetSkyType(skyType);
            SetVptr(propertyVptr);
        }

        void ConfigureEligible(const void* propertyVptr = TestSkyVtable())
        {
            Configure(true, true, true, StarRenderHook::SkyTechnique, StarRenderHook::SkyObjectTypeValue, propertyVptr);
        }
    };

    struct MockPlatform;
    extern MockPlatform g_mock;

    struct MockPlatform
    {
        std::uintptr_t ModuleBase = 0x7FF612340000ULL;
        bool ReturnZeroModuleBase = false;
        bool FailRead = false;
        bool FailAllocate = false;
        bool FailWriteTrampoline = false;
        bool FailFirstEntryWrite = false;
        bool FailAllEntryWrites = false;
        int FailEntryWriteCallNumber = -1;
        bool FailFirstEntryFlush = false;
        int FailEntryFlushCallNumber = -1;
        bool FailFlushTrampoline = false;
        int FailProtectCallNumber = -1;
        int FailProtectFromCallNumber = -1;
        bool FailFreeOnce = false;

        std::array<std::uint8_t, 15> ReadSourceBytes = StarRenderHook::ExpectedEntryBytes();
        std::array<std::uint8_t, 15> LiveEntryBytes = StarRenderHook::ExpectedEntryBytes();
        std::array<std::uint8_t, 29> LastTrampolineBytes{};

        std::uint32_t FakeCurrentProtect = 0x20;
        std::uintptr_t LastReadSource = 0;
        void* LastAllocated = nullptr;
        void* LastFreed = nullptr;

        std::size_t ModuleBaseCalls = 0;
        std::size_t ReadCalls = 0;
        std::size_t AllocCalls = 0;
        std::size_t WriteCalls = 0;
        std::size_t TrampolineWriteCalls = 0;
        std::size_t EntryWriteCalls = 0;
        std::size_t ProtectCalls = 0;
        std::size_t FlushCalls = 0;
        std::size_t TrampolineFlushCalls = 0;
        std::size_t EntryFlushCalls = 0;
        std::size_t FreeCalls = 0;

        bool OriginalReadyAtEntryPatch = false;
        bool TrampolineFlushedBeforeEntryPatch = false;
        bool ProtectRestoredBeforePatchFlush = false;
        bool AllFreesSawOriginalEntryAndProtect = true;

        void ResetScenario(std::uintptr_t base = 0x7FF612340000ULL)
        {
            const bool cleanBefore = StarRenderHook::Shutdown().Succeeded();
            Expect(cleanBefore, "pre-scenario shutdown clean");

            ModuleBase = base;
            ReturnZeroModuleBase = false;
            FailRead = false;
            FailAllocate = false;
            FailWriteTrampoline = false;
            ClearFailureSwitches();
            ReadSourceBytes = StarRenderHook::ExpectedEntryBytes();
            LiveEntryBytes = ReadSourceBytes;
            LastTrampolineBytes = {};
            FakeCurrentProtect = 0x20;
            LastReadSource = 0;
            LastAllocated = nullptr;
            LastFreed = nullptr;
            ResetCounters();
        }

        void ClearFailureSwitches()
        {
            ReturnZeroModuleBase = false;
            FailRead = false;
            FailAllocate = false;
            FailWriteTrampoline = false;
            FailFirstEntryWrite = false;
            FailAllEntryWrites = false;
            FailEntryWriteCallNumber = -1;
            FailFirstEntryFlush = false;
            FailEntryFlushCallNumber = -1;
            FailFlushTrampoline = false;
            FailProtectCallNumber = -1;
            FailProtectFromCallNumber = -1;
            FailFreeOnce = false;
        }

        void ResetCounters()
        {
            ModuleBaseCalls = 0;
            ReadCalls = 0;
            AllocCalls = 0;
            WriteCalls = 0;
            TrampolineWriteCalls = 0;
            EntryWriteCalls = 0;
            ProtectCalls = 0;
            FlushCalls = 0;
            TrampolineFlushCalls = 0;
            EntryFlushCalls = 0;
            FreeCalls = 0;
            OriginalReadyAtEntryPatch = false;
            TrampolineFlushedBeforeEntryPatch = false;
            ProtectRestoredBeforePatchFlush = false;
            AllFreesSawOriginalEntryAndProtect = true;
        }

        [[nodiscard]] std::uintptr_t EntryAddressValue() const noexcept
        {
            return ModuleBase + StarRenderHook::OgHookRva;
        }

        [[nodiscard]] StarHookMemoryOps MakeOps() const noexcept
        {
            StarHookMemoryOps ops = StarHookMemoryOps::Default();
            ops.AllocateExecutable = &MockAllocate;
            ops.FreeMemory = &MockFree;
            ops.ProtectMemory = &MockProtect;
            ops.FlushInstructionCache = &MockFlush;
            ops.ReadMemory = &MockRead;
            ops.WriteMemory = &MockWrite;
            ops.GetModuleBase = &MockModuleBase;
            return ops;
        }

        static std::uintptr_t MockModuleBase()
        {
            ++g_mock.ModuleBaseCalls;
            return g_mock.ReturnZeroModuleBase ? 0 : g_mock.ModuleBase;
        }

        static bool MockRead(const void* source, void* destination, std::size_t size)
        {
            ++g_mock.ReadCalls;
            g_mock.LastReadSource = reinterpret_cast<std::uintptr_t>(source);
            if (g_mock.FailRead || size != 15)
            {
                return false;
            }
            std::memcpy(destination, g_mock.ReadSourceBytes.data(), size);
            return true;
        }

        static void* MockAllocate(std::size_t size)
        {
            ++g_mock.AllocCalls;
            if (g_mock.FailAllocate || size != StarRenderHook::TrampolineSize)
            {
                return nullptr;
            }
            void* const allocated = StarHookMemoryOps::Default().AllocateExecutable(size);
            g_mock.LastAllocated = allocated;
            return allocated;
        }

        static bool MockFree(void* address)
        {
            ++g_mock.FreeCalls;
            g_mock.LastFreed = address;
            const bool originalBytes = g_mock.LiveEntryBytes == StarRenderHook::ExpectedEntryBytes();
            const bool originalProtect = g_mock.FakeCurrentProtect == 0x20;
            if (!originalBytes || !originalProtect)
            {
                g_mock.AllFreesSawOriginalEntryAndProtect = false;
            }
            if (g_mock.FailFreeOnce)
            {
                g_mock.FailFreeOnce = false;
                return false;
            }
            return StarHookMemoryOps::Default().FreeMemory(address);
        }

        static bool MockWrite(void* destination, const void* source, std::size_t size)
        {
            ++g_mock.WriteCalls;
            const auto dstValue = reinterpret_cast<std::uintptr_t>(destination);
            if (dstValue == g_mock.EntryAddressValue())
            {
                ++g_mock.EntryWriteCalls;
                if (size != StarRenderHook::EntryPatchSize || g_mock.FailAllEntryWrites
                    || (g_mock.FailFirstEntryWrite && g_mock.EntryWriteCalls == 1)
                    || (g_mock.FailEntryWriteCallNumber >= 0
                        && static_cast<int>(g_mock.EntryWriteCalls) == g_mock.FailEntryWriteCallNumber))
                {
                    return false;
                }
                const auto* srcBytes = static_cast<const std::uint8_t*>(source);
                if (size == StarRenderHook::EntryPatchSize && srcBytes[0] == 0xFF && srcBytes[1] == 0x25)
                {
                    const auto state = StarRenderHook::GetStateSnapshot();
                    g_mock.OriginalReadyAtEntryPatch = state.Original != nullptr
                        && state.Trampoline != nullptr
                        && state.Original == reinterpret_cast<OriginalDispatchFunction>(state.Trampoline)
                        && state.TrampolineSize == StarRenderHook::TrampolineSize;
                    g_mock.TrampolineFlushedBeforeEntryPatch = g_mock.TrampolineFlushCalls >= 1;
                    if (g_mock.ProtectCalls >= 2 && g_mock.FakeCurrentProtect != g_mock.EntryProtectionBeforePatch())
                    {
                        g_mock.ProtectRestoredBeforePatchFlush = true;
                    }
                }
                std::memcpy(g_mock.LiveEntryBytes.data(), source, size);
                return true;
            }

            ++g_mock.TrampolineWriteCalls;
            if (g_mock.FailWriteTrampoline || size != StarRenderHook::TrampolineSize)
            {
                return false;
            }
            std::memcpy(g_mock.LastTrampolineBytes.data(), source, size);
            std::memcpy(destination, source, size);
            return true;
        }

        std::uint32_t EntryProtectionBeforePatch() const noexcept
        {
            return 0x20;
        }

        static bool MockProtect(
            void* address,
            std::size_t size,
            std::uint32_t newProtect,
            std::uint32_t& oldProtect)
        {
            ++g_mock.ProtectCalls;
            if (reinterpret_cast<std::uintptr_t>(address) != g_mock.EntryAddressValue()
                || size != StarRenderHook::EntryPatchSize)
            {
                return false;
            }
            if (g_mock.ProtectCalls == static_cast<std::size_t>(g_mock.FailProtectCallNumber)
                || (g_mock.FailProtectFromCallNumber >= 0
                    && g_mock.ProtectCalls >= static_cast<std::size_t>(g_mock.FailProtectFromCallNumber)))
            {
                return false;
            }
            oldProtect = g_mock.FakeCurrentProtect;
            g_mock.FakeCurrentProtect = newProtect;
            return true;
        }

        static bool MockFlush(const void* address, std::size_t size)
        {
            ++g_mock.FlushCalls;
            if (reinterpret_cast<std::uintptr_t>(address) == g_mock.EntryAddressValue())
            {
                ++g_mock.EntryFlushCalls;
                if (g_mock.FailFirstEntryFlush)
                {
                    g_mock.FailFirstEntryFlush = false;
                    return false;
                }
                if (g_mock.FailEntryFlushCallNumber >= 0
                    && static_cast<int>(g_mock.EntryFlushCalls) == g_mock.FailEntryFlushCallNumber)
                {
                    return false;
                }
                return size == StarRenderHook::EntryPatchSize;
            }
            ++g_mock.TrampolineFlushCalls;
            return !g_mock.FailFlushTrampoline && size == StarRenderHook::TrampolineSize;
        }

        bool NoOpsInvoked() const noexcept
        {
            return ModuleBaseCalls == 0 && ReadCalls == 0 && AllocCalls == 0 && WriteCalls == 0
                && ProtectCalls == 0 && FlushCalls == 0 && FreeCalls == 0;
        }
    };

    MockPlatform g_mock{};

    struct OriginalCallTracker
    {
        std::size_t Calls = 0;
        void* LastArg = nullptr;
        bool CallCountsMatchSoFar = true;

        void Reset()
        {
            Calls = 0;
            LastArg = nullptr;
            CallCountsMatchSoFar = true;
        }
    };

    OriginalCallTracker g_original{};

    void __fastcall OriginalTestDouble(void* pass)
    {
        ++g_original.Calls;
        g_original.LastArg = pass;
    }

    int g_diagCalls = 0;
    HookDiagnosticEvent g_diagFirstEvent = HookDiagnosticEvent::FirstInvocation;
    std::uint64_t g_diagFirstSequence = 0;
    HookDiagnosticEvent g_diagSecondEvent = HookDiagnosticEvent::FirstInvocation;
    std::uint64_t g_diagSecondSequence = 0;

    void DiagSinkSpy(HookDiagnosticEvent event, std::uint64_t sequence)
    {
        ++g_diagCalls;
        if (g_diagCalls == 1)
        {
            g_diagFirstEvent = event;
            g_diagFirstSequence = sequence;
        }
        else if (g_diagCalls == 2)
        {
            g_diagSecondEvent = event;
            g_diagSecondSequence = sequence;
        }
    }

    std::size_t g_frameSinkCalls = 0;
    std::size_t g_frameReaderCalls = 0;
    StarRenderPassContext g_lastFrameContext{};
    EngineFrame g_lastFrame{};

    void FrameSinkSpy(const StarRenderPassContext& context, const EngineFrame& frame)
    {
        ++g_frameSinkCalls;
        g_lastFrameContext = context;
        g_lastFrame = frame;
    }

    EngineFrame FakeFrameReader(const StarRenderPassContext& context)
    {
        ++g_frameReaderCalls;
        EngineFrame frame{};
        frame.Sequence = context.FrameSequence;
        frame.HasTransforms = true;
        return frame;
    }

    std::uintptr_t DecodeJumpTarget(const std::uint8_t* bytes)
    {
        std::uintptr_t target = 0;
        std::memcpy(&target, bytes + 6, sizeof(target));
        return target;
    }

    void TestEntryBytesAndPatchBuilders()
    {
        ++g_cases;
        const auto expected = StarRenderHook::ExpectedEntryBytes();
        const std::array<std::uint8_t, 15> literalExpected{
            0x40, 0x53, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x58,
            0x48, 0x8B, 0x59, 0x18, 0x4C, 0x8B, 0xF1
        };
        Expect(expected == literalExpected, "expected 15 entry bytes match evidence literal");

        alignas(16) std::array<std::uint8_t, 16> buffer{};
        std::memcpy(buffer.data(), expected.data(), 15);
        Expect(StarRenderHook::HasExpectedEntryBytes(buffer.data()), "HasExpectedEntryBytes accepts exact 15");
        Expect(!StarRenderHook::HasExpectedEntryBytes(nullptr), "HasExpectedEntryBytes rejects null");
        for (std::size_t i = 0; i < 15; ++i)
        {
            buffer = {};
            std::memcpy(buffer.data(), expected.data(), 15);
            buffer[i] ^= 0x01;
            Expect(!StarRenderHook::HasExpectedEntryBytes(buffer.data()), "HasExpectedEntryBytes rejects each flipped byte");
        }

        constexpr std::uintptr_t detourTarget = 0x7FF71ABC1234ULL;
        const auto patch = StarRenderHook::BuildEntryPatch(detourTarget);
        const std::array<std::uint8_t, 6> jumpPrefix{ 0xFF, 0x25, 0x00, 0x00, 0x00, 0x00 };
        Expect(std::memcmp(patch.data(), jumpPrefix.data(), 6) == 0, "entry patch starts FF 25 00 00 00 00");
        Expect(patch[14] == 0x90, "entry patch byte 14 is NOP");
        Expect(DecodeJumpTarget(patch.data()) == detourTarget, "entry patch absolute jump target encoded little-endian");

        constexpr std::uintptr_t continuation = 0x140000000ULL + StarRenderHook::OgContinuationRva;
        const auto trampoline = StarRenderHook::BuildTrampoline(expected, continuation);
        Expect(std::memcmp(trampoline.data(), expected.data(), 15) == 0, "trampoline first 15 bytes are original");
        Expect(std::memcmp(trampoline.data() + 15, jumpPrefix.data(), 6) == 0, "trampoline jump prefix at byte 15");
        Expect(DecodeJumpTarget(trampoline.data() + 15) == continuation, "trampoline continuation target base+0x287edef");
        Expect(trampoline.size() == 29, "trampoline total size 29");

        Expect(StarRenderHook::ExpectedEntryBytes()[0] == 0x40, "constexpr ExpectedEntryBytes usable");
        constexpr auto constexprPatch = StarRenderHook::BuildEntryPatch(0x1122334455667788ULL);
        static_assert(constexprPatch[0] == 0xFF && constexprPatch[14] == 0x90);
    }

    void TestPermissionGateBeforeAnyOperation()
    {
        ++g_cases;
        const std::array<RuntimeSupportResult, 6> denied{
            RuntimeSupport::Evaluate(REX::Version{ 1, 11, 240, 0 }),
            RuntimeSupport::Evaluate(F4SE::RUNTIME_1_10_984.GetVersion()),
            RuntimeSupport::Evaluate(REX::Version{}),
            RuntimeSupportResult{ RuntimeFamily::OG, RendererState::Active },
            RuntimeSupportResult{ RuntimeFamily::OG, RendererState::VanillaFallback },
            RuntimeSupportResult{ RuntimeFamily::Unsupported, RendererState::Initializing }
        };

        for (const auto& support : denied)
        {
            g_mock.ResetScenario();
            const auto result = StarRenderHook::Install(support, g_mock.MakeOps());
            Expect(!result.Succeeded(), "denied install fails");
            Expect(result.Status == StarHookStatus::PermissionDenied, "denied status PermissionDenied");
            Expect(g_mock.NoOpsInvoked(), "denied install invokes zero ops/module base/address resolution");
            Expect(g_mock.LiveEntryBytes == StarRenderHook::ExpectedEntryBytes(), "denied install leaves bytes unchanged");
            Expect(!StarRenderHook::IsInstalled(), "denied install not Installed");

            const auto defaultResult = StarRenderHook::Install(support);
            Expect(defaultResult.Status == StarHookStatus::PermissionDenied, "default overload also gates PermissionDenied");
        }

        const auto ogSupport = RuntimeSupport::Evaluate(REX::Version{ 1, 10, 163, 0 });
        Expect(ogSupport.CanInstallOgType5Hook(), "exact OG 1.10.163 gate true");

        g_mock.ResetScenario();
        auto badOps = g_mock.MakeOps();
        badOps.ProtectMemory = nullptr;
        const auto badOpsResult = StarRenderHook::Install(ogSupport, badOps);
        Expect(badOpsResult.Status == StarHookStatus::InvalidOperations, "incomplete ops rejected");
        Expect(g_mock.NoOpsInvoked(), "incomplete ops rejected before any op or module base lookup");
    }

    void TestSuccessfulInstallPatchTrampolineAndShutdown()
    {
        ++g_cases;
        g_mock.ResetScenario();
        const auto ogSupport = RuntimeSupport::Evaluate(REX::Version{ 1, 10, 163, 0 });
        const auto ops = g_mock.MakeOps();

        const auto result = StarRenderHook::Install(ogSupport, ops);
        Expect(result.Status == StarHookStatus::Success, "exact OG install succeeds");
        Expect(StarRenderHook::IsInstalled(), "IsInstalled true after install");
        Expect(g_mock.ModuleBaseCalls == 1, "module base queried once after gate");
        Expect(g_mock.ReadCalls == 1, "entry bytes read once");
        Expect(g_mock.LastReadSource == g_mock.EntryAddressValue(), "entry read at base + RVA 0x287ede0");
        Expect(g_mock.AllocCalls == 1 && g_mock.TrampolineWriteCalls == 1, "one trampoline allocation and write");
        Expect(g_mock.LastAllocated != nullptr, "trampoline memory allocated");

        const auto expectedTrampoline = StarRenderHook::BuildTrampoline(
            StarRenderHook::ExpectedEntryBytes(),
            g_mock.ModuleBase + StarRenderHook::OgContinuationRva);
        Expect(g_mock.LastTrampolineBytes == expectedTrampoline, "written trampoline exact 29 bytes");
        Expect(g_mock.TrampolineFlushCalls >= 1, "trampoline instruction cache flushed");

        const auto state = StarRenderHook::GetStateSnapshot();
        Expect(state.Trampoline == g_mock.LastAllocated && state.TrampolineSize == 29, "state tracks trampoline");
        Expect(state.Original == reinterpret_cast<OriginalDispatchFunction>(state.Trampoline), "original pointer points at trampoline");
        Expect(state.EntryAddress == reinterpret_cast<std::uint8_t*>(g_mock.EntryAddressValue()), "state entry address");
        Expect(state.EntryOriginalProtection == 0x20, "original page protection saved");
        Expect(StarRenderHook::OgSkyPropertyVtableRva == 0x30991e8, "OG sky property vtable RVA exact 0x30991e8");
        Expect(state.ExpectedPropertyVtable == reinterpret_cast<const void*>(g_mock.ModuleBase + StarRenderHook::OgSkyPropertyVtableRva),
            "Install stores expected property vtable at base + 0x30991e8 before enabling");
        Expect(g_mock.OriginalReadyAtEntryPatch, "original pointer and trampoline ready before entry patch write");
        Expect(g_mock.TrampolineFlushedBeforeEntryPatch, "trampoline cache flushed before entry patch write");
        Expect(g_mock.ProtectCalls == 2, "entry protect RWX then original protection restore");
        Expect(g_mock.FakeCurrentProtect == 0x20, "entry protection restored after install");
        Expect(g_mock.LiveEntryBytes[0] == 0xFF && g_mock.LiveEntryBytes[1] == 0x25 && g_mock.LiveEntryBytes[14] == 0x90,
            "live entry has 14-byte jump plus NOP");
        Expect(DecodeJumpTarget(g_mock.LiveEntryBytes.data()) != 0, "live entry jump target non-null detour address");
        Expect(g_mock.FreeCalls == 0, "no free on successful install");
        Expect(g_mock.LiveEntryBytes != StarRenderHook::ExpectedEntryBytes(), "live entry differs from original after patch");

        const auto secondInstall = StarRenderHook::Install(ogSupport, ops);
        Expect(secondInstall.Status == StarHookStatus::AlreadyInstalled, "second install rejected AlreadyInstalled");
        Expect(g_mock.AllocCalls == 1, "second install allocates nothing");

        const auto snapshotBeforePass = StarRenderHook::GetStateSnapshot();
        g_original.Reset();
        PassBuffers eligible;
        eligible.ConfigureEligible(state.ExpectedPropertyVtable);
        StarRenderHook::ProcessPass(eligible.Pass.data(), OriginalTestDouble);
        Expect(g_original.Calls == 1 && g_original.LastArg == eligible.Pass.data(),
            "ProcessPass invokes original once on installed state");
        Expect(StarRenderHook::GetStateSnapshot().Original == snapshotBeforePass.Original,
            "ProcessPass does not mutate Original");

        const std::size_t freeBefore = g_mock.FreeCalls;
        const std::size_t writeBefore = g_mock.WriteCalls;
        const auto shutdownResult = StarRenderHook::Shutdown();
        Expect(shutdownResult.Status == StarHookStatus::Success, "Shutdown succeeds");
        Expect(g_mock.FreeCalls - freeBefore == 1, "Shutdown frees trampoline once");
        Expect(g_mock.LastFreed == g_mock.LastAllocated, "Shutdown frees exact trampoline allocation");
        Expect(g_mock.WriteCalls > writeBefore, "Shutdown writes restore bytes");
        Expect(g_mock.LiveEntryBytes == StarRenderHook::ExpectedEntryBytes(), "Shutdown restores exact 15 original bytes");
        Expect(g_mock.FakeCurrentProtect == 0x20, "Shutdown restores original protection");
        Expect(g_mock.AllFreesSawOriginalEntryAndProtect, "original bytes/protection restored before FreeMemory");
        Expect(!StarRenderHook::IsInstalled(), "Installed false after Shutdown");
        const auto afterShutdown = StarRenderHook::GetStateSnapshot();
        Expect(afterShutdown.Original == nullptr && afterShutdown.Trampoline == nullptr
            && afterShutdown.TrampolineSize == 0 && afterShutdown.EntryAddress == nullptr,
            "Shutdown clears original pointer, trampoline pointer, and sizes");

        g_mock.ResetCounters();
        const auto secondShutdown = StarRenderHook::Shutdown();
        Expect(secondShutdown.Status == StarHookStatus::Success, "repeated Shutdown is idempotent success");
        Expect(g_mock.NoOpsInvoked(), "repeated Shutdown performs no writes/frees/protects");
    }

    void TestInstallEntryRejectionAndFailureMatrix()
    {
        const auto ogSupport = RuntimeSupport::Evaluate(REX::Version{ 1, 10, 163, 0 });

        ++g_cases;
        for (std::size_t i = 0; i < 15; ++i)
        {
            g_mock.ResetScenario();
            g_mock.ReadSourceBytes[i] ^= 0xFF;
            const auto result = StarRenderHook::Install(ogSupport, g_mock.MakeOps());
            Expect(result.Status == StarHookStatus::EntryMismatch, "entry byte mismatch returns EntryMismatch");
            Expect(g_mock.AllocCalls == 0 && g_mock.WriteCalls == 0 && g_mock.ProtectCalls == 0
                && g_mock.FlushCalls == 0 && g_mock.FreeCalls == 0,
                "entry mismatch causes zero allocation/write/protect/flush");
            Expect(g_mock.LiveEntryBytes == StarRenderHook::ExpectedEntryBytes(), "mismatch leaves live bytes untouched");
        }

        ++g_cases;
        g_mock.ResetScenario();
        g_mock.ReturnZeroModuleBase = true;
        auto r = StarRenderHook::Install(ogSupport, g_mock.MakeOps());
        Expect(r.Status == StarHookStatus::ModuleBaseUnavailable, "null module base rejected");
        Expect(g_mock.ReadCalls == 0 && g_mock.AllocCalls == 0 && g_mock.WriteCalls == 0
            && g_mock.ProtectCalls == 0 && g_mock.FreeCalls == 0,
            "null module base stops before entry read/alloc/write");

        ++g_cases;
        g_mock.ResetScenario();
        g_mock.FailRead = true;
        r = StarRenderHook::Install(ogSupport, g_mock.MakeOps());
        Expect(r.Status == StarHookStatus::EntryReadFailed, "read failure status");
        Expect(g_mock.AllocCalls == 0 && g_mock.ProtectCalls == 0 && g_mock.FreeCalls == 0
            && g_mock.LiveEntryBytes == StarRenderHook::ExpectedEntryBytes(),
            "read failure no alloc/protect/free and entry unchanged");

        ++g_cases;
        g_mock.ResetScenario();
        g_mock.FailAllocate = true;
        r = StarRenderHook::Install(ogSupport, g_mock.MakeOps());
        Expect(r.Status == StarHookStatus::TrampolineAllocationFailed, "allocation failure status");
        Expect(g_mock.WriteCalls == 0 && g_mock.ProtectCalls == 0 && g_mock.FreeCalls == 0
            && g_mock.LiveEntryBytes == StarRenderHook::ExpectedEntryBytes(),
            "allocation failure no writes/protects and entry unchanged");

        ++g_cases;
        g_mock.ResetScenario();
        g_mock.FailWriteTrampoline = true;
        r = StarRenderHook::Install(ogSupport, g_mock.MakeOps());
        Expect(r.Status == StarHookStatus::TrampolineWriteFailed, "trampoline write failure status");
        Expect(g_mock.FreeCalls == 1 && g_mock.LastFreed == g_mock.LastAllocated, "trampoline freed on write failure");
        Expect(g_mock.ProtectCalls == 0 && g_mock.EntryWriteCalls == 0, "no entry protect/write on trampoline write failure");
        Expect(g_mock.LiveEntryBytes == StarRenderHook::ExpectedEntryBytes(), "entry unchanged on trampoline write failure");
        Expect(StarRenderHook::GetStateSnapshot().Original == nullptr
            && StarRenderHook::GetStateSnapshot().Trampoline == nullptr,
            "original/trampoline pointers cleared on trampoline write failure");

        ++g_cases;
        g_mock.ResetScenario();
        g_mock.FailFlushTrampoline = true;
        r = StarRenderHook::Install(ogSupport, g_mock.MakeOps());
        Expect(r.Status == StarHookStatus::TrampolineFlushFailed, "trampoline flush failure status");
        Expect(g_mock.FreeCalls == 1 && g_mock.ProtectCalls == 0 && g_mock.EntryWriteCalls == 0,
            "trampoline freed and no entry touch on trampoline flush failure");
        Expect(g_mock.LiveEntryBytes == StarRenderHook::ExpectedEntryBytes(), "entry unchanged on trampoline flush failure");

        ++g_cases;
        g_mock.ResetScenario();
        g_mock.FailProtectCallNumber = 1;
        r = StarRenderHook::Install(ogSupport, g_mock.MakeOps());
        Expect(r.Status == StarHookStatus::EntryProtectFailed, "entry protect failure status");
        Expect(g_mock.FreeCalls == 1 && g_mock.TrampolineWriteCalls == 1 && g_mock.EntryWriteCalls == 0,
            "trampoline freed, entry never written on entry protect failure");
        Expect(g_mock.LiveEntryBytes == StarRenderHook::ExpectedEntryBytes() && g_mock.FakeCurrentProtect == 0x20,
            "entry bytes and protection unchanged on entry protect failure");
        Expect(StarRenderHook::GetStateSnapshot().Original == nullptr, "original pointer cleared on entry protect failure");

        ++g_cases;
        g_mock.ResetScenario();
        g_mock.FailFirstEntryWrite = true;
        r = StarRenderHook::Install(ogSupport, g_mock.MakeOps());
        Expect(r.Status == StarHookStatus::EntryWriteFailed, "entry write failure rolls back cleanly");
        Expect(g_mock.LiveEntryBytes == StarRenderHook::ExpectedEntryBytes(), "entry write failure restores original bytes");
        Expect(g_mock.FakeCurrentProtect == 0x20 && g_mock.ProtectCalls == 2, "entry write failure restores protection");
        Expect(g_mock.EntryFlushCalls >= 1, "entry write failure flushes after restore");
        Expect(g_mock.FreeCalls == 1 && g_mock.AllFreesSawOriginalEntryAndProtect, "entry write failure frees trampoline after restore");
        Expect(!StarRenderHook::IsInstalled() && StarRenderHook::GetStateSnapshot().Original == nullptr
            && StarRenderHook::GetStateSnapshot().Trampoline == nullptr,
            "entry write failure clears hook state");

        ++g_cases;
        g_mock.ResetScenario();
        g_mock.FailFirstEntryFlush = true;
        r = StarRenderHook::Install(ogSupport, g_mock.MakeOps());
        Expect(r.Status == StarHookStatus::EntryFlushFailed, "entry flush failure rolls back cleanly");
        Expect(g_mock.LiveEntryBytes == StarRenderHook::ExpectedEntryBytes(), "entry flush failure restores original bytes");
        Expect(g_mock.EntryFlushCalls == 2, "entry flush failure attempts flush then rollback flush");
        Expect(g_mock.FakeCurrentProtect == 0x20, "entry flush failure restores protection");
        Expect(g_mock.FreeCalls == 1 && g_mock.AllFreesSawOriginalEntryAndProtect, "entry flush failure frees trampoline cleanly");

        ++g_cases;
        g_mock.ResetScenario();
        g_mock.FailProtectCallNumber = 2;
        r = StarRenderHook::Install(ogSupport, g_mock.MakeOps());
        Expect(r.Status == StarHookStatus::EntryProtectionRestoreFailed, "protection restore failure rolls back");
        Expect(g_mock.LiveEntryBytes == StarRenderHook::ExpectedEntryBytes(), "protect restore failure restores original bytes");
        Expect(g_mock.FakeCurrentProtect == 0x20 && g_mock.ProtectCalls == 3, "rollback retries protection restore");
        Expect(g_mock.FreeCalls == 1 && g_mock.AllFreesSawOriginalEntryAndProtect, "protect restore failure frees trampoline cleanly");

        ++g_cases;
        g_mock.ResetScenario();
        g_mock.FailFreeOnce = true;
        g_mock.FailProtectCallNumber = 1;
        r = StarRenderHook::Install(ogSupport, g_mock.MakeOps());
        Expect(r.Status == StarHookStatus::EntryProtectFailed, "entry protect failure status with delayed free");
        Expect(StarRenderHook::GetStateSnapshot().Trampoline != nullptr, "unfreed trampoline pointer retained for cleanup");
        const std::size_t freesBeforeRetry = g_mock.FreeCalls;
        const auto retryShutdown = StarRenderHook::Shutdown();
        Expect(retryShutdown.Succeeded(), "Shutdown cleans retained failed-install trampoline");
        Expect(g_mock.FreeCalls == freesBeforeRetry + 1 && g_mock.LastFreed == g_mock.LastAllocated,
            "retained failed-install trampoline freed on retry Shutdown");
        Expect(StarRenderHook::GetStateSnapshot().Trampoline == nullptr, "retained trampoline pointer cleared after retry");
    }

    void TestShutdownFailureAndRetryPaths()
    {
        const auto ogSupport = RuntimeSupport::Evaluate(REX::Version{ 1, 10, 163, 0 });
        auto installClean = [&]() {
            g_mock.ResetScenario();
            const auto r = StarRenderHook::Install(ogSupport, g_mock.MakeOps());
            Expect(r.Status == StarHookStatus::Success, "scenario install succeeds");
            g_mock.ResetCounters();
        };

        ++g_cases;
        installClean();
        g_mock.FailProtectCallNumber = 1;
        auto r = StarRenderHook::Shutdown();
        Expect(r.Status == StarHookStatus::ShutdownProtectFailed, "shutdown protect failure status");
        Expect(g_mock.FreeCalls == 0 && StarRenderHook::IsInstalled(), "shutdown protect failure keeps trampoline and installed");
        Expect(StarRenderHook::GetStateSnapshot().Original != nullptr, "original pointer preserved on shutdown protect failure");
        Expect(g_mock.LiveEntryBytes != StarRenderHook::ExpectedEntryBytes(), "entry remains patched on shutdown protect failure");
        g_mock.FailProtectCallNumber = -1;
        Expect(StarRenderHook::Shutdown().Succeeded(), "shutdown retry after protect failure succeeds");
        Expect(g_mock.FreeCalls == 1 && g_mock.LiveEntryBytes == StarRenderHook::ExpectedEntryBytes(),
            "retry frees trampoline once and restores bytes");

        ++g_cases;
        installClean();
        g_mock.FailFirstEntryWrite = true;
        r = StarRenderHook::Shutdown();
        Expect(r.Status == StarHookStatus::ShutdownWriteFailed, "shutdown write failure status");
        Expect(g_mock.FreeCalls == 0 && StarRenderHook::IsInstalled() && StarRenderHook::GetStateSnapshot().Original != nullptr,
            "shutdown write failure does not free live trampoline or clear original");
        Expect(g_mock.FakeCurrentProtect == 0x20, "shutdown write failure restores protection");
        Expect(StarRenderHook::Shutdown().Succeeded(), "shutdown retry after write failure succeeds");
        Expect(g_mock.FreeCalls == 1 && g_mock.LiveEntryBytes == StarRenderHook::ExpectedEntryBytes(),
            "retry after write failure frees once and restores original bytes");

        ++g_cases;
        installClean();
        g_mock.FailFirstEntryFlush = true;
        r = StarRenderHook::Shutdown();
        Expect(r.Status == StarHookStatus::ShutdownFlushFailed, "shutdown flush failure status");
        Expect(g_mock.FreeCalls == 0 && StarRenderHook::IsInstalled() && StarRenderHook::GetStateSnapshot().Original != nullptr,
            "shutdown flush failure retains trampoline until flushed");
        Expect(g_mock.LiveEntryBytes == StarRenderHook::ExpectedEntryBytes(), "shutdown flush failure already wrote original bytes");
        Expect(StarRenderHook::Shutdown().Succeeded(), "shutdown retry after flush failure succeeds");
        Expect(g_mock.FreeCalls == 1 && g_mock.AllFreesSawOriginalEntryAndProtect,
            "retry after flush failure frees once with original bytes restored");

        ++g_cases;
        installClean();
        g_mock.FailProtectCallNumber = 2;
        r = StarRenderHook::Shutdown();
        Expect(r.Status == StarHookStatus::ShutdownProtectionRestoreFailed, "shutdown restore-protect failure status");
        Expect(g_mock.LiveEntryBytes == StarRenderHook::ExpectedEntryBytes(), "entry original bytes restored before final free");
        Expect(g_mock.FreeCalls == 1, "trampoline freed once original bytes are restored and flushed");
        Expect(!StarRenderHook::IsInstalled() && StarRenderHook::GetStateSnapshot().Original == nullptr
            && StarRenderHook::GetStateSnapshot().Trampoline == nullptr,
            "no dangling original pointer after restore-protect failure");

        ++g_cases;
        installClean();
        g_mock.FailFreeOnce = true;
        r = StarRenderHook::Shutdown();
        Expect(r.Status == StarHookStatus::ShutdownFreeFailed, "free failure status reported");
        Expect(g_mock.LiveEntryBytes == StarRenderHook::ExpectedEntryBytes(), "free failure leaves entry unpatched");
        Expect(!StarRenderHook::IsInstalled() && StarRenderHook::GetStateSnapshot().Original == nullptr,
            "free failure leaves hook inactive with null original");
        Expect(StarRenderHook::GetStateSnapshot().Trampoline != nullptr, "free failure retains unfreed trampoline pointer");
        const std::size_t freeBeforeRetry = g_mock.FreeCalls;
        const auto retry = StarRenderHook::Shutdown();
        Expect(retry.Succeeded(), "retry after free failure succeeds");
        Expect(g_mock.FreeCalls == freeBeforeRetry + 1 && g_mock.LastFreed == g_mock.LastAllocated,
            "retained trampoline actually freed on retry");
        Expect(StarRenderHook::GetStateSnapshot().Trampoline == nullptr, "trampoline pointer null after retry free");
    }

    void TestRollbackFailureLifetimeAndShutdownRetry()
    {
        const auto ogSupport = RuntimeSupport::Evaluate(REX::Version{ 1, 10, 163, 0 });

        auto verifyRecoverableAndRetry = [&](const char* label, bool liveEntryIsOriginal) {
            const auto state = StarRenderHook::GetStateSnapshot();
            Expect(state.Installed && StarRenderHook::IsInstalled(), label);
            Expect(state.Trampoline == g_mock.LastAllocated && state.TrampolineSize == StarRenderHook::TrampolineSize,
                "rollback failure retains trampoline pointer and 29-byte size");
            Expect(state.Original != nullptr && state.Original == reinterpret_cast<OriginalDispatchFunction>(state.Trampoline),
                "rollback failure retains original function pointer to live trampoline");
            Expect(state.EntryAddress == reinterpret_cast<std::uint8_t*>(g_mock.EntryAddressValue())
                && state.EntryOriginalProtection == 0x20,
                "rollback failure retains entry metadata and correct original protection 0x20");
            Expect(g_mock.FreeCalls == 0, "rollback failure frees zero trampolines");
            std::array<std::uint8_t, StarRenderHook::TrampolineSize> liveTrampolineBytes{};
            std::memcpy(liveTrampolineBytes.data(), state.Trampoline, liveTrampolineBytes.size());
            Expect(liveTrampolineBytes == g_mock.LastTrampolineBytes,
                "trampoline memory still allocated and intact with exact original 29 bytes");
            Expect((g_mock.LiveEntryBytes == StarRenderHook::ExpectedEntryBytes()) == liveEntryIsOriginal,
                "live entry byte expectation matches rollback failure scenario");

            g_mock.ClearFailureSwitches();
            g_mock.ResetCounters();
            const auto retry = StarRenderHook::Shutdown();
            Expect(retry.Succeeded(), "Shutdown retry after rollback failure succeeds");
            Expect(g_mock.FreeCalls == 1 && g_mock.LastFreed == g_mock.LastAllocated,
                "Shutdown retry frees retained trampoline exactly once");
            Expect(g_mock.LiveEntryBytes == StarRenderHook::ExpectedEntryBytes(),
                "Shutdown retry restores exact original entry bytes");
            Expect(g_mock.FakeCurrentProtect == 0x20, "Shutdown retry restores original page protection 0x20");
            Expect(!StarRenderHook::IsInstalled(), "Shutdown retry marks hook uninstalled");
            const auto after = StarRenderHook::GetStateSnapshot();
            Expect(after.Original == nullptr && after.Trampoline == nullptr, "Shutdown retry clears original/trampoline pointers");
        };

        ++g_cases;
        g_mock.ResetScenario();
        g_mock.FailFirstEntryWrite = true;
        g_mock.FailEntryWriteCallNumber = 2;
        auto r = StarRenderHook::Install(ogSupport, g_mock.MakeOps());
        Expect(r.Status == StarHookStatus::EntryRollbackFailed, "patch write fail + rollback write fail returns EntryRollbackFailed");
        verifyRecoverableAndRetry("unpatched-entry rollback write failure recoverable/installed", true);

        ++g_cases;
        g_mock.ResetScenario();
        g_mock.FailFirstEntryFlush = true;
        g_mock.FailEntryWriteCallNumber = 2;
        r = StarRenderHook::Install(ogSupport, g_mock.MakeOps());
        Expect(r.Status == StarHookStatus::EntryRollbackFailed, "patch flush fail + rollback write fail returns EntryRollbackFailed");
        Expect(g_mock.LiveEntryBytes != StarRenderHook::ExpectedEntryBytes(),
            "scenario leaves live jump patch in entry before retry");
        verifyRecoverableAndRetry("still-patched-entry rollback write failure recoverable/installed", false);

        ++g_cases;
        g_mock.ResetScenario();
        g_mock.FailFirstEntryFlush = true;
        g_mock.FailEntryFlushCallNumber = 2;
        r = StarRenderHook::Install(ogSupport, g_mock.MakeOps());
        Expect(r.Status == StarHookStatus::EntryRollbackFailed, "rollback flush failure returns EntryRollbackFailed");
        verifyRecoverableAndRetry("rollback flush failure recoverable/installed", true);

        ++g_cases;
        g_mock.ResetScenario();
        g_mock.FailFirstEntryWrite = true;
        g_mock.FailProtectCallNumber = 2;
        r = StarRenderHook::Install(ogSupport, g_mock.MakeOps());
        Expect(r.Status == StarHookStatus::EntryRollbackFailed, "rollback protect failure returns EntryRollbackFailed");
        Expect(g_mock.FakeCurrentProtect == 0x40, "rollback protect failure leaves page RWX while state keeps 0x20 original");
        verifyRecoverableAndRetry("rollback protect failure recoverable/installed", true);

        ++g_cases;
        g_mock.ResetScenario();
        g_mock.FailProtectFromCallNumber = 2;
        r = StarRenderHook::Install(ogSupport, g_mock.MakeOps());
        Expect(r.Status == StarHookStatus::EntryRollbackFailed, "double protect restore failure returns EntryRollbackFailed");
        Expect(g_mock.FakeCurrentProtect == 0x40, "double protect failure leaves RWX current protect, original metadata intact");
        verifyRecoverableAndRetry("double protect restore failure recoverable/installed", true);

        ++g_cases;
        g_mock.ResetScenario();
        g_mock.FailAllEntryWrites = true;
        r = StarRenderHook::Install(ogSupport, g_mock.MakeOps());
        Expect(r.Status == StarHookStatus::EntryRollbackFailed, "FailAllEntryWrites returns EntryRollbackFailed");
        verifyRecoverableAndRetry("all-entry-writes failure recoverable/installed", true);
    }

    unsigned long g_guardFaultCount = 0;

    int SehAccessViolationFilter(unsigned long code)
    {
        if (code == EXCEPTION_ACCESS_VIOLATION)
        {
            ++g_guardFaultCount;
            return EXCEPTION_EXECUTE_HANDLER;
        }
        return EXCEPTION_CONTINUE_SEARCH;
    }

    bool TryBuildContextSeh(const void* pass, std::uint64_t seq, const void* expectedVtable, StarRenderPassContext* out)
    {
        __try
        {
            *out = StarRenderHook::BuildPassContext(pass, seq, expectedVtable);
            return true;
        }
        __except (SehAccessViolationFilter(GetExceptionCode()))
        {
            return false;
        }
    }

    bool TryReadPropertyTypeSeh(const void* property, std::uint32_t* out)
    {
        __try
        {
            std::uint32_t value = 0;
            std::memcpy(&value, static_cast<const std::byte*>(property) + StarRenderHook::PropertySkyObjectTypeOffset, sizeof(value));
            *out = value;
            return true;
        }
        __except (SehAccessViolationFilter(GetExceptionCode()))
        {
            return false;
        }
    }

    void TestPropertyVtableGuardedPageZeroTypeReads()
    {
        ++g_cases;
        constexpr std::size_t kPageSize = 4096;
        auto* const pages = static_cast<std::byte*>(::VirtualAlloc(nullptr, kPageSize * 2, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        Expect(pages != nullptr, "guard test VirtualAlloc two pages succeeds");
        if (pages == nullptr)
        {
            return;
        }

        const auto propAddr = reinterpret_cast<std::uintptr_t>(pages) + kPageSize - sizeof(const void*);
        const auto skyTypeAddr = propAddr + StarRenderHook::PropertySkyObjectTypeOffset;
        Expect((propAddr / kPageSize) != (skyTypeAddr / kPageSize), "vptr in page 0 and +0xA8 sky type in page 1");

        PassBuffers pass;
        pass.Configure(true, true, true, 3, 5, TestOtherVtable());
        const void* const guardedPropertyPtr = reinterpret_cast<const void*>(propAddr);
        std::memcpy(pass.Pass.data() + StarRenderHook::PassPropertyOffset, &guardedPropertyPtr, sizeof(guardedPropertyPtr));

        std::uint32_t initialType = 5;
        std::memcpy(reinterpret_cast<void*>(skyTypeAddr), &initialType, sizeof(initialType));
        const void* initialWrongVptr = TestOtherVtable();
        std::memcpy(reinterpret_cast<void*>(propAddr), &initialWrongVptr, sizeof(initialWrongVptr));

        DWORD previousProtect = 0;
        const BOOL protectOk = ::VirtualProtect(reinterpret_cast<void*>(
            reinterpret_cast<std::uintptr_t>(pages) + kPageSize), kPageSize, PAGE_NOACCESS, &previousProtect);
        Expect(protectOk != 0, "page 1 protected PAGE_NOACCESS");

        g_guardFaultCount = 0;
        std::uint32_t controlValue = 0;
        const bool controlCompleted = TryReadPropertyTypeSeh(reinterpret_cast<const void*>(propAddr), &controlValue);
        Expect(!controlCompleted && g_guardFaultCount == 1 && controlValue == 0,
            "positive control: direct read of property+0xA8 traps once on NOACCESS page (instrumentation active)");

        g_guardFaultCount = 0;
        StarRenderPassContext wrongCtx{};
        const bool wrongCompleted = TryBuildContextSeh(pass.Pass.data(), 501, TestSkyVtable(), &wrongCtx);
        Expect(wrongCompleted && g_guardFaultCount == 0,
            "wrong vtable with type-5-looking memory produces +0xA8 read count zero (guard page untriggered)");
        Expect(!wrongCtx.IsSkyShaderProperty && wrongCtx.SkyObjectType == 0 && wrongCtx.PropertyVtable == TestOtherVtable(),
            "wrong vtable context has IsSkyShaderProperty false and no skyObjectType copied");
        Expect(!StarRenderHook::IsEligiblePass(wrongCtx), "wrong vtable context ineligible");

        Expect(StarRenderHook::SetExpectedPropertyVtable(TestSkyVtable()), "set expected vtable for uninstalled ProcessPass guard tests");
        Expect(StarRenderHook::SetCallbacks(nullptr, FrameSinkSpy, FakeFrameReader), "set frame spy for non-sky ProcessPass check");
        const std::size_t frameReadsBefore = g_frameReaderCalls;
        g_original.Reset();
        StarRenderHook::ProcessPass(pass.Pass.data(), OriginalTestDouble);
        Expect(g_original.Calls == 1 && g_original.LastArg == pass.Pass.data(), "non-sky property pass calls original once");
        Expect(g_frameReaderCalls == frameReadsBefore, "non-sky property pass triggers zero frame reader calls");

        const void* nullVptr = nullptr;
        std::memcpy(reinterpret_cast<void*>(propAddr), &nullVptr, sizeof(nullVptr));
        g_guardFaultCount = 0;
        StarRenderPassContext nullVtableCtx{};
        const bool nullVtableCompleted = TryBuildContextSeh(pass.Pass.data(), 502, TestSkyVtable(), &nullVtableCtx);
        Expect(nullVtableCompleted && g_guardFaultCount == 0, "null property vptr produces +0xA8 read count zero");
        Expect(!nullVtableCtx.IsSkyShaderProperty && nullVtableCtx.PropertyVtable == nullptr && nullVtableCtx.SkyObjectType == 0,
            "null property vptr not treated as sky property");

        g_guardFaultCount = 0;
        StarRenderPassContext nullExpectedCtx{};
        const bool nullExpectedCompleted = TryBuildContextSeh(pass.Pass.data(), 503, nullptr, &nullExpectedCtx);
        Expect(nullExpectedCompleted && g_guardFaultCount == 0 && !nullExpectedCtx.IsSkyShaderProperty,
            "null expected vtable produces +0xA8 read count zero even with non-null vptr");

        DWORD ignoredProtect = 0;
        ::VirtualProtect(reinterpret_cast<void*>(reinterpret_cast<std::uintptr_t>(pages) + kPageSize),
            kPageSize, PAGE_READWRITE, &ignoredProtect);
        const void* matchingVptr = TestSkyVtable();
        std::memcpy(reinterpret_cast<void*>(propAddr), &matchingVptr, sizeof(matchingVptr));
        g_guardFaultCount = 0;
        StarRenderPassContext matchCtx{};
        const bool matchCompleted = TryBuildContextSeh(pass.Pass.data(), 504, TestSkyVtable(), &matchCtx);
        Expect(matchCompleted && g_guardFaultCount == 0, "matching vtable reads +0xA8 normally after page unprotected");
        Expect(matchCtx.IsSkyShaderProperty && matchCtx.SkyObjectType == 5 && StarRenderHook::IsEligiblePass(matchCtx),
            "matching vtable + type 5 + technique 3 eligible");

        Expect(StarRenderHook::SetCallbacks(nullptr, nullptr, nullptr), "guard test callbacks reset");
        Expect(StarRenderHook::SetExpectedPropertyVtable(nullptr), "guard test expected vtable reset");
        const BOOL freeOk = ::VirtualFree(pages, 0, MEM_RELEASE);
        Expect(freeOk != 0, "guard test pages VirtualFree succeeded");
    }

    void TestPassFilterOriginalPassThroughAndFrameSafety()
    {
        ++g_cases;
        Expect(StarRenderHook::SetCallbacks(nullptr, nullptr, nullptr), "callbacks clear while uninstalled");
        Expect(StarRenderHook::SetExpectedPropertyVtable(TestSkyVtable()), "expected property vtable set for uninstalled ProcessPass");

        PassBuffers fx;
        fx.ConfigureEligible();
        const auto eligibleCtx = StarRenderHook::BuildPassContext(fx.Pass.data(), 77);
        Expect(eligibleCtx.Pass == fx.Pass.data(), "context Pass pointer");
        Expect(eligibleCtx.Shader == fx.Shader.data(), "context Shader from +0x08");
        Expect(eligibleCtx.Property == fx.Property.data(), "context Property from +0x10");
        Expect(eligibleCtx.Geometry == fx.Geometry.data(), "context Geometry from +0x18");
        Expect(eligibleCtx.Technique == 3 && eligibleCtx.SkyObjectType == 5, "context Technique and SkyObjectType");
        Expect(eligibleCtx.IsSkyShaderProperty && eligibleCtx.PropertyVtable == TestSkyVtable(),
            "context property-vtable identity true for matching vptr");
        Expect(eligibleCtx.FrameSequence == 77, "context FrameSequence assigned");
        Expect(StarRenderHook::IsEligiblePass(eligibleCtx), "exact sky vtable type-5 technique-3 context eligible");

        PassBuffers wrongVtableFx;
        wrongVtableFx.Configure(true, true, true, 3, 5, TestOtherVtable());
        const auto wrongVtableCtx = StarRenderHook::BuildPassContext(wrongVtableFx.Pass.data(), 78);
        Expect(!wrongVtableCtx.IsSkyShaderProperty && wrongVtableCtx.SkyObjectType == 0
            && !StarRenderHook::IsEligiblePass(wrongVtableCtx),
            "wrong vtable with type-5-looking +0xA8 memory leaves SkyObjectType 0 and ineligible");

        PassBuffers nullVtableFx;
        nullVtableFx.Configure(true, true, true, 3, 5, nullptr);
        const auto nullVtableCtx = StarRenderHook::BuildPassContext(nullVtableFx.Pass.data(), 79);
        Expect(!nullVtableCtx.IsSkyShaderProperty && nullVtableCtx.SkyObjectType == 0
            && !StarRenderHook::IsEligiblePass(nullVtableCtx),
            "null property vptr leaves SkyObjectType 0 and ineligible");

        const auto nullExpectedPureCtx = StarRenderHook::BuildPassContext(fx.Pass.data(), 80, nullptr);
        Expect(!nullExpectedPureCtx.IsSkyShaderProperty && nullExpectedPureCtx.SkyObjectType == 0,
            "pure BuildPassContext with null expected vtable skips +0xA8 read");

        g_frameReaderCalls = 0;
        g_frameSinkCalls = 0;
        Expect(StarRenderHook::SetCallbacks(nullptr, FrameSinkSpy, FakeFrameReader), "test callbacks set while uninstalled");

        struct FilterCase
        {
            bool Shader;
            bool Property;
            bool Geometry;
            std::uint32_t Technique;
            std::uint32_t SkyType;
        };
        const std::array<FilterCase, 10> ineligibleCases{
            FilterCase{ false, true, true, 3, 5 },
            FilterCase{ true, false, true, 3, 5 },
            FilterCase{ true, true, false, 3, 5 },
            FilterCase{ true, true, true, 0, 5 },
            FilterCase{ true, true, true, 2, 5 },
            FilterCase{ true, true, true, 4, 5 },
            FilterCase{ true, true, true, 0xFFFFFFFFU, 5 },
            FilterCase{ true, true, true, 3, 0 },
            FilterCase{ true, true, true, 3, 4 },
            FilterCase{ true, true, true, 3, 6 }
        };

        std::size_t originalBefore = 0;
        g_original.Reset();
        for (std::size_t i = 0; i < ineligibleCases.size(); ++i)
        {
            const auto& c = ineligibleCases[i];
            fx.Configure(c.Shader, c.Property, c.Geometry, c.Technique, c.SkyType);
            const auto beforeCalls = g_original.Calls;
            StarRenderHook::ProcessPass(fx.Pass.data(), OriginalTestDouble);
            Expect(g_original.Calls == beforeCalls + 1, "ineligible case calls original exactly once");
            Expect(g_original.LastArg == fx.Pass.data(), "ineligible case passes original RCX pass unchanged");
            ++originalBefore;
        }

        StarRenderHook::ProcessPass(nullptr, OriginalTestDouble);
        Expect(g_original.Calls == originalBefore + 1 && g_original.LastArg == nullptr,
            "null pass calls original once with null RCX");
        ++originalBefore;
        Expect(g_frameReaderCalls == 0 && g_frameSinkCalls == 0, "ineligible and null passes trigger zero frame reads/callbacks");

        StarRenderHook::ProcessPass(wrongVtableFx.Pass.data(), OriginalTestDouble);
        StarRenderHook::ProcessPass(nullVtableFx.Pass.data(), OriginalTestDouble);
        Expect(g_original.Calls == originalBefore + 2, "wrong-vtable and null-vtable passes call original once each");
        Expect(g_frameReaderCalls == 0 && g_frameSinkCalls == 0, "wrong-vtable and null-vtable passes trigger zero frame reads");

        fx.Configure(true, true, true, 3, 0xFFFFFFFFU);
        const auto badTypeCtx = StarRenderHook::BuildPassContext(fx.Pass.data(), 91);
        Expect(badTypeCtx.SkyObjectType == 0xFFFFFFFFU && !StarRenderHook::IsEligiblePass(badTypeCtx),
            "uint32 sky type at +0xA8 read without truncation");
        fx.SetTechnique(0x12345678U);
        fx.SetTechnique(3);
        fx.SetSkyType(5);

        for (int i = 0; i < 5; ++i)
        {
            StarRenderHook::ProcessPass(fx.Pass.data(), OriginalTestDouble);
        }
        Expect(g_frameReaderCalls == 5 && g_frameSinkCalls == 5, "eligible passes invoke frame reader/sink once each");
        Expect(g_lastFrameContext.Geometry == fx.Geometry.data() && g_lastFrameContext.Technique == 3
            && g_lastFrameContext.SkyObjectType == 5,
            "eligible callback receives exact pass context");

        StarRenderHook::ProcessPass(fx.Pass.data(), nullptr);
        StarRenderHook::ProcessPass(nullptr, nullptr);
        Expect(StarRenderHook::SetCallbacks(nullptr, nullptr, nullptr), "callbacks cleared after filter tests");
        Expect(StarRenderHook::SetExpectedPropertyVtable(nullptr), "expected vtable cleared after filter tests");
    }

    void TestMonotonicSequenceAndBoundedDiagnostics()
    {
        ++g_cases;
        g_mock.ResetScenario();
        Expect(StarRenderHook::SetCallbacks(DiagSinkSpy, FrameSinkSpy, FakeFrameReader),
            "diagnostic and frame callbacks set before install");
        g_diagCalls = 0;
        g_frameSinkCalls = 0;
        g_frameReaderCalls = 0;
        g_original.Reset();

        const auto ogSupport = RuntimeSupport::Evaluate(REX::Version{ 1, 10, 163, 0 });
        Expect(StarRenderHook::Install(ogSupport, g_mock.MakeOps()).Succeeded(), "install for sequence test");
        Expect(!StarRenderHook::SetCallbacks(DiagSinkSpy, FrameSinkSpy, FakeFrameReader),
            "SetCallbacks rejected while Installed");
        const void* const installedVtable = reinterpret_cast<const void*>(
            g_mock.ModuleBase + StarRenderHook::OgSkyPropertyVtableRva);
        Expect(!StarRenderHook::SetExpectedPropertyVtable(TestOtherVtable()),
            "SetExpectedPropertyVtable rejected while Installed");

        PassBuffers fx;
        fx.Configure(true, true, true, 2, 5, installedVtable);
        StarRenderHook::ProcessPass(nullptr, OriginalTestDouble);
        const auto s1 = StarRenderHook::GetStateSnapshot();
        StarRenderHook::ProcessPass(fx.Pass.data(), OriginalTestDouble);
        const auto s2 = StarRenderHook::GetStateSnapshot();
        fx.ConfigureEligible(installedVtable);
        StarRenderHook::ProcessPass(fx.Pass.data(), OriginalTestDouble);
        const auto s3 = StarRenderHook::GetStateSnapshot();

        Expect(s1.Sequence == 1 && s1.InvocationCount == 1 && s1.EligibleCount == 0, "invocation 1 sequence/counts");
        Expect(s2.Sequence == 2 && s2.InvocationCount == 2 && s2.EligibleCount == 0, "ineligible invocation increments sequence only");
        Expect(s3.Sequence == 3 && s3.InvocationCount == 3 && s3.EligibleCount == 1, "eligible invocation increments sequence/eligible count");
        Expect(g_diagCalls == 2, "exactly two diagnostic events emitted");
        Expect(g_diagFirstEvent == HookDiagnosticEvent::FirstInvocation && g_diagFirstSequence == 1,
            "first diagnostic is FirstInvocation at sequence 1");
        Expect(g_diagSecondEvent == HookDiagnosticEvent::FirstEligible && g_diagSecondSequence == 3,
            "second diagnostic is FirstEligible at first eligible sequence 3");

        std::uint64_t previousSequence = s3.Sequence;
        std::uint64_t expectedEligible = 1;
        bool strictlyMonotonic = true;
        for (int i = 0; i < 600; ++i)
        {
            if (i % 3 == 0)
            {
                StarRenderHook::ProcessPass(nullptr, OriginalTestDouble);
            }
            else if (i % 3 == 1)
            {
                fx.Configure(true, true, true, 1, 5, installedVtable);
                StarRenderHook::ProcessPass(fx.Pass.data(), OriginalTestDouble);
            }
            else
            {
                fx.ConfigureEligible(installedVtable);
                StarRenderHook::ProcessPass(fx.Pass.data(), OriginalTestDouble);
                ++expectedEligible;
            }
            const auto current = StarRenderHook::GetStateSnapshot();
            if (current.Sequence != previousSequence + 1)
            {
                strictlyMonotonic = false;
            }
            previousSequence = current.Sequence;
        }
        Expect(strictlyMonotonic, "every sequence step strictly previous+1");
        const auto endState = StarRenderHook::GetStateSnapshot();
        Expect(previousSequence == 603 && endState.Sequence == 603, "sequence strictly +1 over 603 invocations");
        Expect(endState.InvocationCount == 603 && endState.EligibleCount == expectedEligible, "final invocation and eligible totals");
        Expect(g_diagCalls == 2, "diagnostics remain bounded at 2 after 603 invocations");
        Expect(g_frameReaderCalls == expectedEligible && g_frameSinkCalls == expectedEligible,
            "frame read/callback only for eligible passes");
        Expect(g_lastFrame.Sequence == g_lastFrameContext.FrameSequence, "frame and pass context sequences match");
        Expect(g_original.Calls == 603, "test-double original called exactly once per invocation over 603 mixed passes");

        Expect(StarRenderHook::Shutdown().Succeeded(), "shutdown after sequence test");
        Expect(StarRenderHook::SetCallbacks(nullptr, nullptr, nullptr), "clear callbacks after sequence test");

        Expect(StarRenderHook::SetCallbacks(nullptr, FrameSinkSpy, FakeFrameReader),
            "null diagnostic sink with frame sink set before next install");
        g_mock.ResetScenario();
        Expect(StarRenderHook::Install(ogSupport, g_mock.MakeOps()).Succeeded(), "install with null diagnostic sink");
        fx.ConfigureEligible(reinterpret_cast<const void*>(g_mock.ModuleBase + StarRenderHook::OgSkyPropertyVtableRva));
        for (int i = 0; i < 10; ++i)
        {
            StarRenderHook::ProcessPass(fx.Pass.data(), OriginalTestDouble);
        }
        const auto nullSinkState = StarRenderHook::GetStateSnapshot();
        Expect(nullSinkState.Sequence == 10 && nullSinkState.FirstInvocationReported && nullSinkState.FirstEligibleReported,
            "null diagnostic sink still updates bounded value flags without logging");
        Expect(StarRenderHook::Shutdown().Succeeded(), "shutdown after null sink test");
        Expect(StarRenderHook::SetCallbacks(nullptr, nullptr, nullptr), "final callback reset");
    }
}

int main()
{
    TestEntryBytesAndPatchBuilders();
    TestPermissionGateBeforeAnyOperation();
    TestSuccessfulInstallPatchTrampolineAndShutdown();
    TestInstallEntryRejectionAndFailureMatrix();
    TestRollbackFailureLifetimeAndShutdownRetry();
    TestShutdownFailureAndRetryPaths();
    TestPropertyVtableGuardedPageZeroTypeReads();
    TestPassFilterOriginalPassThroughAndFrameSafety();
    TestMonotonicSequenceAndBoundedDiagnostics();

    std::cout << "StarRenderHookTests cases=" << g_cases
              << " checks=" << g_checks
              << " failures=" << g_failures << '\n';

    if (g_failures != 0)
    {
        std::cout << "StarRenderHookTests FAILED\n";
        return 1;
    }

    std::cout << "PASS: StarRenderHookTests\n";
    return 0;
}
