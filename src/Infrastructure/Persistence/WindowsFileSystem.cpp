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

#include "WindowsFileSystem.h"

#include <cwctype>
#include <system_error>
#include <utility>

namespace
{
    std::filesystem::path StripExtendedPrefix(const std::filesystem::path& path)
    {
        std::wstring native = path.wstring();
        const std::wstring uncPrefix = L"\\\\?\\UNC\\";
        const std::wstring extendedPrefix = L"\\\\?\\";
        if (native.rfind(uncPrefix, 0) == 0)
        {
            return std::filesystem::path(L"\\\\" + native.substr(uncPrefix.size()));
        }
        if (native.rfind(extendedPrefix, 0) == 0)
        {
            return std::filesystem::path(native.substr(extendedPrefix.size()));
        }
        return std::filesystem::path(std::move(native));
    }

    std::filesystem::path TrimTrailingSeparators(std::filesystem::path path)
    {
        while (path != path.root_path() && path.has_relative_path() && !path.has_filename())
        {
            const auto parent = path.parent_path();
            if (parent == path || parent.empty())
            {
                break;
            }
            path = parent;
        }
        return path;
    }

    bool EqualsIgnoreCase(const std::wstring& lhs, const std::wstring& rhs)
    {
        if (lhs.size() != rhs.size())
        {
            return false;
        }
        for (std::size_t i = 0; i < lhs.size(); ++i)
        {
            if (std::towlower(lhs[i]) != std::towlower(rhs[i]))
            {
                return false;
            }
        }
        return true;
    }

    bool IsPathInsideRoot(const std::filesystem::path& candidate, const std::filesystem::path& root)
    {
        auto candidateIt = candidate.begin();
        const auto candidateEnd = candidate.end();
        for (auto rootIt = root.begin(); rootIt != root.end(); ++rootIt)
        {
            if (candidateIt == candidateEnd)
            {
                return false;
            }
            if (!EqualsIgnoreCase(candidateIt->wstring(), rootIt->wstring()))
            {
                return false;
            }
            ++candidateIt;
        }
        return true;
    }

    StarrySkies::Error MakePathError(
        StarrySkies::ErrorCode code,
        const std::string& message,
        const std::filesystem::path& path)
    {
        StarrySkies::Error error;
        error.Code = code;
        error.Message = message;
        error.Path = path;
        return error;
    }
}

namespace StarrySkies::detail
{
    std::optional<std::filesystem::path> CanonicalizePath(const std::filesystem::path& path)
    {
        if (path.empty() || path.native().find(L'\0') != std::wstring::npos)
        {
            return std::nullopt;
        }

        std::error_code ec;
        auto absolute = std::filesystem::absolute(path, ec);
        if (ec)
        {
            return std::nullopt;
        }
        absolute = absolute.lexically_normal();

        std::vector<std::filesystem::path> pending;
        auto probe = absolute;
        while (GetFileAttributesW(probe.c_str()) == INVALID_FILE_ATTRIBUTES)
        {
            const auto filename = probe.filename();
            if (filename.empty() || probe == probe.root_path())
            {
                break;
            }
            pending.push_back(filename);
            const auto parent = probe.parent_path();
            if (parent == probe)
            {
                break;
            }
            probe = parent;
        }

        auto canonical = std::filesystem::canonical(probe, ec);
        if (ec)
        {
            return std::nullopt;
        }

        auto combined = StripExtendedPrefix(canonical);
        for (auto it = pending.rbegin(); it != pending.rend(); ++it)
        {
            combined /= *it;
        }
        combined = combined.lexically_normal();
        if (combined.native().find(L'\0') != std::wstring::npos)
        {
            return std::nullopt;
        }
        return TrimTrailingSeparators(combined);
    }

    std::optional<ConfinedPath> ResolveConfinedPath(
        const std::vector<ApprovedRoot>& roots,
        const std::filesystem::path& path)
    {
        auto canonical = CanonicalizePath(path);
        if (!canonical)
        {
            return std::nullopt;
        }

        std::optional<ConfinedPath> best;
        std::size_t bestLength = 0;
        for (const auto& root : roots)
        {
            auto rootCanonical = CanonicalizePath(root.Path);
            if (!rootCanonical)
            {
                continue;
            }
            if (!IsPathInsideRoot(*canonical, *rootCanonical))
            {
                continue;
            }
            const auto length = rootCanonical->native().size();
            if (!best || length > bestLength)
            {
                ApprovedRoot matched = root;
                matched.Path = *rootCanonical;
                best = ConfinedPath{*canonical, std::move(matched)};
                bestLength = length;
            }
        }
        return best;
    }

    bool IsSamePath(const std::filesystem::path& lhs, const std::filesystem::path& rhs)
    {
        auto lhsIt = lhs.begin();
        auto rhsIt = rhs.begin();
        while (lhsIt != lhs.end() && rhsIt != rhs.end())
        {
            if (!EqualsIgnoreCase(lhsIt->wstring(), rhsIt->wstring()))
            {
                return false;
            }
            ++lhsIt;
            ++rhsIt;
        }
        return lhsIt == lhs.end() && rhsIt == rhs.end();
    }

