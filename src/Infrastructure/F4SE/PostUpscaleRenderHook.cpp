#include "Infrastructure/F4SE/PostUpscaleRenderHook.h"

#include <Windows.h>
#include <intrin.h>

#include <algorithm>
#include <cstring>
#include <limits>

namespace
{
    using StarrySkies::PostUpscaleCallback;
    using StarrySkies::PostUpscaleDiagnosticCallback;
    using StarrySkies::PostUpscaleDiagnosticEvent;
    using StarrySkies::PostUpscaleHookMemoryOps;
    using StarrySkies::PostUpscaleHookResult;
    using StarrySkies::PostUpscaleHookStatus;
    using StarrySkies::PostUpscaleRenderHook;
    using StarrySkies::RenderEffectRangeFunction;

    static_assert(PostUpscaleRenderHook::PageExecuteReadWrite == PAGE_EXECUTE_READWRITE);
    static_assert(0x140000000ULL + PostUpscaleRenderHook::OgCallSiteRva == 0x1428571AFULL);
    static_assert(0x140000000ULL + PostUpscaleRenderHook::OgOriginalTargetRva == 0x1427D9E70ULL);
    static_assert(sizeof(RenderEffectRangeFunction) == sizeof(void*));

    void* DefaultAllocateExecutableNear(std::uintptr_t callSite, std::size_t size)
    {
        if (size == 0 || callSite > std::numeric_limits<std::uintptr_t>::max() - PostUpscaleRenderHook::CallPatchSize)
        {
            return nullptr;
        }

        constexpr std::uintptr_t range = static_cast<std::uintptr_t>(0x80000000ULL);
        const std::uintptr_t continuation = callSite + PostUpscaleRenderHook::CallPatchSize;
        const std::uintptr_t minimum = continuation > range ? continuation - range : 0;
        const std::uintptr_t maximum = continuation < std::numeric_limits<std::uintptr_t>::max() - range
            ? continuation + range
            : std::numeric_limits<std::uintptr_t>::max();

        SYSTEM_INFO systemInfo{};
        ::GetSystemInfo(&systemInfo);
        const std::uintptr_t granularity = static_cast<std::uintptr_t>(systemInfo.dwAllocationGranularity);
        if (granularity == 0)
        {
            return nullptr;
        }

        std::uintptr_t cursor = minimum;
        while (cursor < maximum)
        {
            MEMORY_BASIC_INFORMATION memoryInfo{};
            if (::VirtualQuery(reinterpret_cast<const void*>(cursor), &memoryInfo, sizeof(memoryInfo)) == 0)
            {
                return nullptr;
            }

            const std::uintptr_t regionBase = reinterpret_cast<std::uintptr_t>(memoryInfo.BaseAddress);
            const std::uintptr_t regionSize = static_cast<std::uintptr_t>(memoryInfo.RegionSize);
            const std::uintptr_t regionEnd = regionBase > std::numeric_limits<std::uintptr_t>::max() - regionSize
                ? std::numeric_limits<std::uintptr_t>::max()
                : regionBase + regionSize;
            if (regionEnd <= cursor)
            {
                return nullptr;
            }

            if (memoryInfo.State == MEM_FREE)
            {
                const std::uintptr_t freeBegin = (std::max)(regionBase, minimum);
                const std::uintptr_t freeEnd = (std::min)(regionEnd, maximum);
                if (freeBegin < freeEnd && freeBegin <= std::numeric_limits<std::uintptr_t>::max() - (granularity - 1))
                {
                    const std::uintptr_t candidate = ((freeBegin + granularity - 1) / granularity) * granularity;
                    if (candidate >= freeBegin && candidate < freeEnd && freeEnd - candidate >= size)
                    {
                        void* const allocated = ::VirtualAlloc(
                            reinterpret_cast<void*>(candidate),
                            size,
                            MEM_RESERVE | MEM_COMMIT,
                            PAGE_EXECUTE_READWRITE);
                        if (allocated != nullptr)
                        {
                            if (PostUpscaleRenderHook::CanEncodeRel32(callSite, reinterpret_cast<std::uintptr_t>(allocated)))
                            {
                                return allocated;
                            }
                            (void)::VirtualFree(allocated, 0, MEM_RELEASE);
                        }
                    }
                }
            }
            cursor = regionEnd;
        }
        return nullptr;
    }

