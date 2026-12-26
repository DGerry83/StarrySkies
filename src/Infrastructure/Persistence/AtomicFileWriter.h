#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#ifdef DeleteFile
#undef DeleteFile
#endif

#include "Application/Persistence/IAtomicFileWriter.h"
#include "Application/Persistence/IFileSystem.h"

#include <atomic>
#include <vector>

namespace StarrySkies
{
    struct AtomicFileOps
    {
        using CreateFileWFn = decltype(&::CreateFileW);
        using WriteFileFn = decltype(&::WriteFile);
        using FlushFileBuffersFn = decltype(&::FlushFileBuffers);
        using CloseHandleFn = decltype(&::CloseHandle);
        using MoveFileExWFn = decltype(&::MoveFileExW);
        using DeleteFileWFn = decltype(&::DeleteFileW);

        CreateFileWFn CreateFileW{&::CreateFileW};
        WriteFileFn WriteFile{&::WriteFile};
        FlushFileBuffersFn FlushFileBuffers{&::FlushFileBuffers};
        CloseHandleFn CloseHandle{&::CloseHandle};
        MoveFileExWFn MoveFileExW{&::MoveFileExW};
        DeleteFileWFn DeleteFileW{&::DeleteFileW};
    };

    class AtomicFileWriter final : public IAtomicFileWriter
    {
    public:
        explicit AtomicFileWriter(
            std::vector<ApprovedRoot> approvedRoots,
            AtomicFileOps ops = {});

        Result<SaveReceipt> WriteAtomic(
            const std::filesystem::path& path,
            std::span<const std::byte> bytes,
            bool overwrite) override;

    private:
        std::vector<ApprovedRoot> roots_;
        AtomicFileOps ops_;
        std::atomic<unsigned long long> tempCounter_{0};
    };
}
