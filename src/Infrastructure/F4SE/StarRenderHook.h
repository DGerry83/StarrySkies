#pragma once

#include "Application/Rendering/IRenderThread.h"
#include "Application/Rendering/RenderFrame.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>

namespace StarrySkies
{
    struct RuntimeSupportResult;

    using OriginalDispatchFunction = void(__fastcall*)(void* pass);

    enum class HookDiagnosticEvent : std::uint8_t
    {
        FirstInvocation = 0,
        FirstEligible = 1
    };

    enum class StarDispatchDisposition
    {
        RunOriginal = 0,
        Consumed = 1
    };

    using DiagnosticCallback = void (*)(HookDiagnosticEvent event, std::uint64_t sequence);
    using FrameCallback = void (*)(const StarRenderPassContext& context, const EngineFrame& frame);
    using FrameReaderFunction = EngineFrame (*)(const StarRenderPassContext& context);
    using DispatchCallback = StarDispatchDisposition (*)(const StarRenderPassContext& context, const EngineFrame& frame);
    using BloomInjectionCallback = StarDispatchDisposition (*)(const StarRenderPassContext& context);
    using BloomAfterOriginalCallback = void (*)(const StarRenderPassContext& context);

    struct StarHookMemoryOps
    {
        using AllocateFn = void* (*)(std::size_t size);
        using FreeFn = bool (*)(void* address);
        using ProtectFn = bool (*)(void* address, std::size_t size, std::uint32_t newProtect, std::uint32_t& oldProtect);
        using FlushFn = bool (*)(const void* address, std::size_t size);
        using ReadFn = bool (*)(const void* source, void* destination, std::size_t size);
        using WriteFn = bool (*)(void* destination, const void* source, std::size_t size);
        using ModuleBaseFn = std::uintptr_t (*)();

        AllocateFn AllocateExecutable = nullptr;
        FreeFn FreeMemory = nullptr;
        ProtectFn ProtectMemory = nullptr;
        FlushFn FlushInstructionCache = nullptr;
        ReadFn ReadMemory = nullptr;
        WriteFn WriteMemory = nullptr;
        ModuleBaseFn GetModuleBase = nullptr;

        [[nodiscard]] static StarHookMemoryOps Default() noexcept;
        [[nodiscard]] bool IsComplete() const noexcept;
    };

    enum class StarHookStatus : std::uint8_t
    {
        Success = 0,
        PermissionDenied,
        AlreadyInstalled,
        InvalidOperations,
        ModuleBaseUnavailable,
        InvalidEntryAddress,
        EntryReadFailed,
        EntryMismatch,
        TrampolineAllocationFailed,
        TrampolineWriteFailed,
        TrampolineFlushFailed,
        EntryProtectFailed,
        EntryWriteFailed,
        EntryFlushFailed,
        EntryProtectionRestoreFailed,
        EntryRollbackFailed,
        ShutdownProtectFailed,
        ShutdownWriteFailed,
        ShutdownFlushFailed,
        ShutdownProtectionRestoreFailed,
        ShutdownFreeFailed
    };

    struct StarHookResult
    {
        StarHookStatus Status = StarHookStatus::Success;

        [[nodiscard]] constexpr bool Succeeded() const noexcept
        {
            return Status == StarHookStatus::Success;
        }

        bool operator==(const StarHookResult&) const noexcept = default;
    };

    struct StarHookStateSnapshot
    {
        OriginalDispatchFunction Original = nullptr;
        void* Trampoline = nullptr;
        std::size_t TrampolineSize = 0;
        std::uint8_t* EntryAddress = nullptr;
        std::uint32_t EntryOriginalProtection = 0;
        bool Installed = false;
        std::uint64_t Sequence = 0;
        std::uint64_t InvocationCount = 0;
        std::uint64_t EligibleCount = 0;
        bool FirstInvocationReported = false;
        bool FirstEligibleReported = false;
        const void* ExpectedPropertyVtable = nullptr;
    };

    class HookRenderThread final : public IRenderThread
    {
    public:
        HookRenderThread() noexcept = default;
        ~HookRenderThread() override = default;

        HookRenderThread(const HookRenderThread&) = delete;
        HookRenderThread& operator=(const HookRenderThread&) = delete;
        HookRenderThread(HookRenderThread&&) = delete;
        HookRenderThread& operator=(HookRenderThread&&) = delete;

        bool IsRenderThread() const noexcept override;
        Result<Unit> Invoke(std::function<Result<Unit>()> task) override;
        Unit Reject(const Error& reason) override;

        void RecordDispatchThread() noexcept;
        void RecordEligibleDispatchThread() noexcept;
        void Reset() noexcept;
        [[nodiscard]] std::uint32_t GetRecordedThreadId() const noexcept;

    private:
        std::uint32_t ThreadId = 0;
    };

    class StarRenderHook final
    {
    public:
        static constexpr std::uintptr_t OgHookRva = 0x287ede0;
        static constexpr std::uintptr_t OgContinuationRva = 0x287edef;
        static constexpr std::uintptr_t OgSkyPropertyVtableRva = 0x30991e8;
        static constexpr std::uintptr_t AeHookRva = 0x221f080;
        static constexpr std::uintptr_t AeContinuationRva = 0x221f08f;
        static constexpr std::uintptr_t AeSkyPropertyVtableRva = 0x2916440;
        static constexpr std::size_t EntryPatchSize = 15;
        static constexpr std::size_t AbsoluteJumpSize = 14;
        static constexpr std::size_t TrampolineSize = 29;
        static constexpr std::uint32_t PageExecuteReadWrite = 0x40;