    bool DefaultFreeMemory(void* address)
    {
        return address == nullptr || ::VirtualFree(address, 0, MEM_RELEASE) != 0;
    }

    bool DefaultProtectMemory(void* address, std::size_t size, std::uint32_t newProtect, std::uint32_t& oldProtect)
    {
        DWORD previous = 0;
        if (::VirtualProtect(address, size, static_cast<DWORD>(newProtect), &previous) == 0)
        {
            return false;
        }
        oldProtect = static_cast<std::uint32_t>(previous);
        return true;
    }

    bool DefaultFlushInstructionCache(const void* address, std::size_t size)
    {
        return ::FlushInstructionCache(GetCurrentProcess(), address, size) != 0;
    }

    bool DefaultReadMemory(const void* source, void* destination, std::size_t size)
    {
        if (size != 0 && (source == nullptr || destination == nullptr))
        {
            return false;
        }
        if (size != 0)
        {
            std::memcpy(destination, source, size);
        }
        return true;
    }

    bool DefaultWriteMemory(void* destination, const void* source, std::size_t size)
    {
        if (size != 0 && (source == nullptr || destination == nullptr))
        {
            return false;
        }
        if (size != 0)
        {
            std::memcpy(destination, source, size);
        }
        return true;
    }

    std::uintptr_t DefaultModuleBase()
    {
        return reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    }

    bool DefaultIsExecutableAddress(std::uintptr_t address)
    {
        if (address == 0)
        {
            return false;
        }
        MEMORY_BASIC_INFORMATION memoryInfo{};
        if (::VirtualQuery(reinterpret_cast<const void*>(address), &memoryInfo, sizeof(memoryInfo)) == 0
            || memoryInfo.State != MEM_COMMIT)
        {
            return false;
        }
        switch (static_cast<std::uint32_t>(memoryInfo.Protect) & 0xFFU)
        {
        case PAGE_EXECUTE:
        case PAGE_EXECUTE_READ:
        case PAGE_EXECUTE_READWRITE:
        case PAGE_EXECUTE_WRITECOPY:
            return true;
        default:
            return false;
        }
    }

