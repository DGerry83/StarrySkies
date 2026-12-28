#include "Infrastructure/F4SE/StarRenderHook.h"

#include "Infrastructure/F4SE/EngineFrameReader.h"
#include "Infrastructure/F4SE/RuntimeSupport.h"

#include <Windows.h>

#include <cstring>
#include <limits>
#include <type_traits>
#include <utility>

namespace
{
    using StarrySkies::BloomAfterOriginalCallback;
    using StarrySkies::BloomInjectionCallback;
    using StarrySkies::DiagnosticCallback;
    using StarrySkies::DispatchCallback;
    using StarrySkies::FrameCallback;
    using StarrySkies::FrameReaderFunction;
    using StarrySkies::HookRenderThread;
    using StarrySkies::OriginalDispatchFunction;
    using StarrySkies::StarHookMemoryOps;
    using StarrySkies::StarHookResult;
    using StarrySkies::StarHookStatus;
    using StarrySkies::StarRenderHook;

    static_assert(StarRenderHook::PageExecuteReadWrite == PAGE_EXECUTE_READWRITE);
    static_assert(StarRenderHook::OgHookRva + StarRenderHook::EntryPatchSize == StarRenderHook::OgContinuationRva);
    static_assert(0x140000000ULL + StarRenderHook::OgSkyPropertyVtableRva == 0x1430991e8ULL);
    static_assert(StarRenderHook::AeHookRva + StarRenderHook::EntryPatchSize == StarRenderHook::AeContinuationRva);
    static_assert(0x140000000ULL + StarRenderHook::AeSkyPropertyVtableRva == 0x142916440ULL);
    static_assert(StarRenderHook::EntryPatchSize + StarRenderHook::AbsoluteJumpSize == StarRenderHook::TrampolineSize);
    static_assert(sizeof(OriginalDispatchFunction) == sizeof(void*));