    bool IsWritableRoot(const ApprovedRoot& root)
    {
        return !root.ReadOnly && root.Kind != FileRootKind::BuiltIn;
    }
}

namespace StarrySkies
{
    WindowsFileSystem::WindowsFileSystem(std::vector<ApprovedRoot> approvedRoots)
        : roots_(std::move(approvedRoots))
    {
    }

    bool WindowsFileSystem::Exists(const std::filesystem::path& path) const
    {
        auto confined = detail::ResolveConfinedPath(roots_, path);
        if (!confined)
        {
            return false;
        }
        return GetFileAttributesW(confined->Path.c_str()) != INVALID_FILE_ATTRIBUTES;
    }

    bool WindowsFileSystem::IsDirectory(const std::filesystem::path& path) const
    {
        auto confined = detail::ResolveConfinedPath(roots_, path);
        if (!confined)
        {
            return false;
        }
        const auto attributes = GetFileAttributesW(confined->Path.c_str());
        return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    }

    Result<Unit> WindowsFileSystem::CreateDirectories(const std::filesystem::path& path)
    {
        auto confined = detail::ResolveConfinedPath(roots_, path);
        if (!confined)
        {
            return Result<Unit>::Failure(MakePathError(
                ErrorCode::OutsideRoot, "Directory is outside approved roots.", path));
        }
        if (!detail::IsWritableRoot(confined->Root))
        {
            return Result<Unit>::Failure(MakePathError(
                ErrorCode::ReadOnlyRoot, "Directory is under a read-only root.", path));
        }

        const auto attributes = GetFileAttributesW(confined->Path.c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES)
        {
            if ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
            {
                return Result<Unit>::Success(Unit{});
            }
            return Result<Unit>::Failure(MakePathError(
                ErrorCode::AlreadyExists, "Path exists and is not a directory.", path));
        }

        std::error_code ec;
        const bool created = std::filesystem::create_directories(confined->Path, ec);
        if (created)
        {
            return Result<Unit>::Success(Unit{});
        }
        if (ec)
        {
            ErrorCode code = ErrorCode::Unknown;
            if (ec == std::errc::permission_denied)
            {
                code = ErrorCode::PermissionDenied;
            }
            else if (ec == std::errc::not_a_directory || ec == std::errc::file_exists)
            {
                code = ErrorCode::NotDirectory;
            }
            Error error = MakePathError(code, ec.message(), path);
            error.PlatformCode = ec.value();
            return Result<Unit>::Failure(std::move(error));
        }
        return Result<Unit>::Failure(MakePathError(
            ErrorCode::Unknown, "Directory creation did not complete.", path));
    }

    Result<FileLocation> WindowsFileSystem::Canonical(const std::filesystem::path& path) const
    {
        auto confined = detail::ResolveConfinedPath(roots_, path);
        if (!confined)
        {
            return Result<FileLocation>::Failure(MakePathError(
                ErrorCode::OutsideRoot, "Path is outside approved roots.", path));
        }

        FileLocation location;
        location.Root = confined->Root.Kind;
        location.Path = confined->Path;
        location.Extension = confined->Path.extension().wstring();
        return Result<FileLocation>::Success(std::move(location));
    }

    Result<Unit> WindowsFileSystem::DeleteFile(const std::filesystem::path& path)
    {
        auto confined = detail::ResolveConfinedPath(roots_, path);
        if (!confined)
        {
            return Result<Unit>::Failure(MakePathError(
                ErrorCode::OutsideRoot, "File is outside approved roots.", path));
        }
        if (!detail::IsWritableRoot(confined->Root))
        {
            return Result<Unit>::Failure(MakePathError(
                ErrorCode::ReadOnlyRoot, "File is under a read-only root.", path));
        }

        for (const auto& root : roots_)
        {
            if (detail::IsSamePath(confined->Path, root.Path))
            {
                return Result<Unit>::Failure(MakePathError(
                    ErrorCode::InvalidArgument, "Cannot delete an approved root.", path));
            }
        }

        const auto attributes = GetFileAttributesW(confined->Path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES)
        {
            return Result<Unit>::Failure(MakePathError(
                ErrorCode::NotFound, "File does not exist.", path));
        }
        if ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
        {
            return Result<Unit>::Failure(MakePathError(
                ErrorCode::IsDirectory, "Path is a directory.", path));
        }

        if (!::DeleteFileW(confined->Path.c_str()))
        {
            const auto errorCode = GetLastError();
            Error error = MakePathError(ErrorCode::DeleteFailed, "DeleteFileW failed.", path);
            error.PlatformCode = static_cast<std::int64_t>(errorCode);
            return Result<Unit>::Failure(std::move(error));
        }
        return Result<Unit>::Success(Unit{});
    }
}