    bool DefaultIsEngineTextAddress(std::uintptr_t address)
    {
        const auto* const base = reinterpret_cast<const std::uint8_t*>(::GetModuleHandleW(nullptr));
        if (base == nullptr)
        {
            return false;
        }
        const auto* const dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0)
        {
            return false;
        }
        const auto* const nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC)
        {
            return false;
        }
        const auto* section = IMAGE_FIRST_SECTION(nt);
        for (std::uint16_t i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section)
        {
            const std::uintptr_t begin = reinterpret_cast<std::uintptr_t>(base) + section->VirtualAddress;
            const std::uintptr_t size = static_cast<std::uintptr_t>(section->Misc.VirtualSize);
            if (size == 0 || begin > address || address - begin >= size)
            {
                continue;
            }
            constexpr char textName[] = ".text";
            return std::memcmp(section->Name, textName, sizeof(textName) - 1) == 0;
        }
        return false;
    }

    struct HookState
    {
        RenderEffectRangeFunction Original = nullptr;
        std::uint8_t* CallSite = nullptr;
        std::uintptr_t PatchTarget = 0;
        void* BranchIsland = nullptr;
        std::array<std::uint8_t, PostUpscaleRenderHook::CallPatchSize> OriginalBytes{};
        std::uint32_t OriginalProtection = 0;
        PostUpscaleHookMemoryOps Ops = PostUpscaleHookMemoryOps::Default();
        PostUpscaleCallback Callback = nullptr;
        PostUpscaleDiagnosticCallback Diagnostic = nullptr;
        bool Installed = false;
        bool Retained = false;
        bool ForeignOriginal = false;
        bool RegistrationClosed = false;
        bool CallbacksEnabled = false;
        bool OwnedOuterShutdown = false;
        std::uint64_t InvocationCount = 0;
        std::uint64_t CallbackCount = 0;
        std::uint64_t DisabledInvocationCount = 0;
        std::uint64_t DiagnosticCount = 0;
        std::uintptr_t FirstCallerAddress = 0;
        std::uintptr_t LastCallerAddress = 0;
        bool FirstCallerIsContinuation = false;
        bool LastCallerIsContinuation = false;
        bool FirstCallerInEngineText = false;
        bool LastCallerInEngineText = false;
    };

    HookState g_hookState{};

    void IncrementSaturating(std::uint64_t& value) noexcept
    {
        if (value != std::numeric_limits<std::uint64_t>::max())
        {
            ++value;
        }
    }

    void ClearCallFields() noexcept
    {
        g_hookState.Original = nullptr;
        g_hookState.CallSite = nullptr;
        g_hookState.PatchTarget = 0;
        g_hookState.OriginalBytes = {};
        g_hookState.OriginalProtection = 0;
        g_hookState.Installed = false;
        g_hookState.ForeignOriginal = false;
        g_hookState.OwnedOuterShutdown = false;
    }

    bool ReleaseBranchIsland() noexcept
    {
        if (g_hookState.BranchIsland == nullptr)
        {
            return true;
        }
        if (!g_hookState.Ops.FreeMemory || !g_hookState.Ops.FreeMemory(g_hookState.BranchIsland))
        {
            return false;
        }
        g_hookState.BranchIsland = nullptr;
        return true;
    }

    PostUpscaleHookResult CleanupFailedInstall(PostUpscaleHookStatus status) noexcept
    {
        g_hookState.CallbacksEnabled = false;
        ClearCallFields();
        if (!ReleaseBranchIsland())
        {
            return { PostUpscaleHookStatus::CleanupFreeFailed };
        }
        return { status };
    }

    bool RollbackCall(
        void* callSite,
        const std::array<std::uint8_t, PostUpscaleRenderHook::CallPatchSize>& original,
        std::uint32_t originalProtection,
        const PostUpscaleHookMemoryOps& ops) noexcept
    {
        bool succeeded = ops.WriteMemory(callSite, original.data(), original.size());
        if (!ops.FlushInstructionCache(callSite, original.size()))
        {
            succeeded = false;
        }
        std::uint32_t ignored = 0;
        if (!ops.ProtectMemory(callSite, original.size(), originalProtection, ignored))
        {
            succeeded = false;
        }
        return succeeded;
    }

    PostUpscaleHookResult RollbackFailedInstall(PostUpscaleHookStatus status) noexcept
    {
        if (!RollbackCall(
                g_hookState.CallSite,
                g_hookState.OriginalBytes,
                g_hookState.OriginalProtection,
                g_hookState.Ops))
        {
            g_hookState.Installed = true;
            g_hookState.OwnedOuterShutdown = true;
            return { PostUpscaleHookStatus::CallRollbackFailed };
        }
        return CleanupFailedInstall(status);
    }
}

namespace StarrySkies
{
    PostUpscaleHookMemoryOps PostUpscaleHookMemoryOps::Default() noexcept
    {
        return {
            &DefaultAllocateExecutableNear,
            &DefaultFreeMemory,
            &DefaultProtectMemory,
            &DefaultFlushInstructionCache,
            &DefaultReadMemory,
            &DefaultWriteMemory,
            &DefaultModuleBase,
            &DefaultIsExecutableAddress,
            &DefaultIsEngineTextAddress
        };
    }

    bool PostUpscaleHookMemoryOps::IsComplete() const noexcept
    {
        return AllocateExecutableNear != nullptr
            && FreeMemory != nullptr
            && ProtectMemory != nullptr
            && FlushInstructionCache != nullptr
            && ReadMemory != nullptr
            && WriteMemory != nullptr
            && GetModuleBase != nullptr
            && IsExecutableAddress != nullptr
            && IsEngineTextAddress != nullptr;
    }

    PostUpscaleHookMemoryOps PostUpscaleRenderHook::DefaultMemoryOperations() noexcept
    {
        return PostUpscaleHookMemoryOps::Default();
    }

    bool PostUpscaleRenderHook::CanEncodeRel32(std::uintptr_t callSite, std::uintptr_t target) noexcept
    {
        if (callSite > std::numeric_limits<std::uintptr_t>::max() - CallPatchSize
            || callSite + CallPatchSize > static_cast<std::uintptr_t>(std::numeric_limits<std::int64_t>::max())
            || target > static_cast<std::uintptr_t>(std::numeric_limits<std::int64_t>::max()))
        {
            return false;
        }
        const auto continuation = static_cast<std::int64_t>(callSite + CallPatchSize);
        const auto displacement = static_cast<std::int64_t>(target) - continuation;
        return displacement >= std::numeric_limits<std::int32_t>::min()
            && displacement <= std::numeric_limits<std::int32_t>::max();
    }