    void* DefaultAllocateExecutable(std::size_t size)
    {
        return ::VirtualAlloc(nullptr, size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    }

    bool DefaultFreeMemory(void* address)
    {
        if (address == nullptr)
        {
            return true;
        }
        return ::VirtualFree(address, 0, MEM_RELEASE) != 0;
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
        return reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
    }

    struct HookState
    {
        OriginalDispatchFunction Original = nullptr;
        void* Trampoline = nullptr;
        std::size_t TrampolineSize = 0;
        std::uint8_t* EntryAddress = nullptr;
        std::uint32_t EntryOriginalProtection = 0;
        std::array<std::uint8_t, StarRenderHook::EntryPatchSize> OriginalBytes{};
        StarHookMemoryOps Ops = StarHookMemoryOps::Default();
        bool Installed = false;
        std::uint64_t Sequence = 0;
        std::uint64_t InvocationCount = 0;
        std::uint64_t EligibleCount = 0;
        bool FirstInvocationReported = false;
        bool FirstEligibleReported = false;
        const void* ExpectedPropertyVtable = nullptr;
        DiagnosticCallback DiagnosticSink = nullptr;
        FrameCallback FrameSink = nullptr;
        FrameReaderFunction FrameReaderOverride = nullptr;
        DispatchCallback DispatchSink = nullptr;
        BloomInjectionCallback BloomSink = nullptr;
        BloomAfterOriginalCallback BloomAfterOriginalSink = nullptr;
        HookRenderThread* RenderThread = nullptr;
    };

    HookState g_hookState{};

    void ResetRegisteredRenderThread() noexcept
    {
        if (g_hookState.RenderThread != nullptr)
        {
            g_hookState.RenderThread->Reset();
        }
    }

    void ClearResourceFields() noexcept
    {
        ResetRegisteredRenderThread();
        g_hookState.Original = nullptr;
        g_hookState.Trampoline = nullptr;
        g_hookState.TrampolineSize = 0;
        g_hookState.EntryAddress = nullptr;
        g_hookState.EntryOriginalProtection = 0;
        g_hookState.OriginalBytes = {};
        g_hookState.ExpectedPropertyVtable = nullptr;
        g_hookState.Installed = false;
    }

    bool ReleaseTrampoline(const StarHookMemoryOps& ops) noexcept
    {
        if (g_hookState.Trampoline == nullptr)
        {
            return true;
        }
        const bool freed = ops.FreeMemory(g_hookState.Trampoline);
        if (freed)
        {
            g_hookState.Trampoline = nullptr;
            g_hookState.TrampolineSize = 0;
        }
        return freed;
    }

    StarHookResult CleanupFailedInstall(StarHookStatus status, const StarHookMemoryOps& ops) noexcept
    {
        ResetRegisteredRenderThread();
        g_hookState.Original = nullptr;
        g_hookState.EntryAddress = nullptr;
        g_hookState.Installed = false;
        ReleaseTrampoline(ops);
        if (g_hookState.Trampoline == nullptr)
        {
            ClearResourceFields();
        }
        return StarHookResult{ status };
    }

    bool RollbackEntry(
        void* entry,
        const std::array<std::uint8_t, StarRenderHook::EntryPatchSize>& originalBytes,
        std::uint32_t originalProtection,
        const StarHookMemoryOps& ops) noexcept
    {
        bool ok = true;
        if (!ops.WriteMemory(entry, originalBytes.data(), originalBytes.size()))
        {
            ok = false;
        }
        if (!ops.FlushInstructionCache(entry, originalBytes.size()))
        {
            ok = false;
        }
        std::uint32_t ignored = 0;
        if (!ops.ProtectMemory(entry, originalBytes.size(), originalProtection, ignored))
        {
            ok = false;
        }
        return ok;
    }

    template <class T>
    [[nodiscard]] T ReadAtOffset(const void* base, std::size_t offset) noexcept
    {
        static_assert(std::is_trivially_copyable_v<T>);
        T value{};
        std::memcpy(&value, static_cast<const std::byte*>(base) + offset, sizeof(T));
        return value;
    }

    void IncrementSaturating(std::uint64_t& value) noexcept
    {
        if (value != std::numeric_limits<std::uint64_t>::max())
        {
            ++value;
        }
    }

    StarrySkies::Error MakeHookThreadError(const char* message, const char* field)
    {
        StarrySkies::Error error{};
        error.Code = StarrySkies::ErrorCode::InvalidArgument;
        error.Message = message;
        error.Field = field;
        return error;
    }
}

namespace StarrySkies
{

bool HookRenderThread::IsRenderThread() const noexcept
{
    return ThreadId != 0 && ThreadId == static_cast<std::uint32_t>(::GetCurrentThreadId());
}

Result<Unit> HookRenderThread::Invoke(std::function<Result<Unit>()> task)
{
    if (!task)
    {
        return Result<Unit>::Failure(MakeHookThreadError("Invoke requires a non-null task", "task"));
    }
    if (!IsRenderThread())
    {
        return Result<Unit>::Failure(MakeHookThreadError("Invoke requires the recorded engine render thread", "thread"));
    }
    return task();
}

Unit HookRenderThread::Reject(const Error&)
{
    return Unit{};
}

void HookRenderThread::RecordDispatchThread() noexcept
{
    if (ThreadId == 0)
    {
        ThreadId = static_cast<std::uint32_t>(::GetCurrentThreadId());
    }
}

void HookRenderThread::RecordEligibleDispatchThread() noexcept
{
    ThreadId = static_cast<std::uint32_t>(::GetCurrentThreadId());
}

void HookRenderThread::Reset() noexcept
{
    ThreadId = 0;
}

std::uint32_t HookRenderThread::GetRecordedThreadId() const noexcept
{
    return ThreadId;
}

StarHookMemoryOps StarHookMemoryOps::Default() noexcept
{
    return StarHookMemoryOps{
        &DefaultAllocateExecutable,
        &DefaultFreeMemory,
        &DefaultProtectMemory,
        &DefaultFlushInstructionCache,
        &DefaultReadMemory,
        &DefaultWriteMemory,
        &DefaultModuleBase
    };
}

bool StarHookMemoryOps::IsComplete() const noexcept
{
    return AllocateExecutable != nullptr
        && FreeMemory != nullptr
        && ProtectMemory != nullptr
        && FlushInstructionCache != nullptr
        && ReadMemory != nullptr
        && WriteMemory != nullptr
        && GetModuleBase != nullptr;
}

StarHookMemoryOps StarRenderHook::DefaultMemoryOperations() noexcept
{
    return StarHookMemoryOps::Default();
}

bool StarRenderHook::HasExpectedEntryBytes(const void* entryAddress) noexcept
{
    if (entryAddress == nullptr)
    {
        return false;
    }
    std::array<std::uint8_t, EntryPatchSize> actual{};
    std::memcpy(actual.data(), entryAddress, actual.size());
    return actual == ExpectedEntryBytes();
}

StarRenderPassContext StarRenderHook::BuildPassContext(const void* pass, std::uint64_t frameSequence) noexcept
{
    return BuildPassContext(pass, frameSequence, g_hookState.ExpectedPropertyVtable);
}

StarRenderPassContext StarRenderHook::BuildPassContext(
    const void* pass,
    std::uint64_t frameSequence,
    const void* expectedPropertyVtable) noexcept
{
    StarRenderPassContext context{};
    context.Pass = pass;
    context.FrameSequence = frameSequence;
    if (pass == nullptr)
    {
        return context;
    }

    const auto* bytes = static_cast<const std::byte*>(pass);
    std::memcpy(&context.Shader, bytes + PassShaderOffset, sizeof(context.Shader));
    std::memcpy(&context.Property, bytes + PassPropertyOffset, sizeof(context.Property));
    std::memcpy(&context.Geometry, bytes + PassGeometryOffset, sizeof(context.Geometry));
    if (g_hookState.BloomSink != nullptr && context.Shader != nullptr)
    {
        context.ShaderVtable = ReadAtOffset<const void*>(context.Shader, 0);
    }
    context.Technique = ReadAtOffset<std::uint32_t>(bytes, PassTechniqueOffset);
    if (context.Property != nullptr)
    {
        context.PropertyVtable = ReadAtOffset<const void*>(context.Property, PropertyVptrOffset);
        if (expectedPropertyVtable != nullptr && context.PropertyVtable == expectedPropertyVtable)
        {
            context.IsSkyShaderProperty = true;
            context.SkyObjectType = ReadAtOffset<std::uint32_t>(context.Property, PropertySkyObjectTypeOffset);
        }
    }
    return context;
}

bool StarRenderHook::IsEligiblePass(const StarRenderPassContext& context) noexcept
{
    return context.Pass != nullptr
        && context.Shader != nullptr
        && context.Property != nullptr
        && context.Geometry != nullptr
        && context.IsSkyShaderProperty
        && context.Technique == SkyTechnique
        && context.SkyObjectType == SkyObjectTypeValue;
}

StarHookResult StarRenderHook::Install(const RuntimeSupportResult& support) noexcept
{
    return Install(support, StarHookMemoryOps::Default());
}

StarHookResult StarRenderHook::Install(const RuntimeSupportResult& support, const StarHookMemoryOps& ops) noexcept
{
    if (!support.CanInstallType5Hook())
    {
        return StarHookResult{ StarHookStatus::PermissionDenied };
    }
    if (!ops.IsComplete())
    {
        return StarHookResult{ StarHookStatus::InvalidOperations };
    }
    if (g_hookState.Installed || g_hookState.Trampoline != nullptr)
    {
        return StarHookResult{ StarHookStatus::AlreadyInstalled };
    }
    const std::uintptr_t base = ops.GetModuleBase();
    if (base == 0)
    {
        return StarHookResult{ StarHookStatus::ModuleBaseUnavailable };
    }
    const bool ae = support.Family == RuntimeFamily::AE;
    return InstallImpl(
        support,
        reinterpret_cast<std::uint8_t*>(base + (ae ? AeHookRva : OgHookRva)),
        base + (ae ? AeContinuationRva : OgContinuationRva),
        reinterpret_cast<std::uintptr_t>(&StarRenderHook::DetourEntry),
        ops);
}

StarHookResult StarRenderHook::InstallImpl(
    const RuntimeSupportResult& support,
    std::uint8_t* entryAddress,
    std::uintptr_t continuationAddress,
    std::uintptr_t detourAddress,
    const StarHookMemoryOps& ops) noexcept
{
    if (!support.CanInstallType5Hook())
    {
        return StarHookResult{ StarHookStatus::PermissionDenied };
    }
    if (!ops.IsComplete())
    {
        return StarHookResult{ StarHookStatus::InvalidOperations };
    }
    if (g_hookState.Installed || g_hookState.Trampoline != nullptr)
    {
        return StarHookResult{ StarHookStatus::AlreadyInstalled };
    }
    if (entryAddress == nullptr || detourAddress == 0)
    {
        return StarHookResult{ StarHookStatus::InvalidEntryAddress };
    }

    std::array<std::uint8_t, EntryPatchSize> original{};
    if (!ops.ReadMemory(entryAddress, original.data(), original.size()))
    {
        return StarHookResult{ StarHookStatus::EntryReadFailed };
    }
    const auto expectedEntryBytes = support.Family == RuntimeFamily::AE
        ? ExpectedAeEntryBytes()
        : ExpectedEntryBytes();
    if (original != expectedEntryBytes)
    {
        return StarHookResult{ StarHookStatus::EntryMismatch };
    }

    const auto trampolineBytes = BuildTrampoline(original, continuationAddress);
    void* const trampoline = ops.AllocateExecutable(TrampolineSize);
    if (trampoline == nullptr)
    {
        return StarHookResult{ StarHookStatus::TrampolineAllocationFailed };
    }

    g_hookState.Ops = ops;
    g_hookState.Trampoline = trampoline;
    g_hookState.TrampolineSize = TrampolineSize;
    g_hookState.EntryAddress = entryAddress;

    if (!ops.WriteMemory(trampoline, trampolineBytes.data(), trampolineBytes.size()))
    {
        return CleanupFailedInstall(StarHookStatus::TrampolineWriteFailed, ops);
    }
    if (!ops.FlushInstructionCache(trampoline, trampolineBytes.size()))
    {
        return CleanupFailedInstall(StarHookStatus::TrampolineFlushFailed, ops);
    }

    g_hookState.Original = reinterpret_cast<OriginalDispatchFunction>(trampoline);
    g_hookState.OriginalBytes = original;
    const bool ae = support.Family == RuntimeFamily::AE;
    g_hookState.ExpectedPropertyVtable = reinterpret_cast<const void*>(
        (reinterpret_cast<std::uintptr_t>(entryAddress) - (ae ? AeHookRva : OgHookRva))
        + (ae ? AeSkyPropertyVtableRva : OgSkyPropertyVtableRva));
    g_hookState.Sequence = 0;
    g_hookState.InvocationCount = 0;
    g_hookState.EligibleCount = 0;
    g_hookState.FirstInvocationReported = false;
    g_hookState.FirstEligibleReported = false;
    ResetRegisteredRenderThread();

    std::uint32_t originalProtection = 0;
    if (!ops.ProtectMemory(entryAddress, EntryPatchSize, PageExecuteReadWrite, originalProtection))
    {
        return CleanupFailedInstall(StarHookStatus::EntryProtectFailed, ops);
    }

    g_hookState.EntryOriginalProtection = originalProtection;

    const auto patch = BuildEntryPatch(detourAddress);
    if (!ops.WriteMemory(entryAddress, patch.data(), patch.size()))
    {
        if (!RollbackEntry(entryAddress, original, originalProtection, ops))
        {
            g_hookState.Installed = true;
            return StarHookResult{ StarHookStatus::EntryRollbackFailed };
        }
        return CleanupFailedInstall(StarHookStatus::EntryWriteFailed, ops);
    }

    if (!ops.FlushInstructionCache(entryAddress, EntryPatchSize))
    {
        if (!RollbackEntry(entryAddress, original, originalProtection, ops))
        {
            g_hookState.Installed = true;
            return StarHookResult{ StarHookStatus::EntryRollbackFailed };
        }
        return CleanupFailedInstall(StarHookStatus::EntryFlushFailed, ops);
    }

    std::uint32_t ignoredProtection = 0;
    if (!ops.ProtectMemory(entryAddress, EntryPatchSize, originalProtection, ignoredProtection))
    {
        if (!RollbackEntry(entryAddress, original, originalProtection, ops))
        {
            g_hookState.Installed = true;
            return StarHookResult{ StarHookStatus::EntryRollbackFailed };
        }
        return CleanupFailedInstall(StarHookStatus::EntryProtectionRestoreFailed, ops);
    }

    g_hookState.EntryOriginalProtection = originalProtection;
    g_hookState.Installed = true;
    return StarHookResult{ StarHookStatus::Success };
}

StarHookResult StarRenderHook::Shutdown() noexcept
{
    const auto ops = g_hookState.Ops;
    if (!g_hookState.Installed)
    {
        if (!ReleaseTrampoline(ops))
        {
            return StarHookResult{ StarHookStatus::ShutdownFreeFailed };
        }
        ClearResourceFields();
        return StarHookResult{ StarHookStatus::Success };
    }

    if (!ops.IsComplete() || g_hookState.EntryAddress == nullptr || g_hookState.Original == nullptr)
    {
        return StarHookResult{ StarHookStatus::InvalidOperations };
    }

    auto* const entry = g_hookState.EntryAddress;
    const auto originalBytes = g_hookState.OriginalBytes;
    const std::uint32_t originalProtection = g_hookState.EntryOriginalProtection;
    const std::size_t trampolineSize = g_hookState.TrampolineSize;

    std::uint32_t currentProtection = 0;
    if (!ops.ProtectMemory(entry, EntryPatchSize, PageExecuteReadWrite, currentProtection))
    {
        return StarHookResult{ StarHookStatus::ShutdownProtectFailed };
    }

    if (!ops.WriteMemory(entry, originalBytes.data(), originalBytes.size()))
    {
        std::uint32_t ignored = 0;
        ops.FlushInstructionCache(entry, EntryPatchSize);
        ops.ProtectMemory(entry, EntryPatchSize, originalProtection, ignored);
        return StarHookResult{ StarHookStatus::ShutdownWriteFailed };
    }

    if (!ops.FlushInstructionCache(entry, EntryPatchSize))
    {
        std::uint32_t ignored = 0;
        ops.ProtectMemory(entry, EntryPatchSize, originalProtection, ignored);
        return StarHookResult{ StarHookStatus::ShutdownFlushFailed };
    }

    std::uint32_t restoreOldProtection = 0;
    const bool protectionRestored = ops.ProtectMemory(entry, EntryPatchSize, originalProtection, restoreOldProtection);
    const bool freed = ops.FreeMemory(g_hookState.Trampoline);
    if (freed)
    {
        g_hookState.Trampoline = nullptr;
        g_hookState.TrampolineSize = 0;
    }
    else
    {
        g_hookState.TrampolineSize = trampolineSize;
    }
    g_hookState.Original = nullptr;
    g_hookState.EntryAddress = nullptr;
    g_hookState.Installed = false;
    ResetRegisteredRenderThread();

    if (!protectionRestored)
    {
        return StarHookResult{ StarHookStatus::ShutdownProtectionRestoreFailed };
    }
    if (!freed)
    {
        return StarHookResult{ StarHookStatus::ShutdownFreeFailed };
    }

    ClearResourceFields();
    return StarHookResult{ StarHookStatus::Success };
}

bool StarRenderHook::SetCallbacks(
    DiagnosticCallback diagnostic,
    FrameCallback frameSink,
    FrameReaderFunction frameReaderOverride) noexcept
{
    if (g_hookState.Installed)
    {
        return false;
    }
    g_hookState.DiagnosticSink = diagnostic;
    g_hookState.FrameSink = frameSink;
    g_hookState.FrameReaderOverride = frameReaderOverride;
    return true;
}

bool StarRenderHook::SetExpectedPropertyVtable(const void* expectedPropertyVtable) noexcept
{
    if (g_hookState.Installed)
    {
        return false;
    }
    g_hookState.ExpectedPropertyVtable = expectedPropertyVtable;
    return true;
}

bool StarRenderHook::SetDispatchSink(DispatchCallback dispatchSink) noexcept
{
    if (g_hookState.Installed)
    {
        return false;
    }
    g_hookState.DispatchSink = dispatchSink;
    return true;
}

bool StarRenderHook::SetBloomInjectionSink(BloomInjectionCallback bloomSink) noexcept
{
    if (g_hookState.Installed)
    {
        return false;
    }
    g_hookState.BloomSink = bloomSink;
    return true;
}

bool StarRenderHook::SetBloomAfterOriginalSink(BloomAfterOriginalCallback bloomAfterOriginalSink) noexcept
{
    if (g_hookState.Installed)
    {
        return false;
    }
    g_hookState.BloomAfterOriginalSink = bloomAfterOriginalSink;
    return true;
}

bool StarRenderHook::SetRenderThread(HookRenderThread* renderThread) noexcept
{
    if (g_hookState.Installed)
    {
        return false;
    }
    if (g_hookState.RenderThread != renderThread)
    {
        ResetRegisteredRenderThread();
        if (renderThread != nullptr)
        {
            renderThread->Reset();
        }
        g_hookState.RenderThread = renderThread;
    }
    return true;
}

StarDispatchDisposition StarRenderHook::ProcessPass(void* pass, OriginalDispatchFunction original) noexcept
{
    if (g_hookState.RenderThread != nullptr)
    {
        g_hookState.RenderThread->RecordDispatchThread();
    }

    IncrementSaturating(g_hookState.Sequence);
    IncrementSaturating(g_hookState.InvocationCount);
    const std::uint64_t sequence = g_hookState.Sequence;

    if (!g_hookState.FirstInvocationReported)
    {
        g_hookState.FirstInvocationReported = true;
        if (g_hookState.DiagnosticSink != nullptr)
        {
            g_hookState.DiagnosticSink(HookDiagnosticEvent::FirstInvocation, sequence);
        }
    }

    StarDispatchDisposition disposition = StarDispatchDisposition::RunOriginal;
    const StarRenderPassContext context = BuildPassContext(pass, sequence);
    if (IsEligiblePass(context))
    {
        if (g_hookState.RenderThread != nullptr)
        {
            g_hookState.RenderThread->RecordEligibleDispatchThread();
        }
        IncrementSaturating(g_hookState.EligibleCount);
        if (!g_hookState.FirstEligibleReported)
        {
            g_hookState.FirstEligibleReported = true;
            if (g_hookState.DiagnosticSink != nullptr)
            {
                g_hookState.DiagnosticSink(HookDiagnosticEvent::FirstEligible, sequence);
            }
        }
        if (g_hookState.FrameSink != nullptr || g_hookState.DispatchSink != nullptr)
        {
            const EngineFrame frame = g_hookState.FrameReaderOverride != nullptr
                ? g_hookState.FrameReaderOverride(context)
                : EngineFrameReader::Read(context);
            if (g_hookState.FrameSink != nullptr)
            {
                g_hookState.FrameSink(context, frame);
            }
            if (g_hookState.DispatchSink != nullptr)
            {
                disposition = g_hookState.DispatchSink(context, frame);
            }
        }
    }
    else if (g_hookState.BloomSink != nullptr)
    {
        disposition = g_hookState.BloomSink(context);
    }

    if (disposition != StarDispatchDisposition::Consumed)
    {
        if (original != nullptr)
        {
            original(pass);
        }
        if (g_hookState.BloomAfterOriginalSink != nullptr)
        {
            g_hookState.BloomAfterOriginalSink(context);
        }
        return StarDispatchDisposition::RunOriginal;
    }
    return StarDispatchDisposition::Consumed;
}

bool StarRenderHook::IsInstalled() noexcept
{
    return g_hookState.Installed;
}

StarHookStateSnapshot StarRenderHook::GetStateSnapshot() noexcept
{
    StarHookStateSnapshot snapshot{};
    snapshot.Original = g_hookState.Original;
    snapshot.Trampoline = g_hookState.Trampoline;
    snapshot.TrampolineSize = g_hookState.TrampolineSize;
    snapshot.EntryAddress = g_hookState.EntryAddress;
    snapshot.EntryOriginalProtection = g_hookState.EntryOriginalProtection;
    snapshot.Installed = g_hookState.Installed;
    snapshot.Sequence = g_hookState.Sequence;
    snapshot.InvocationCount = g_hookState.InvocationCount;
    snapshot.EligibleCount = g_hookState.EligibleCount;
    snapshot.FirstInvocationReported = g_hookState.FirstInvocationReported;
    snapshot.FirstEligibleReported = g_hookState.FirstEligibleReported;
    snapshot.ExpectedPropertyVtable = g_hookState.ExpectedPropertyVtable;
    return snapshot;
}

void __fastcall StarRenderHook::DetourEntry(void* pass) noexcept
{
    ProcessPass(pass, g_hookState.Original);
}

}
