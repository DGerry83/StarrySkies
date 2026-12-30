#include "Infrastructure/F4SE/PostUpscaleRenderHook.h"

#include <F4SE/Versions.hpp>
#include <REX/Version.hpp>
#include <Windows.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <malloc.h>
#include <new>
#include <type_traits>

namespace
{
    std::size_t g_allocCount = 0;
    bool g_allocCounting = false;
}

void* operator new(std::size_t size)
{
    void* p = std::malloc(size == 0 ? 1 : size);
    if (p == nullptr) throw std::bad_alloc();
    if (g_allocCounting) ++g_allocCount;
    return p;
}

void* operator new[](std::size_t size)
{
    void* p = std::malloc(size == 0 ? 1 : size);
    if (p == nullptr) throw std::bad_alloc();
    if (g_allocCounting) ++g_allocCount;
    return p;
}

void* operator new(std::size_t size, std::align_val_t alignment)
{
    void* p = _aligned_malloc(size == 0 ? 1 : size, static_cast<std::size_t>(alignment));
    if (p == nullptr) throw std::bad_alloc();
    if (g_allocCounting) ++g_allocCount;
    return p;
}

void* operator new[](std::size_t size, std::align_val_t alignment)
{
    void* p = _aligned_malloc(size == 0 ? 1 : size, static_cast<std::size_t>(alignment));
    if (p == nullptr) throw std::bad_alloc();
    if (g_allocCounting) ++g_allocCount;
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
    using namespace StarrySkies;

    static_assert(PostUpscaleRenderHook::OgCallSiteRva == 0x28571AF);
    static_assert(PostUpscaleRenderHook::OgOriginalTargetRva == 0x27D9E70);
    static_assert(PostUpscaleRenderHook::CallPatchSize == 5);
    static_assert(PostUpscaleRenderHook::BranchIslandSize == 14);
    static_assert(std::is_trivially_copyable_v<PostUpscaleHookStateSnapshot>);
    static_assert(noexcept(PostUpscaleRenderHook::CanEncodeRel32(0, 0)));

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

    struct CallRecord
    {
        std::size_t Calls = 0;
        void* Manager = nullptr;
        std::uint32_t First = 0;
        std::uint32_t Last = 0;
        std::uint32_t Source = 0;
        std::uint32_t Destination = 0;
        bool ArgumentsMatch = true;

        void Reset() noexcept
        {
            *this = {};
        }

        void Record(
            void* manager,
            std::uint32_t first,
            std::uint32_t last,
            std::uint32_t source,
            std::uint32_t destination) noexcept
        {
            ++Calls;
            Manager = manager;
            First = first;
            Last = last;
            Source = source;
            Destination = destination;
        }
    };

    CallRecord g_original;
    CallRecord g_callback;
    std::size_t g_callbackBeforeOriginalMismatches = 0;
    std::size_t g_diagnosticCalls = 0;
    PostUpscaleDiagnosticEvent g_lastDiagnosticEvent = PostUpscaleDiagnosticEvent::FirstInvocation;
    std::uintptr_t g_lastDiagnosticCaller = 0;
    bool g_lastCallerIsContinuation = false;
    bool g_lastCallerInEngine = false;

    void __fastcall OriginalSpy(
        void* manager,
        std::uint32_t first,
        std::uint32_t last,
        std::uint32_t source,
        std::uint32_t destination)
    {
        g_original.Record(manager, first, last, source, destination);
    }

    void CallbackSpy(
        void* manager,
        std::uint32_t first,
        std::uint32_t last,
        std::uint32_t source,
        std::uint32_t destination) noexcept
    {
        g_callback.Record(manager, first, last, source, destination);
        if (g_callback.Calls != g_original.Calls + 1)
        {
            ++g_callbackBeforeOriginalMismatches;
        }
    }

    void DiagnosticSpy(
        PostUpscaleDiagnosticEvent event,
        std::uint64_t,
        std::uintptr_t caller,
        bool isContinuation,
        bool inEngine) noexcept
    {
        ++g_diagnosticCalls;
        g_lastDiagnosticEvent = event;
        g_lastDiagnosticCaller = caller;
        g_lastCallerIsContinuation = isContinuation;
        g_lastCallerInEngine = inEngine;
    }

    void ResetCallSpies() noexcept
    {
        g_original.Reset();
        g_callback.Reset();
        g_callbackBeforeOriginalMismatches = 0;
        g_diagnosticCalls = 0;
        g_lastDiagnosticEvent = PostUpscaleDiagnosticEvent::FirstInvocation;
        g_lastDiagnosticCaller = 0;
        g_lastCallerIsContinuation = false;
        g_lastCallerInEngine = false;
    }

    struct MockPlatform;
    extern MockPlatform g_mock;

    struct MockPlatform
    {
        std::uintptr_t ModuleBase = 0x140000000ULL;
        std::uintptr_t BranchAddress = 0x141000000ULL;
        bool ReturnZeroModuleBase = false;
        bool FailRead = false;
        bool FailAllocate = false;
        bool FailBranchWrite = false;
        bool FailBranchFlush = false;
        bool ForeignExecutable = true;
        bool ForeignInEngineText = false;
        int FailSiteWriteCall = -1;
        int FailSiteFlushCall = -1;
        int FailProtectCall = -1;
        int FailFreeCall = -1;

        PostUpscaleRenderHook::CallPatch LiveCallBytes = PostUpscaleRenderHook::ExpectedOriginalCallBytes();
        PostUpscaleRenderHook::BranchIsland LastBranchBytes{};
        std::uint32_t CurrentProtection = 0x20;
        void* LastFreed = nullptr;

        std::size_t ModuleBaseCalls = 0;
        std::size_t ReadCalls = 0;
        std::size_t AllocateCalls = 0;
        std::size_t BranchWriteCalls = 0;
        std::size_t BranchFlushCalls = 0;
        std::size_t SiteWriteCalls = 0;
        std::size_t SiteFlushCalls = 0;
        std::size_t ProtectCalls = 0;
        std::size_t FreeCalls = 0;
        std::size_t ExecutableChecks = 0;
        std::size_t EngineTextChecks = 0;
        bool OriginalReadyAtPatch = false;

        void ResetScenario(std::uintptr_t base = 0x140000000ULL) noexcept
        {
            PostUpscaleRenderHook::ResetForTesting();
            ResetCallSpies();
            ModuleBase = base;
            BranchAddress = base + 0x1000000ULL;
            ReturnZeroModuleBase = false;
            FailRead = false;
            FailAllocate = false;
            FailBranchWrite = false;
            FailBranchFlush = false;
            ForeignExecutable = true;
            ForeignInEngineText = false;
            FailSiteWriteCall = -1;
            FailSiteFlushCall = -1;
            FailProtectCall = -1;
            FailFreeCall = -1;
            LiveCallBytes = PostUpscaleRenderHook::ExpectedOriginalCallBytes();
            LastBranchBytes = {};
            CurrentProtection = 0x20;
            LastFreed = nullptr;
            ResetCounters();
        }

        void ResetCounters() noexcept
        {
            ModuleBaseCalls = 0;
            ReadCalls = 0;
            AllocateCalls = 0;
            BranchWriteCalls = 0;
            BranchFlushCalls = 0;
            SiteWriteCalls = 0;
            SiteFlushCalls = 0;
            ProtectCalls = 0;
            FreeCalls = 0;
            ExecutableChecks = 0;
            EngineTextChecks = 0;
            OriginalReadyAtPatch = false;
        }

        [[nodiscard]] std::uintptr_t Site() const noexcept
        {
            return ModuleBase + PostUpscaleRenderHook::OgCallSiteRva;
        }

        [[nodiscard]] std::uintptr_t ExpectedTarget() const noexcept
        {
            return ModuleBase + PostUpscaleRenderHook::OgOriginalTargetRva;
        }

        bool SetLiveTarget(std::uintptr_t target) noexcept
        {
            return PostUpscaleRenderHook::TryBuildCallPatch(Site(), target, LiveCallBytes);
        }

        [[nodiscard]] PostUpscaleHookMemoryOps MakeOps() const noexcept
        {
            return {
                &MockAllocate,
                &MockFree,
                &MockProtect,
                &MockFlush,
                &MockRead,
                &MockWrite,
                &MockModuleBase,
                &MockIsExecutable,
                &MockIsEngineText
            };
        }

        static std::uintptr_t MockModuleBase()
        {
            ++g_mock.ModuleBaseCalls;
            return g_mock.ReturnZeroModuleBase ? 0 : g_mock.ModuleBase;
        }

        static void* MockAllocate(std::uintptr_t callSite, std::size_t size)
        {
            ++g_mock.AllocateCalls;
            if (g_mock.FailAllocate || callSite != g_mock.Site() || size != PostUpscaleRenderHook::BranchIslandSize)
            {
                return nullptr;
            }
            return reinterpret_cast<void*>(g_mock.BranchAddress);
        }

        static bool MockFree(void* address)
        {
            ++g_mock.FreeCalls;
            g_mock.LastFreed = address;
            if (g_mock.FailFreeCall >= 0 && static_cast<int>(g_mock.FreeCalls) == g_mock.FailFreeCall)
            {
                return false;
            }
            return address == reinterpret_cast<void*>(g_mock.BranchAddress);
        }

        static bool MockRead(const void* source, void* destination, std::size_t size)
        {
            ++g_mock.ReadCalls;
            if (g_mock.FailRead || reinterpret_cast<std::uintptr_t>(source) != g_mock.Site() || size != 5)
            {
                return false;
            }
            std::memcpy(destination, g_mock.LiveCallBytes.data(), size);
            return true;
        }

        static bool MockWrite(void* destination, const void* source, std::size_t size)
        {
            if (reinterpret_cast<std::uintptr_t>(destination) == g_mock.Site())
            {
                ++g_mock.SiteWriteCalls;
                if (size != 5 || (g_mock.FailSiteWriteCall >= 0 && static_cast<int>(g_mock.SiteWriteCalls) == g_mock.FailSiteWriteCall))
                {
                    return false;
                }
                const auto state = PostUpscaleRenderHook::GetStateSnapshot();
                PostUpscaleRenderHook::CallPatch candidate{};
                std::memcpy(candidate.data(), source, size);
                g_mock.OriginalReadyAtPatch = state.Original != nullptr
                    && state.PatchTarget != 0
                    && PostUpscaleRenderHook::DecodeCallTarget(g_mock.Site(), candidate) == state.PatchTarget;
                std::memcpy(g_mock.LiveCallBytes.data(), source, size);
                return true;
            }
            ++g_mock.BranchWriteCalls;
            if (g_mock.FailBranchWrite || reinterpret_cast<std::uintptr_t>(destination) != g_mock.BranchAddress || size != 14)
            {
                return false;
            }
            std::memcpy(g_mock.LastBranchBytes.data(), source, size);
            return true;
        }

        static bool MockFlush(const void* address, std::size_t size)
        {
            if (reinterpret_cast<std::uintptr_t>(address) == g_mock.Site())
            {
                ++g_mock.SiteFlushCalls;
                return size == 5 && !(g_mock.FailSiteFlushCall >= 0 && static_cast<int>(g_mock.SiteFlushCalls) == g_mock.FailSiteFlushCall);
            }
            ++g_mock.BranchFlushCalls;
            return !g_mock.FailBranchFlush
                && reinterpret_cast<std::uintptr_t>(address) == g_mock.BranchAddress
                && size == 14;
        }

        static bool MockProtect(void* address, std::size_t size, std::uint32_t newProtect, std::uint32_t& oldProtect)
        {
            ++g_mock.ProtectCalls;
            if (reinterpret_cast<std::uintptr_t>(address) != g_mock.Site() || size != 5
                || (g_mock.FailProtectCall >= 0 && static_cast<int>(g_mock.ProtectCalls) == g_mock.FailProtectCall))
            {
                return false;
            }
            oldProtect = g_mock.CurrentProtection;
            g_mock.CurrentProtection = newProtect;
            return true;
        }

        static bool MockIsExecutable(std::uintptr_t)
        {
            ++g_mock.ExecutableChecks;
            return g_mock.ForeignExecutable;
        }

        static bool MockIsEngineText(std::uintptr_t address)
        {
            ++g_mock.EngineTextChecks;
            if (g_mock.ForeignInEngineText)
            {
                return true;
            }
            return address >= g_mock.ModuleBase && address < g_mock.ModuleBase + 0x4000000ULL;
        }

        [[nodiscard]] bool NoOpsInvoked() const noexcept
        {
            return ModuleBaseCalls == 0 && ReadCalls == 0 && AllocateCalls == 0
                && BranchWriteCalls == 0 && BranchFlushCalls == 0 && SiteWriteCalls == 0
                && SiteFlushCalls == 0 && ProtectCalls == 0 && FreeCalls == 0;
        }
    };

    MockPlatform g_mock{};

    RuntimeSupportResult OgSupport()
    {
        return RuntimeSupport::Evaluate(REX::Version{ 1, 10, 163, 0 });
    }

    std::uintptr_t DirectBase() noexcept
    {
        return reinterpret_cast<std::uintptr_t>(PostUpscaleRenderHook::GetDetour())
            - PostUpscaleRenderHook::OgCallSiteRva + 0x1000;
    }

    std::uintptr_t OriginalSpyBase() noexcept
    {
        return reinterpret_cast<std::uintptr_t>(&OriginalSpy) - PostUpscaleRenderHook::OgOriginalTargetRva;
    }

    std::uintptr_t DecodeIslandTarget(const PostUpscaleRenderHook::BranchIsland& island) noexcept
    {
        std::uintptr_t target = 0;
        std::memcpy(&target, island.data() + 6, sizeof(target));
        return target;
    }

    void ExpectCleanFailedInstall(PostUpscaleHookStatus expected, const char* label)
    {
        const auto result = PostUpscaleRenderHook::Install(OgSupport(), g_mock.MakeOps());
        Expect(result.Status == expected, label);
        Expect(!PostUpscaleRenderHook::IsInstalled(), "failed install is not active");
        Expect(g_mock.LiveCallBytes == PostUpscaleRenderHook::ExpectedOriginalCallBytes(), "failed install restores original call bytes");
        Expect(g_mock.CurrentProtection == 0x20, "failed install restores original protection");
    }

    void TestConstantsAndBuilders()
    {
        ++g_cases;
        constexpr std::array<std::uint8_t, 5> expected{ 0xE8, 0xBC, 0x2C, 0xF8, 0xFF };
        Expect(PostUpscaleRenderHook::ExpectedOriginalCallBytes() == expected, "exact OG call bytes");
        Expect(PostUpscaleRenderHook::DecodeCallTarget(0x1428571AFULL, expected) == 0x1427D9E70ULL, "exact rel32 decodes native target");

        PostUpscaleRenderHook::CallPatch patch{};
        Expect(PostUpscaleRenderHook::TryBuildCallPatch(0x1428571AFULL, 0x1427D9E70ULL, patch), "native call encodable");
        Expect(patch == expected, "call builder emits native bytes");
        Expect(!PostUpscaleRenderHook::TryBuildCallPatch(0x1000, 0x80001005ULL, patch), "out-of-range call rejected");
        Expect(patch == PostUpscaleRenderHook::CallPatch{}, "failed call builder clears output");

        constexpr std::uintptr_t continuation = 0x100000000ULL;
        constexpr std::uintptr_t site = continuation - 5;
        Expect(PostUpscaleRenderHook::CanEncodeRel32(site, continuation + 0x7FFFFFFFULL), "positive rel32 limit accepted");
        Expect(!PostUpscaleRenderHook::CanEncodeRel32(site, continuation + 0x80000000ULL), "positive rel32 overflow rejected");
        Expect(PostUpscaleRenderHook::CanEncodeRel32(site, continuation - 0x80000000ULL), "negative rel32 limit accepted");
        Expect(!PostUpscaleRenderHook::CanEncodeRel32(site, continuation - 0x80000001ULL), "negative rel32 overflow rejected");
        Expect(!PostUpscaleRenderHook::CanEncodeRel32(std::numeric_limits<std::uintptr_t>::max(), 0), "site overflow rejected");

        const auto island = PostUpscaleRenderHook::BuildBranchIsland(0x1122334455667788ULL);
        const std::array<std::uint8_t, 6> prefix{ 0xFF, 0x25, 0, 0, 0, 0 };
        Expect(std::memcmp(island.data(), prefix.data(), prefix.size()) == 0, "branch island absolute jump prefix");
        Expect(DecodeIslandTarget(island) == 0x1122334455667788ULL, "branch island target little-endian");
    }

    void TestAdmissionAndEarlyFailures()
    {
        ++g_cases;
        const std::array<RuntimeSupportResult, 4> denied{
            RuntimeSupport::Evaluate(REX::Version{ 1, 11, 240, 0 }),
            RuntimeSupport::Evaluate(F4SE::RUNTIME_1_10_984.GetVersion()),
            RuntimeSupportResult{ RuntimeFamily::OG, RendererState::Active },
            RuntimeSupportResult{ RuntimeFamily::Unsupported, RendererState::Initializing }
        };
        for (const auto& support : denied)
        {
            g_mock.ResetScenario();
            const auto result = PostUpscaleRenderHook::Install(support, g_mock.MakeOps());
            Expect(result.Status == PostUpscaleHookStatus::PermissionDenied, "unsupported runtime/state denied");
            Expect(g_mock.NoOpsInvoked(), "denied install performs no native operations");
        }

        g_mock.ResetScenario();
        auto badOps = g_mock.MakeOps();
        badOps.FlushInstructionCache = nullptr;
        Expect(PostUpscaleRenderHook::Install(OgSupport(), badOps).Status == PostUpscaleHookStatus::InvalidOperations,
            "incomplete operations rejected");
        Expect(g_mock.NoOpsInvoked(), "incomplete operations stop before module query");

        g_mock.ResetScenario();
        g_mock.ReturnZeroModuleBase = true;
        Expect(PostUpscaleRenderHook::Install(OgSupport(), g_mock.MakeOps()).Status == PostUpscaleHookStatus::ModuleBaseUnavailable,
            "null module base rejected");
        Expect(g_mock.ReadCalls == 0 && g_mock.AllocateCalls == 0, "null module base stops before read/allocation");

        g_mock.ResetScenario();
        g_mock.FailRead = true;
        Expect(PostUpscaleRenderHook::Install(OgSupport(), g_mock.MakeOps()).Status == PostUpscaleHookStatus::CallReadFailed,
            "call read failure");
        Expect(g_mock.AllocateCalls == 0 && g_mock.ProtectCalls == 0, "read failure has no side effects");

        g_mock.ResetScenario();
        g_mock.LiveCallBytes[0] = 0xE9;
        Expect(PostUpscaleRenderHook::Install(OgSupport(), g_mock.MakeOps()).Status == PostUpscaleHookStatus::CallMismatch,
            "non-call opcode rejected");
        Expect(g_mock.NoOpsInvoked() == false && g_mock.AllocateCalls == 0 && g_mock.ProtectCalls == 0,
            "opcode rejection stops before allocation/protection");

        g_mock.ResetScenario();
        Expect(g_mock.SetLiveTarget(g_mock.ModuleBase + 0x12345), "wrong in-engine target encodable");
        Expect(PostUpscaleRenderHook::Install(OgSupport(), g_mock.MakeOps()).Status == PostUpscaleHookStatus::UnexpectedTarget,
            "unexpected in-engine target rejected");
        Expect(g_mock.AllocateCalls == 0 && g_mock.SiteWriteCalls == 0, "wrong target not patched");

        g_mock.ResetScenario();
        Expect(g_mock.SetLiveTarget(g_mock.ModuleBase + 0x5000000), "foreign target encodable");
        g_mock.ForeignExecutable = false;
        Expect(PostUpscaleRenderHook::Install(OgSupport(), g_mock.MakeOps()).Status == PostUpscaleHookStatus::UnexpectedTarget,
            "nonexecutable foreign target rejected");
        Expect(g_mock.ExecutableChecks == 1 && g_mock.SiteWriteCalls == 0, "foreign executable validation gates patch");
    }

    void TestDirectInstallAndOwnedShutdown()
    {
        ++g_cases;
        g_mock.ResetScenario(DirectBase());
        Expect(PostUpscaleRenderHook::CanEncodeRel32(
                   g_mock.Site(),
                   reinterpret_cast<std::uintptr_t>(PostUpscaleRenderHook::GetDetour())),
            "direct test detour is in range");
        Expect(PostUpscaleRenderHook::SetCallbacks(nullptr, nullptr), "callbacks accepted before install");
        const auto installed = PostUpscaleRenderHook::Install(OgSupport(), g_mock.MakeOps());
        Expect(installed.Succeeded(), "direct install succeeds");
        Expect(PostUpscaleRenderHook::IsInstalled(), "direct install active");
        Expect(g_mock.AllocateCalls == 0 && g_mock.BranchWriteCalls == 0, "direct path allocates no island");
        const auto state = PostUpscaleRenderHook::GetStateSnapshot();
        Expect(state.Original == reinterpret_cast<RenderEffectRangeFunction>(g_mock.ExpectedTarget()), "saved exact engine target");
        Expect(state.PatchTarget == reinterpret_cast<std::uintptr_t>(state.Detour), "live patch targets detour directly");
        Expect(state.BranchIsland == nullptr && !state.ForeignOriginal, "direct engine state");
        Expect(g_mock.OriginalReadyAtPatch, "original and patch target ready before call write");
        Expect(g_mock.ProtectCalls == 2 && g_mock.CurrentProtection == 0x20, "install restores page protection");
        Expect(PostUpscaleRenderHook::DecodeCallTarget(g_mock.Site(), g_mock.LiveCallBytes) == state.PatchTarget,
            "live direct call reaches detour");
        Expect(!PostUpscaleRenderHook::SetCallbacks(nullptr, nullptr), "registration rejected while installed");
        Expect(PostUpscaleRenderHook::Install(OgSupport(), g_mock.MakeOps()).Status == PostUpscaleHookStatus::AlreadyInstalled,
            "second install rejected");

        Expect(PostUpscaleRenderHook::Shutdown().Succeeded(), "owned direct shutdown succeeds");
        Expect(g_mock.LiveCallBytes == PostUpscaleRenderHook::ExpectedOriginalCallBytes(), "owned shutdown restores exact bytes");
        Expect(g_mock.CurrentProtection == 0x20 && g_mock.FreeCalls == 0, "direct shutdown restores protection without free");
        Expect(!PostUpscaleRenderHook::IsInstalled() && !PostUpscaleRenderHook::IsRetained(), "direct shutdown leaves no retained chain");
        Expect(!PostUpscaleRenderHook::SetCallbacks(nullptr, nullptr), "registration rejected after terminal shutdown");
        Expect(PostUpscaleRenderHook::Install(OgSupport(), g_mock.MakeOps()).Status == PostUpscaleHookStatus::ShutdownComplete,
            "install rejected after terminal shutdown");
        g_mock.ResetCounters();
        Expect(PostUpscaleRenderHook::Shutdown().Succeeded(), "repeated shutdown succeeds");
        Expect(g_mock.NoOpsInvoked(), "repeated shutdown performs no operations");
    }

    void TestForeignAndIslandInstall()
    {
        ++g_cases;
        g_mock.ResetScenario();
        const std::uintptr_t foreign = g_mock.ModuleBase + 0x5000000ULL;
        Expect(g_mock.SetLiveTarget(foreign), "foreign installation target encodable");
        const auto result = PostUpscaleRenderHook::Install(OgSupport(), g_mock.MakeOps());
        Expect(result.Succeeded(), "validated foreign target installs");
        const auto state = PostUpscaleRenderHook::GetStateSnapshot();
        Expect(state.ForeignOriginal && state.Original == reinterpret_cast<RenderEffectRangeFunction>(foreign),
            "foreign target saved verbatim");
        Expect(state.BranchIsland == reinterpret_cast<void*>(g_mock.BranchAddress), "far detour uses branch island");
        Expect(state.PatchTarget == g_mock.BranchAddress, "call targets island");
        Expect(g_mock.AllocateCalls == 1 && g_mock.BranchWriteCalls == 1 && g_mock.BranchFlushCalls == 1,
            "island allocated/written/flushed once");
        Expect(g_mock.LastBranchBytes == PostUpscaleRenderHook::BuildBranchIsland(
                   reinterpret_cast<std::uintptr_t>(PostUpscaleRenderHook::GetDetour())),
            "island bytes target actual detour");
        Expect(g_mock.OriginalReadyAtPatch, "foreign original ready before call patch");
        Expect(g_mock.FreeCalls == 0, "successful island install owns live allocation");
        Expect(PostUpscaleRenderHook::Shutdown().Succeeded(), "owned island shutdown succeeds");
        Expect(g_mock.FreeCalls == 1 && g_mock.LastFreed == state.BranchIsland, "owned island freed after byte restoration");
        Expect(g_mock.LiveCallBytes[0] == 0xE8
                && PostUpscaleRenderHook::DecodeCallTarget(g_mock.Site(), g_mock.LiveCallBytes) == foreign,
            "foreign original five bytes restored exactly");
    }

    void TestInstallFailureMatrix()
    {
        ++g_cases;
        g_mock.ResetScenario();
        g_mock.FailAllocate = true;
        ExpectCleanFailedInstall(PostUpscaleHookStatus::BranchAllocationFailed, "island allocation failure");
        Expect(g_mock.SiteWriteCalls == 0 && g_mock.ProtectCalls == 0, "allocation failure before site mutation");

        g_mock.ResetScenario();
        g_mock.BranchAddress = g_mock.Site() + 0x80000005ULL;
        ExpectCleanFailedInstall(PostUpscaleHookStatus::BranchOutOfRange, "out-of-range island rejected");
        Expect(g_mock.FreeCalls == 1 && g_mock.BranchWriteCalls == 0, "out-of-range island freed before write");

        g_mock.ResetScenario();
        g_mock.FailBranchWrite = true;
        ExpectCleanFailedInstall(PostUpscaleHookStatus::BranchWriteFailed, "island write failure");
        Expect(g_mock.FreeCalls == 1 && g_mock.ProtectCalls == 0, "island write failure cleanup");

        g_mock.ResetScenario();
        g_mock.FailBranchFlush = true;
        ExpectCleanFailedInstall(PostUpscaleHookStatus::BranchFlushFailed, "island flush failure");
        Expect(g_mock.FreeCalls == 1 && g_mock.ProtectCalls == 0, "island flush failure cleanup");

        g_mock.ResetScenario();
        g_mock.FailProtectCall = 1;
        ExpectCleanFailedInstall(PostUpscaleHookStatus::CallProtectFailed, "call protection failure");
        Expect(g_mock.FreeCalls == 1 && g_mock.SiteWriteCalls == 0, "protection failure frees island before write");

        g_mock.ResetScenario();
        g_mock.FailSiteWriteCall = 1;
        ExpectCleanFailedInstall(PostUpscaleHookStatus::CallWriteFailed, "call write failure rolls back");
        Expect(g_mock.SiteWriteCalls == 2 && g_mock.FreeCalls == 1, "call write failure attempts rollback and frees");

        g_mock.ResetScenario();
        g_mock.FailSiteFlushCall = 1;
        ExpectCleanFailedInstall(PostUpscaleHookStatus::CallFlushFailed, "call flush failure rolls back");
        Expect(g_mock.SiteWriteCalls == 2 && g_mock.FreeCalls == 1, "call flush rollback/free");

        g_mock.ResetScenario();
        g_mock.FailProtectCall = 2;
        ExpectCleanFailedInstall(PostUpscaleHookStatus::CallProtectionRestoreFailed, "post-patch protection restore failure rolls back");
        Expect(g_mock.SiteWriteCalls == 2 && g_mock.FreeCalls == 1, "protection failure rollback/free");

        g_mock.ResetScenario();
        g_mock.FailSiteFlushCall = 1;
        g_mock.FailSiteWriteCall = 2;
        const auto rollback = PostUpscaleRenderHook::Install(OgSupport(), g_mock.MakeOps());
        Expect(rollback.Status == PostUpscaleHookStatus::CallRollbackFailed, "failed rollback reported distinctly");
        Expect(PostUpscaleRenderHook::IsInstalled(), "failed rollback preserves lifetime state");
        Expect(PostUpscaleRenderHook::GetStateSnapshot().BranchIsland != nullptr && g_mock.FreeCalls == 0,
            "failed rollback never frees potentially referenced island");

        g_mock.ResetScenario();
        g_mock.FailBranchWrite = true;
        g_mock.FailFreeCall = 1;
        const auto freeFailure = PostUpscaleRenderHook::Install(OgSupport(), g_mock.MakeOps());
        Expect(freeFailure.Status == PostUpscaleHookStatus::CleanupFreeFailed, "cleanup free failure reported");
        Expect(PostUpscaleRenderHook::GetStateSnapshot().BranchIsland != nullptr, "failed free retains pointer");
        Expect(PostUpscaleRenderHook::Install(OgSupport(), g_mock.MakeOps()).Status == PostUpscaleHookStatus::CleanupRequired,
            "unclean allocation blocks reinstall");
        Expect(PostUpscaleRenderHook::Shutdown().Succeeded(), "shutdown retries failed cleanup free");
        Expect(PostUpscaleRenderHook::GetStateSnapshot().BranchIsland == nullptr, "retry clears island pointer");
    }

    void TestShutdownFailureAndRetry()
    {
        ++g_cases;
        g_mock.ResetScenario();
        Expect(PostUpscaleRenderHook::Install(OgSupport(), g_mock.MakeOps()).Succeeded(), "install for shutdown read failure");
        g_mock.FailRead = true;
        Expect(PostUpscaleRenderHook::Shutdown().Status == PostUpscaleHookStatus::ShutdownReadFailed, "shutdown read failure");
        Expect(PostUpscaleRenderHook::IsInstalled() && g_mock.FreeCalls == 0, "read failure preserves owned state for retry");

        g_mock.ResetScenario();
        Expect(PostUpscaleRenderHook::Install(OgSupport(), g_mock.MakeOps()).Succeeded(), "install for malformed shutdown");
        g_mock.LiveCallBytes[0] = 0;
        Expect(PostUpscaleRenderHook::Shutdown().Status == PostUpscaleHookStatus::ShutdownUnexpectedCallSite,
            "malformed shutdown site rejected without writes");
        Expect(PostUpscaleRenderHook::IsInstalled() && g_mock.SiteWriteCalls == 1 && g_mock.FreeCalls == 0,
            "malformed shutdown preserves state");

        g_mock.ResetScenario();
        Expect(PostUpscaleRenderHook::Install(OgSupport(), g_mock.MakeOps()).Succeeded(), "install for shutdown protect failure");
        g_mock.FailProtectCall = 3;
        Expect(PostUpscaleRenderHook::Shutdown().Status == PostUpscaleHookStatus::ShutdownProtectFailed,
            "shutdown protect failure");
        Expect(PostUpscaleRenderHook::IsInstalled() && g_mock.FreeCalls == 0, "shutdown protect failure retains ownership");

        g_mock.ResetScenario();
        Expect(PostUpscaleRenderHook::Install(OgSupport(), g_mock.MakeOps()).Succeeded(), "install for shutdown write retry");
        g_mock.FailSiteWriteCall = 2;
        Expect(PostUpscaleRenderHook::Shutdown().Status == PostUpscaleHookStatus::ShutdownWriteFailed, "shutdown write failure");
        Expect(PostUpscaleRenderHook::IsInstalled() && g_mock.CurrentProtection == 0x20,
            "write failure retains ownership and restores protection");
        g_mock.FailSiteWriteCall = -1;
        Expect(PostUpscaleRenderHook::Shutdown().Succeeded(), "owned shutdown retries without misclassifying original bytes");
        Expect(g_mock.LiveCallBytes == PostUpscaleRenderHook::ExpectedOriginalCallBytes() && g_mock.FreeCalls == 1,
            "write retry restores and frees");

        g_mock.ResetScenario();
        Expect(PostUpscaleRenderHook::Install(OgSupport(), g_mock.MakeOps()).Succeeded(), "install for shutdown flush retry");
        g_mock.FailSiteFlushCall = 2;
        Expect(PostUpscaleRenderHook::Shutdown().Status == PostUpscaleHookStatus::ShutdownFlushFailed, "shutdown flush failure");
        g_mock.FailSiteFlushCall = -1;
        Expect(PostUpscaleRenderHook::Shutdown().Succeeded(), "flush retry succeeds");
        Expect(g_mock.FreeCalls == 1 && g_mock.LiveCallBytes == PostUpscaleRenderHook::ExpectedOriginalCallBytes(),
            "flush retry cleanup");

        g_mock.ResetScenario();
        Expect(PostUpscaleRenderHook::Install(OgSupport(), g_mock.MakeOps()).Succeeded(), "install for shutdown protection restore failure");
        g_mock.FailProtectCall = 4;
        Expect(PostUpscaleRenderHook::Shutdown().Status == PostUpscaleHookStatus::ShutdownProtectionRestoreFailed,
            "shutdown protection restore failure reported");
        Expect(!PostUpscaleRenderHook::IsInstalled() && g_mock.FreeCalls == 1,
            "restored original bytes no longer retain island after protection failure");

        g_mock.ResetScenario();
        Expect(PostUpscaleRenderHook::Install(OgSupport(), g_mock.MakeOps()).Succeeded(), "install for shutdown free retry");
        g_mock.FailFreeCall = 1;
        Expect(PostUpscaleRenderHook::Shutdown().Status == PostUpscaleHookStatus::ShutdownFreeFailed, "shutdown free failure");
        Expect(!PostUpscaleRenderHook::IsInstalled() && PostUpscaleRenderHook::GetStateSnapshot().BranchIsland != nullptr,
            "free failure retains pointer after call restoration");
        Expect(PostUpscaleRenderHook::Shutdown().Succeeded() && g_mock.FreeCalls == 2,
            "repeated shutdown retries free");
    }

    void TestActualDetourForwardingAndAllocation()
    {
        ++g_cases;
        g_mock.ResetScenario(OriginalSpyBase());
        Expect(PostUpscaleRenderHook::SetCallbacks(&CallbackSpy, &DiagnosticSpy), "register actual detour spies");
        Expect(PostUpscaleRenderHook::Install(OgSupport(), g_mock.MakeOps()).Succeeded(), "install callable original spy");
        const auto state = PostUpscaleRenderHook::GetStateSnapshot();
        Expect(state.Original == &OriginalSpy, "saved original is callable spy");
        const auto detour = PostUpscaleRenderHook::GetDetour();
        auto* const manager = reinterpret_cast<void*>(0x12345678ULL);
        detour(manager, 0, 13, 1, 1);
        Expect(g_original.Calls == 1 && g_callback.Calls == 1, "detour calls callback and original once");
        Expect(g_original.Manager == manager && g_original.First == 0 && g_original.Last == 13
                && g_original.Source == 1 && g_original.Destination == 1,
            "detour forwards native first-call arguments");
        Expect(g_callback.Manager == manager && g_callback.First == 0 && g_callback.Last == 13
                && g_callback.Source == 1 && g_callback.Destination == 1,
            "callback receives identical arguments");
        Expect(g_callbackBeforeOriginalMismatches == 0, "callback runs before original");
        Expect(g_diagnosticCalls == 1 && g_lastDiagnosticEvent == PostUpscaleDiagnosticEvent::FirstInvocation,
            "first diagnostic emitted once");
        Expect(g_lastDiagnosticCaller != 0 && !g_lastCallerIsContinuation, "actual caller address captured");

        g_allocCount = 0;
        g_allocCounting = true;
        for (std::uint32_t i = 0; i < 200; ++i)
        {
            detour(manager, i, i + 1, i + 2, i + 3);
        }
        g_allocCounting = false;
        Expect(g_allocCount == 0, "zero steady-state allocation across 200 detour calls");
        Expect(g_original.Calls == 201 && g_callback.Calls == 201, "every loop call forwards exactly once");
        Expect(g_original.First == 199 && g_original.Last == 200 && g_original.Source == 201 && g_original.Destination == 202,
            "full 32-bit argument sequence preserved");
        Expect(PostUpscaleRenderHook::GetStateSnapshot().DiagnosticCount <= PostUpscaleRenderHook::MaximumDiagnosticCount,
            "diagnostic count bounded");
        Expect(PostUpscaleRenderHook::Shutdown().Succeeded(), "callable spy shutdown");
    }

    void TestChainedShutdownRetainsPassThrough()
    {
        ++g_cases;
        g_mock.ResetScenario(OriginalSpyBase());
        Expect(PostUpscaleRenderHook::SetCallbacks(&CallbackSpy, &DiagnosticSpy), "register chained callback");
        Expect(PostUpscaleRenderHook::Install(OgSupport(), g_mock.MakeOps()).Succeeded(), "install for chained shutdown");
        const auto installedState = PostUpscaleRenderHook::GetStateSnapshot();
        const auto detour = PostUpscaleRenderHook::GetDetour();
        auto* const manager = reinterpret_cast<void*>(0x87654321ULL);
        detour(manager, 15, 21, 1, 7);
        Expect(g_original.Calls == 1 && g_callback.Calls == 1, "pre-shutdown chained call active");

        const auto csWrapper = g_mock.ModuleBase + 0x5000000ULL;
        Expect(g_mock.SetLiveTarget(csWrapper), "simulate later CS outer call patch");
        const auto csBytes = g_mock.LiveCallBytes;
        g_mock.ResetCounters();
        Expect(PostUpscaleRenderHook::Shutdown().Succeeded(), "chained shutdown succeeds");
        Expect(g_mock.LiveCallBytes == csBytes, "later CS bytes preserved exactly");
        Expect(g_mock.NoOpsInvoked() == false && g_mock.ReadCalls == 1 && g_mock.SiteWriteCalls == 0
                && g_mock.ProtectCalls == 0 && g_mock.FreeCalls == 0,
            "chained shutdown only reads live site");
        const auto retained = PostUpscaleRenderHook::GetStateSnapshot();
        Expect(!retained.Installed && retained.Retained && retained.RegistrationClosed && !retained.CallbacksEnabled,
            "chained state retained with callbacks disabled");
        Expect(retained.Original == installedState.Original && retained.PatchTarget == installedState.PatchTarget,
            "retained chain preserves saved target and entry");
        Expect(!PostUpscaleRenderHook::SetCallbacks(nullptr, nullptr), "registration rejected after chained shutdown");

        detour(manager, 0xFFFFFFFFU, 0x80000000U, 0x10203040U, 0x50607080U);
        Expect(g_original.Calls == 2 && g_callback.Calls == 1, "retained detour forwards without stale callback");
        Expect(g_original.First == 0xFFFFFFFFU && g_original.Last == 0x80000000U
                && g_original.Source == 0x10203040U && g_original.Destination == 0x50607080U,
            "retained detour preserves full 32-bit argument bits");
        Expect(PostUpscaleRenderHook::GetStateSnapshot().DisabledInvocationCount == 1,
            "disabled retained invocation counted");
        Expect(g_diagnosticCalls == 1, "retained shutdown suppresses stale diagnostics");
        g_mock.ResetCounters();
        Expect(PostUpscaleRenderHook::Shutdown().Succeeded(), "repeated chained shutdown idempotent");
        Expect(g_mock.NoOpsInvoked(), "repeated chained shutdown performs no operations");
        Expect(g_mock.LiveCallBytes == csBytes, "repeated chained shutdown leaves CS patch intact");
    }
}

int main()
{
    TestConstantsAndBuilders();
    TestAdmissionAndEarlyFailures();
    TestDirectInstallAndOwnedShutdown();
    TestForeignAndIslandInstall();
    TestInstallFailureMatrix();
    TestShutdownFailureAndRetry();
    TestActualDetourForwardingAndAllocation();
    TestChainedShutdownRetainsPassThrough();
    PostUpscaleRenderHook::ResetForTesting();

    std::cout << "PostUpscaleRenderHookTests cases=" << g_cases
              << " checks=" << g_checks
              << " failures=" << g_failures << '\n';
    if (g_failures != 0)
    {
        std::cout << "PostUpscaleRenderHookTests FAILED\n";
        return 1;
    }
    std::cout << "PASS: PostUpscaleRenderHookTests\n";
    return 0;
}