    bool PostUpscaleRenderHook::TryBuildCallPatch(
        std::uintptr_t callSite,
        std::uintptr_t target,
        CallPatch& patch) noexcept
    {
        patch = {};
        if (!CanEncodeRel32(callSite, target))
        {
            return false;
        }
        const auto continuation = static_cast<std::int64_t>(callSite + CallPatchSize);
        const auto displacement = static_cast<std::int32_t>(static_cast<std::int64_t>(target) - continuation);
        const auto encoded = static_cast<std::uint32_t>(displacement);
        patch[0] = 0xE8;
        for (std::size_t i = 0; i < sizeof(encoded); ++i)
        {
            patch[1 + i] = static_cast<std::uint8_t>((encoded >> (8 * i)) & 0xFFU);
        }
        return true;
    }

    PostUpscaleRenderHook::BranchIsland PostUpscaleRenderHook::BuildBranchIsland(std::uintptr_t detourAddress) noexcept
    {
        BranchIsland island{ 0xFF, 0x25, 0x00, 0x00, 0x00, 0x00 };
        for (std::size_t i = 0; i < sizeof(detourAddress); ++i)
        {
            island[6 + i] = static_cast<std::uint8_t>((detourAddress >> (8 * i)) & 0xFFU);
        }
        return island;
    }

    std::uintptr_t PostUpscaleRenderHook::DecodeCallTarget(
        std::uintptr_t callSite,
        const CallPatch& bytes) noexcept
    {
        if (callSite > std::numeric_limits<std::uintptr_t>::max() - CallPatchSize || bytes[0] != 0xE8)
        {
            return 0;
        }
        const std::uint32_t encoded = static_cast<std::uint32_t>(bytes[1])
            | (static_cast<std::uint32_t>(bytes[2]) << 8)
            | (static_cast<std::uint32_t>(bytes[3]) << 16)
            | (static_cast<std::uint32_t>(bytes[4]) << 24);
        const auto displacement = static_cast<std::int32_t>(encoded);
        const auto continuation = static_cast<std::int64_t>(callSite + CallPatchSize);
        return static_cast<std::uintptr_t>(continuation + static_cast<std::int64_t>(displacement));
    }

    bool PostUpscaleRenderHook::SetCallbacks(
        PostUpscaleCallback callback,
        PostUpscaleDiagnosticCallback diagnostic) noexcept
    {
        if (g_hookState.Installed || g_hookState.Retained || g_hookState.RegistrationClosed)
        {
            return false;
        }
        g_hookState.Callback = callback;
        g_hookState.Diagnostic = diagnostic;
        return true;
    }

    PostUpscaleHookResult PostUpscaleRenderHook::Install(const RuntimeSupportResult& support) noexcept
    {
        return Install(support, PostUpscaleHookMemoryOps::Default());
    }