        static constexpr std::size_t PassShaderOffset = 0x08;
        static constexpr std::size_t PassPropertyOffset = 0x10;
        static constexpr std::size_t PassGeometryOffset = 0x18;
        static constexpr std::size_t PassTechniqueOffset = 0x48;
        static constexpr std::size_t PropertyVptrOffset = 0x00;
        static constexpr std::size_t PropertySkyObjectTypeOffset = 0xA8;
        static constexpr std::uint32_t SkyTechnique = 3;
        static constexpr std::uint32_t SkyObjectTypeValue = 5;

        [[nodiscard]] static StarHookMemoryOps DefaultMemoryOperations() noexcept;

        [[nodiscard]] static constexpr std::array<std::uint8_t, EntryPatchSize> ExpectedEntryBytes() noexcept
        {
            return {
                0x40, 0x53, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x58,
                0x48, 0x8B, 0x59, 0x18, 0x4C, 0x8B, 0xF1
            };
        }

        [[nodiscard]] static constexpr std::array<std::uint8_t, EntryPatchSize> ExpectedAeEntryBytes() noexcept
        {
            return {
                0x40, 0x53, 0x55, 0x48, 0x83, 0xEC, 0x58,
                0x48, 0x8B, 0x59, 0x18, 0x48, 0x8B, 0xE9, 0x48
            };
        }

        [[nodiscard]] static bool HasExpectedEntryBytes(const void* entryAddress) noexcept;

        [[nodiscard]] static constexpr std::array<std::uint8_t, EntryPatchSize> BuildEntryPatch(
            std::uintptr_t detourAddress) noexcept
        {
            auto patch = std::array<std::uint8_t, EntryPatchSize>{
                0xFF, 0x25, 0x00, 0x00, 0x00, 0x00, 0, 0, 0, 0, 0, 0, 0, 0, 0x90
            };
            for (std::size_t i = 0; i < sizeof(std::uintptr_t); ++i)
            {
                patch[6 + i] = static_cast<std::uint8_t>((detourAddress >> (8 * i)) & 0xFFU);
            }
            return patch;
        }

        [[nodiscard]] static constexpr std::array<std::uint8_t, TrampolineSize> BuildTrampoline(
            const std::array<std::uint8_t, EntryPatchSize>& originalBytes,
            std::uintptr_t continuationAddress) noexcept
        {
            auto trampoline = std::array<std::uint8_t, TrampolineSize>{};
            for (std::size_t i = 0; i < EntryPatchSize; ++i)
            {
                trampoline[i] = originalBytes[i];
            }
            trampoline[15] = 0xFF;
            trampoline[16] = 0x25;
            for (std::size_t i = 0; i < sizeof(std::uintptr_t); ++i)
            {
                trampoline[21 + i] = static_cast<std::uint8_t>((continuationAddress >> (8 * i)) & 0xFFU);
            }
            return trampoline;
        }

        [[nodiscard]] static StarRenderPassContext BuildPassContext(
            const void* pass,
            std::uint64_t frameSequence) noexcept;

        [[nodiscard]] static StarRenderPassContext BuildPassContext(
            const void* pass,
            std::uint64_t frameSequence,
            const void* expectedPropertyVtable) noexcept;

        [[nodiscard]] static bool IsEligiblePass(const StarRenderPassContext& context) noexcept;

        [[nodiscard]] static StarHookResult Install(const RuntimeSupportResult& support) noexcept;
        [[nodiscard]] static StarHookResult Install(
            const RuntimeSupportResult& support,
            const StarHookMemoryOps& ops) noexcept;
        [[nodiscard]] static StarHookResult Shutdown() noexcept;

        [[nodiscard]] static bool SetCallbacks(
            DiagnosticCallback diagnostic,
            FrameCallback frameSink,
            FrameReaderFunction frameReaderOverride = nullptr) noexcept;

        [[nodiscard]] static bool SetExpectedPropertyVtable(const void* expectedPropertyVtable) noexcept;
        [[nodiscard]] static bool SetDispatchSink(DispatchCallback dispatchSink) noexcept;
        [[nodiscard]] static bool SetBloomInjectionSink(BloomInjectionCallback bloomSink) noexcept;
        [[nodiscard]] static bool SetBloomAfterOriginalSink(BloomAfterOriginalCallback bloomAfterOriginalSink) noexcept;
        [[nodiscard]] static bool SetRenderThread(HookRenderThread* renderThread) noexcept;

        static StarDispatchDisposition ProcessPass(void* pass, OriginalDispatchFunction original) noexcept;

        [[nodiscard]] static bool IsInstalled() noexcept;
        [[nodiscard]] static StarHookStateSnapshot GetStateSnapshot() noexcept;

    private:
        [[nodiscard]] static StarHookResult InstallImpl(
            const RuntimeSupportResult& support,
            std::uint8_t* entryAddress,
            std::uintptr_t continuationAddress,
            std::uintptr_t detourAddress,
            const StarHookMemoryOps& ops) noexcept;

        static void __fastcall DetourEntry(void* pass) noexcept;
    };
}
