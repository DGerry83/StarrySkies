#include "AtomicFileWriter.h"

#include "WindowsFileSystem.h"

#include <limits>
#include <utility>

namespace
{
    StarrySkies::Error MakeWriteError(
        StarrySkies::ErrorCode code,
        const char* message,
        const std::filesystem::path& path,
        DWORD platformCode = 0)
    {
        StarrySkies::Error error;
        error.Code = code;
        error.Message = message;
        error.Path = path;
        if (platformCode != 0)
        {
            error.PlatformCode = static_cast<std::int64_t>(platformCode);
        }
        return error;
    }
}

namespace StarrySkies
{
    AtomicFileWriter::AtomicFileWriter(std::vector<ApprovedRoot> approvedRoots, AtomicFileOps ops)
        : roots_(std::move(approvedRoots))
        , ops_(ops)
    {
    }

    Result<SaveReceipt> AtomicFileWriter::WriteAtomic(
        const std::filesystem::path& path,
        std::span<const std::byte> bytes,
        bool overwrite)
    {
        if (path.empty() || path.filename().empty())
        {
            return Result<SaveReceipt>::Failure(MakeWriteError(
                ErrorCode::InvalidArgument, "Target path must name a file.", path));
        }

        auto confined = detail::ResolveConfinedPath(roots_, path);
        if (!confined)
        {
            return Result<SaveReceipt>::Failure(MakeWriteError(
                ErrorCode::OutsideRoot, "Target is outside approved roots.", path));
        }
        if (!detail::IsWritableRoot(confined->Root))
        {
            return Result<SaveReceipt>::Failure(MakeWriteError(
                ErrorCode::ReadOnlyRoot, "Target is under a read-only root.", path));
        }

        const auto& targetPath = confined->Path;
        const bool targetExists = GetFileAttributesW(targetPath.c_str()) != INVALID_FILE_ATTRIBUTES;
        if (targetExists && !overwrite)
        {
            return Result<SaveReceipt>::Failure(MakeWriteError(
                ErrorCode::OverwriteRefused, "Target exists and overwrite is false.", path));
        }

        const auto directory = targetPath.parent_path();
        const DWORD processId = ::GetCurrentProcessId();
        HANDLE file = INVALID_HANDLE_VALUE;
        std::filesystem::path tempPath;
        DWORD createError = ERROR_SUCCESS;

        for (int attempt = 0; attempt < 64; ++attempt)
        {
            const unsigned long long sequence = tempCounter_.fetch_add(1, std::memory_order_relaxed);
            const std::wstring tempName =
                L"." + targetPath.filename().wstring() + L"." +
                std::to_wstring(processId) + L"." + std::to_wstring(sequence) + L".tmp";
            tempPath = directory / tempName;

            file = ops_.CreateFileW(
                tempPath.c_str(),
                GENERIC_WRITE,
                0,
                nullptr,
                CREATE_NEW,
                FILE_ATTRIBUTE_NORMAL,
                nullptr);
            if (file != INVALID_HANDLE_VALUE)
            {
                break;
            }
            createError = ::GetLastError();
            if (createError != ERROR_FILE_EXISTS && createError != ERROR_ALREADY_EXISTS)
            {
                return Result<SaveReceipt>::Failure(MakeWriteError(
                    ErrorCode::TempCreateFailed, "Failed to create temporary file.", path, createError));
            }
        }

        if (file == INVALID_HANDLE_VALUE)
        {
            return Result<SaveReceipt>::Failure(MakeWriteError(
                ErrorCode::TempCreateFailed, "Failed to create unique temporary file.", path, createError));
        }

        std::uintmax_t totalWritten = 0;
        std::size_t offset = 0;
        while (offset < bytes.size())
        {
            const std::size_t remaining = bytes.size() - offset;
            const DWORD chunk = remaining > static_cast<std::size_t>(std::numeric_limits<DWORD>::max())
                ? std::numeric_limits<DWORD>::max()
                : static_cast<DWORD>(remaining);
            DWORD written = 0;
            if (!ops_.WriteFile(file, bytes.data() + offset, chunk, &written, nullptr) || written == 0)
            {
                const DWORD writeError = ::GetLastError();
                ops_.CloseHandle(file);
                ops_.DeleteFileW(tempPath.c_str());
                return Result<SaveReceipt>::Failure(MakeWriteError(
                    ErrorCode::WriteFailed, "Failed writing temporary file.", path, writeError));
            }
            offset += written;
            totalWritten += written;
        }

        if (!ops_.FlushFileBuffers(file))
        {
            const DWORD flushError = ::GetLastError();
            ops_.CloseHandle(file);
            ops_.DeleteFileW(tempPath.c_str());
            return Result<SaveReceipt>::Failure(MakeWriteError(
                ErrorCode::FlushFailed, "Failed flushing temporary file.", path, flushError));
        }

        if (!ops_.CloseHandle(file))
        {
            const DWORD closeError = ::GetLastError();
            ops_.DeleteFileW(tempPath.c_str());
            return Result<SaveReceipt>::Failure(MakeWriteError(
                ErrorCode::CloseFailed, "Failed closing temporary file.", path, closeError));
        }

        const DWORD moveFlags = MOVEFILE_WRITE_THROUGH | (overwrite ? MOVEFILE_REPLACE_EXISTING : 0);
        if (!ops_.MoveFileExW(tempPath.c_str(), targetPath.c_str(), moveFlags))
        {
            const DWORD moveError = ::GetLastError();
            ops_.DeleteFileW(tempPath.c_str());
            return Result<SaveReceipt>::Failure(MakeWriteError(
                ErrorCode::ReplaceFailed, "Failed replacing target with temporary file.", path, moveError));
        }

        SaveReceipt receipt;
        receipt.Path = targetPath;
        receipt.BytesWritten = totalWritten;
        receipt.Overwritten = overwrite && targetExists;
        return Result<SaveReceipt>::Success(std::move(receipt));
    }
}