    PostUpscaleHookResult PostUpscaleRenderHook::Install(
        const RuntimeSupportResult& support,
        const PostUpscaleHookMemoryOps& ops) noexcept
    {
        if (!support.CanInstallPostUpscaleHook())
        {
            return { PostUpscaleHookStatus::PermissionDenied };
        }
        if (g_hookState.RegistrationClosed)
        {
            return { PostUpscaleHookStatus::ShutdownComplete };
        }
        if (g_hookState.Installed || g_hookState.Retained)
        {
            return { PostUpscaleHookStatus::AlreadyInstalled };
        }
        if (g_hookState.BranchIsland != nullptr)
        {
            return { PostUpscaleHookStatus::CleanupRequired };
        }
        if (!ops.IsComplete())
        {
            return { PostUpscaleHookStatus::InvalidOperations };
        }
        const std::uintptr_t base = ops.GetModuleBase();
        if (base == 0)
        {
            return { PostUpscaleHookStatus::ModuleBaseUnavailable };
        }
        auto* const callSite = reinterpret_cast<std::uint8_t*>(base + OgCallSiteRva);

        CallPatch original{};
        if (!ops.ReadMemory(callSite, original.data(), original.size()))
        {
            return { PostUpscaleHookStatus::CallReadFailed };
        }
        if (original[0] != 0xE8)
        {
            return { PostUpscaleHookStatus::CallMismatch };
        }
        const std::uintptr_t originalTarget = DecodeCallTarget(base + OgCallSiteRva, original);
        if (originalTarget == 0)
        {
            return { PostUpscaleHookStatus::CallMismatch };
        }
        const std::uintptr_t expectedTarget = base + OgOriginalTargetRva;
        const bool foreign = originalTarget != expectedTarget;
        if ((!foreign && original != ExpectedOriginalCallBytes())
            || (foreign && (ops.IsEngineTextAddress(originalTarget) || !ops.IsExecutableAddress(originalTarget))))
        {
            return { foreign ? PostUpscaleHookStatus::UnexpectedTarget : PostUpscaleHookStatus::CallMismatch };
        }

        g_hookState.Ops = ops;
        g_hookState.Original = reinterpret_cast<RenderEffectRangeFunction>(originalTarget);
        g_hookState.CallSite = callSite;
        g_hookState.OriginalBytes = original;
        g_hookState.ForeignOriginal = foreign;
        g_hookState.InvocationCount = 0;
        g_hookState.CallbackCount = 0;
        g_hookState.DisabledInvocationCount = 0;
        g_hookState.DiagnosticCount = 0;
        g_hookState.FirstCallerAddress = 0;
        g_hookState.LastCallerAddress = 0;
        g_hookState.CallbacksEnabled = false;

        const std::uintptr_t detour = reinterpret_cast<std::uintptr_t>(&PostUpscaleRenderHook::Detour);
        std::uintptr_t patchTarget = detour;
        if (!CanEncodeRel32(base + OgCallSiteRva, detour))
        {
            void* const island = ops.AllocateExecutableNear(base + OgCallSiteRva, BranchIslandSize);
            if (island == nullptr)
            {
                ClearCallFields();
                return { PostUpscaleHookStatus::BranchAllocationFailed };
            }
            g_hookState.BranchIsland = island;
            if (!CanEncodeRel32(base + OgCallSiteRva, reinterpret_cast<std::uintptr_t>(island)))
            {
                return CleanupFailedInstall(PostUpscaleHookStatus::BranchOutOfRange);
            }
            const auto islandBytes = BuildBranchIsland(detour);
            if (!ops.WriteMemory(island, islandBytes.data(), islandBytes.size()))
            {
                return CleanupFailedInstall(PostUpscaleHookStatus::BranchWriteFailed);
            }
            if (!ops.FlushInstructionCache(island, islandBytes.size()))
            {
                return CleanupFailedInstall(PostUpscaleHookStatus::BranchFlushFailed);
            }
            patchTarget = reinterpret_cast<std::uintptr_t>(island);
        }
        g_hookState.PatchTarget = patchTarget;

        std::uint32_t originalProtection = 0;
        if (!ops.ProtectMemory(callSite, CallPatchSize, PageExecuteReadWrite, originalProtection))
        {
            return CleanupFailedInstall(PostUpscaleHookStatus::CallProtectFailed);
        }
        g_hookState.OriginalProtection = originalProtection;

        CallPatch patch{};
        if (!TryBuildCallPatch(base + OgCallSiteRva, patchTarget, patch))
        {
            std::uint32_t ignored = 0;
            (void)ops.ProtectMemory(callSite, CallPatchSize, originalProtection, ignored);
            return CleanupFailedInstall(PostUpscaleHookStatus::BranchOutOfRange);
        }
        g_hookState.CallbacksEnabled = true;
        if (!ops.WriteMemory(callSite, patch.data(), patch.size()))
        {
            return RollbackFailedInstall(PostUpscaleHookStatus::CallWriteFailed);
        }
        if (!ops.FlushInstructionCache(callSite, patch.size()))
        {
            return RollbackFailedInstall(PostUpscaleHookStatus::CallFlushFailed);
        }
        std::uint32_t ignoredProtection = 0;
        if (!ops.ProtectMemory(callSite, CallPatchSize, originalProtection, ignoredProtection))
        {
            return RollbackFailedInstall(PostUpscaleHookStatus::CallProtectionRestoreFailed);
        }

        g_hookState.Installed = true;
        g_hookState.OwnedOuterShutdown = false;
        return { PostUpscaleHookStatus::Success };
    }

