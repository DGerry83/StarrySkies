#pragma once

#include "Infrastructure/F4SE/RuntimeSupport.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace StarrySkies
{
    using RenderEffectRangeFunction = void(__fastcall*)(
        void* imageSpaceManager,
        std::uint32_t first,
        std::uint32_t last,
        std::uint32_t sourceTarget,
        std::uint32_t destinationTarget);

    using PostUpscaleCallback = void (*)(
        void* imageSpaceManager,
        std::uint32_t first,
        std::uint32_t last,
        std::uint32_t sourceTarget,
        std::uint32_t destinationTarget) noexcept;

    enum class PostUpscaleDiagnosticEvent : std::uint8_t
    {
        FirstInvocation = 0,
        CallerChanged = 1
    };

    using PostUpscaleDiagnosticCallback = void (*)(
        PostUpscaleDiagnosticEvent event,
        std::uint64_t sequence,
        std::uintptr_t callerAddress,
        bool callerIsContinuation,
        bool callerInEngineText) noexcept;

    struct PostUpscaleHookMemoryOps
    {
        using AllocateNearFn = void* (*)(std::uintptr_t callSite, std::size_t size);
        using FreeFn = bool (*)(void* address);
        using ProtectFn = bool (*)(void* address, std::size_t size, std::uint32_t newProtect, std::uint32_t& oldProtect);
        using FlushFn = bool (*)(const void* address, std::size_t size);
        using ReadFn = bool (*)(const void* source, void* destination, std::size_t size);
        using WriteFn = bool (*)(void* destination, const void* source, std::size_t size);
        using ModuleBaseFn = std::uintptr_t (*)();
        using AddressPredicateFn = bool (*)(std::uintptr_t address);

        AllocateNearFn AllocateExecutableNear = nullptr;
        FreeFn FreeMemory = nullptr;
        ProtectFn ProtectMemory = nullptr;
        FlushFn FlushInstructionCache = nullptr;
        ReadFn ReadMemory = nullptr;
        WriteFn WriteMemory = nullptr;
        ModuleBaseFn GetModuleBase = nullptr;
        AddressPredicateFn IsExecutableAddress = nullptr;
        AddressPredicateFn IsEngineTextAddress = nullptr;

        [[nodiscard]] static PostUpscaleHookMemoryOps Default() noexcept;
        [[nodiscard]] bool IsComplete() const noexcept;
    };

    enum class PostUpscaleHookStatus : std::uint8_t
    {
        Success = 0,
        PermissionDenied,
        ShutdownComplete,
        AlreadyInstalled,
        CleanupRequired,
        InvalidOperations,
        ModuleBaseUnavailable,
        CallReadFailed,
        CallMismatch,
        UnexpectedTarget,
        BranchAllocationFailed,
        BranchOutOfRange,
        BranchWriteFailed,
        BranchFlushFailed,
        CallProtectFailed,
        CallWriteFailed,
        CallFlushFailed,
        CallProtectionRestoreFailed,
        CallRollbackFailed,
        CleanupFreeFailed,
        ShutdownReadFailed,
        ShutdownUnexpectedCallSite,
        ShutdownProtectFailed,
        ShutdownWriteFailed,
        ShutdownFlushFailed,
        ShutdownProtectionRestoreFailed,
        ShutdownFreeFailed
    };

    struct PostUpscaleHookResult
    {
        PostUpscaleHookStatus Status = PostUpscaleHookStatus::Success;

        [[nodiscard]] constexpr bool Succeeded() const noexcept
        {
            return Status == PostUpscaleHookStatus::Success;
        }

        bool operator==(const PostUpscaleHookResult&) const noexcept = default;
    };

    struct PostUpscaleHookStateSnapshot
    {
        RenderEffectRangeFunction Original = nullptr;
        RenderEffectRangeFunction Detour = nullptr;
        std::uint8_t* CallSite = nullptr;
        std::uintptr_t PatchTarget = 0;
        void* BranchIsland = nullptr;
        std::array<std::uint8_t, 5> OriginalBytes{};
        std::uint32_t OriginalProtection = 0;
        bool Installed = false;
        bool Retained = false;
        bool ForeignOriginal = false;
        bool RegistrationClosed = false;
        bool CallbacksEnabled = false;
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

    class PostUpscaleRenderHook final
    {
    public:
        static constexpr std::uintptr_t OgCallSiteRva = 0x28571AF;
        static constexpr std::uintptr_t OgOriginalTargetRva = 0x27D9E70;
        static constexpr std::size_t CallPatchSize = 5;
        static constexpr std::size_t BranchIslandSize = 14;
        static constexpr std::uint32_t PageExecuteReadWrite = 0x40;
        static constexpr std::uint64_t MaximumDiagnosticCount = 4;

        using CallPatch = std::array<std::uint8_t, CallPatchSize>;
        using BranchIsland = std::array<std::uint8_t, BranchIslandSize>;

        [[nodiscard]] static constexpr CallPatch ExpectedOriginalCallBytes() noexcept
        {
            return { 0xE8, 0xBC, 0x2C, 0xF8, 0xFF };
        }

        [[nodiscard]] static PostUpscaleHookMemoryOps DefaultMemoryOperations() noexcept;
        [[nodiscard]] static bool CanEncodeRel32(std::uintptr_t callSite, std::uintptr_t target) noexcept;
        [[nodiscard]] static bool TryBuildCallPatch(
            std::uintptr_t callSite,
            std::uintptr_t target,
            CallPatch& patch) noexcept;
        [[nodiscard]] static BranchIsland BuildBranchIsland(std::uintptr_t detourAddress) noexcept;
        [[nodiscard]] static std::uintptr_t DecodeCallTarget(
            std::uintptr_t callSite,
            const CallPatch& bytes) noexcept;

        [[nodiscard]] static bool SetCallbacks(
            PostUpscaleCallback callback,
            PostUpscaleDiagnosticCallback diagnostic) noexcept;
        [[nodiscard]] static PostUpscaleHookResult Install(const RuntimeSupportResult& support) noexcept;
        [[nodiscard]] static PostUpscaleHookResult Install(
            const RuntimeSupportResult& support,
            const PostUpscaleHookMemoryOps& ops) noexcept;
        [[nodiscard]] static PostUpscaleHookResult Shutdown() noexcept;

        [[nodiscard]] static bool IsInstalled() noexcept;
        [[nodiscard]] static bool IsRetained() noexcept;
        [[nodiscard]] static RenderEffectRangeFunction GetDetour() noexcept;
        [[nodiscard]] static PostUpscaleHookStateSnapshot GetStateSnapshot() noexcept;

#ifdef STARRYSKIES_POST_UPSCALE_TESTING
        static void ResetForTesting() noexcept;
#endif

    private:
        static void __fastcall Detour(
            void* imageSpaceManager,
            std::uint32_t first,
            std::uint32_t last,
            std::uint32_t sourceTarget,
            std::uint32_t destinationTarget) noexcept;
    };
}