    PostUpscaleHookResult PostUpscaleRenderHook::Shutdown() noexcept
    {
        g_hookState.RegistrationClosed = true;
        g_hookState.CallbacksEnabled = false;
        g_hookState.Callback = nullptr;
        g_hookState.Diagnostic = nullptr;

        if (g_hookState.Retained)
        {
            return { PostUpscaleHookStatus::Success };
        }
        if (!g_hookState.Installed)
        {
            ClearCallFields();
            return ReleaseBranchIsland()
                ? PostUpscaleHookResult{ PostUpscaleHookStatus::Success }
                : PostUpscaleHookResult{ PostUpscaleHookStatus::ShutdownFreeFailed };
        }
        if (g_hookState.CallSite == nullptr || g_hookState.Original == nullptr || !g_hookState.Ops.IsComplete())
        {
            return { PostUpscaleHookStatus::InvalidOperations };
        }

        const auto ops = g_hookState.Ops;
        auto* const callSite = g_hookState.CallSite;
        if (!g_hookState.OwnedOuterShutdown)
        {
            CallPatch live{};
            if (!ops.ReadMemory(callSite, live.data(), live.size()))
            {
                return { PostUpscaleHookStatus::ShutdownReadFailed };
            }
            if (live[0] != 0xE8)
            {
                return { PostUpscaleHookStatus::ShutdownUnexpectedCallSite };
            }
            const std::uintptr_t liveTarget = DecodeCallTarget(reinterpret_cast<std::uintptr_t>(callSite), live);
            if (liveTarget != g_hookState.PatchTarget)
            {
                g_hookState.Installed = false;
                g_hookState.Retained = true;
                return { PostUpscaleHookStatus::Success };
            }
            g_hookState.OwnedOuterShutdown = true;
        }

        std::uint32_t currentProtection = 0;
        if (!ops.ProtectMemory(callSite, CallPatchSize, PageExecuteReadWrite, currentProtection))
        {
            return { PostUpscaleHookStatus::ShutdownProtectFailed };
        }
        if (!ops.WriteMemory(callSite, g_hookState.OriginalBytes.data(), CallPatchSize))
        {
            std::uint32_t ignored = 0;
            (void)ops.FlushInstructionCache(callSite, CallPatchSize);
            (void)ops.ProtectMemory(callSite, CallPatchSize, g_hookState.OriginalProtection, ignored);
            return { PostUpscaleHookStatus::ShutdownWriteFailed };
        }
        if (!ops.FlushInstructionCache(callSite, CallPatchSize))
        {
            std::uint32_t ignored = 0;
            (void)ops.ProtectMemory(callSite, CallPatchSize, g_hookState.OriginalProtection, ignored);
            return { PostUpscaleHookStatus::ShutdownFlushFailed };
        }
        std::uint32_t restoredProtection = 0;
        const bool protectionRestored = ops.ProtectMemory(
            callSite,
            CallPatchSize,
            g_hookState.OriginalProtection,
            restoredProtection);

        ClearCallFields();
        const bool freed = ReleaseBranchIsland();
        if (!protectionRestored)
        {
            return { PostUpscaleHookStatus::ShutdownProtectionRestoreFailed };
        }
        return freed
            ? PostUpscaleHookResult{ PostUpscaleHookStatus::Success }
            : PostUpscaleHookResult{ PostUpscaleHookStatus::ShutdownFreeFailed };
    }

    bool PostUpscaleRenderHook::IsInstalled() noexcept
    {
        return g_hookState.Installed;
    }

    bool PostUpscaleRenderHook::IsRetained() noexcept
    {
        return g_hookState.Retained;
    }

    RenderEffectRangeFunction PostUpscaleRenderHook::GetDetour() noexcept
    {
        return &PostUpscaleRenderHook::Detour;
    }

    PostUpscaleHookStateSnapshot PostUpscaleRenderHook::GetStateSnapshot() noexcept
    {
        PostUpscaleHookStateSnapshot snapshot{};
        snapshot.Original = g_hookState.Original;
        snapshot.Detour = &PostUpscaleRenderHook::Detour;
        snapshot.CallSite = g_hookState.CallSite;
        snapshot.PatchTarget = g_hookState.PatchTarget;
        snapshot.BranchIsland = g_hookState.BranchIsland;
        snapshot.OriginalBytes = g_hookState.OriginalBytes;
        snapshot.OriginalProtection = g_hookState.OriginalProtection;
        snapshot.Installed = g_hookState.Installed;
        snapshot.Retained = g_hookState.Retained;
        snapshot.ForeignOriginal = g_hookState.ForeignOriginal;
        snapshot.RegistrationClosed = g_hookState.RegistrationClosed;
        snapshot.CallbacksEnabled = g_hookState.CallbacksEnabled;
        snapshot.InvocationCount = g_hookState.InvocationCount;
        snapshot.CallbackCount = g_hookState.CallbackCount;
        snapshot.DisabledInvocationCount = g_hookState.DisabledInvocationCount;
        snapshot.DiagnosticCount = g_hookState.DiagnosticCount;
        snapshot.FirstCallerAddress = g_hookState.FirstCallerAddress;
        snapshot.LastCallerAddress = g_hookState.LastCallerAddress;
        snapshot.FirstCallerIsContinuation = g_hookState.FirstCallerIsContinuation;
        snapshot.LastCallerIsContinuation = g_hookState.LastCallerIsContinuation;
        snapshot.FirstCallerInEngineText = g_hookState.FirstCallerInEngineText;
        snapshot.LastCallerInEngineText = g_hookState.LastCallerInEngineText;
        return snapshot;
    }

    void __fastcall PostUpscaleRenderHook::Detour(
        void* imageSpaceManager,
        std::uint32_t first,
        std::uint32_t last,
        std::uint32_t sourceTarget,
        std::uint32_t destinationTarget) noexcept
    {
        IncrementSaturating(g_hookState.InvocationCount);
        const auto original = g_hookState.Original;
        if (!g_hookState.CallbacksEnabled)
        {
            IncrementSaturating(g_hookState.DisabledInvocationCount);
            if (original != nullptr)
            {
                original(imageSpaceManager, first, last, sourceTarget, destinationTarget);
            }
            return;
        }

        const std::uintptr_t caller = reinterpret_cast<std::uintptr_t>(_ReturnAddress());
        if (g_hookState.DiagnosticCount < MaximumDiagnosticCount
            && (g_hookState.DiagnosticCount == 0 || caller != g_hookState.LastCallerAddress))
        {
            const bool isContinuation = g_hookState.CallSite != nullptr
                && caller == reinterpret_cast<std::uintptr_t>(g_hookState.CallSite) + CallPatchSize;
            const bool inEngineText = g_hookState.Ops.IsEngineTextAddress != nullptr
                && g_hookState.Ops.IsEngineTextAddress(caller);
            const auto event = g_hookState.DiagnosticCount == 0
                ? PostUpscaleDiagnosticEvent::FirstInvocation
                : PostUpscaleDiagnosticEvent::CallerChanged;
            if (g_hookState.FirstCallerAddress == 0)
            {
                g_hookState.FirstCallerAddress = caller;
                g_hookState.FirstCallerIsContinuation = isContinuation;
                g_hookState.FirstCallerInEngineText = inEngineText;
            }
            g_hookState.LastCallerAddress = caller;
            g_hookState.LastCallerIsContinuation = isContinuation;
            g_hookState.LastCallerInEngineText = inEngineText;
            ++g_hookState.DiagnosticCount;
            if (g_hookState.Diagnostic != nullptr)
            {
                g_hookState.Diagnostic(event, g_hookState.InvocationCount, caller, isContinuation, inEngineText);
            }
        }
        if (g_hookState.Callback != nullptr)
        {
            IncrementSaturating(g_hookState.CallbackCount);
            g_hookState.Callback(imageSpaceManager, first, last, sourceTarget, destinationTarget);
        }
        if (original != nullptr)
        {
            original(imageSpaceManager, first, last, sourceTarget, destinationTarget);
        }
    }

#ifdef STARRYSKIES_POST_UPSCALE_TESTING
    void PostUpscaleRenderHook::ResetForTesting() noexcept
    {
        if (g_hookState.BranchIsland != nullptr && g_hookState.Ops.FreeMemory != nullptr)
        {
            (void)g_hookState.Ops.FreeMemory(g_hookState.BranchIsland);
        }
        g_hookState = HookState{};
    }
#endif
}
