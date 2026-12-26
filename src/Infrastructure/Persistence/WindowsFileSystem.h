#pragma once

#ifdef DeleteFile
#undef DeleteFile
#endif

#include "Application/Persistence/IFileSystem.h"

#include <filesystem>
#include <optional>
#include <vector>

namespace StarrySkies
{
    namespace detail
    {
        struct ConfinedPath
        {
            std::filesystem::path Path;
            ApprovedRoot Root;
        };

        std::optional<std::filesystem::path> CanonicalizePath(const std::filesystem::path& path);
        std::optional<ConfinedPath> ResolveConfinedPath(
            const std::vector<ApprovedRoot>& roots,
            const std::filesystem::path& path);
        bool IsSamePath(const std::filesystem::path& lhs, const std::filesystem::path& rhs);
        bool IsWritableRoot(const ApprovedRoot& root);
    }

    class WindowsFileSystem final : public IFileSystem
    {
    public:
        explicit WindowsFileSystem(std::vector<ApprovedRoot> approvedRoots);

        bool Exists(const std::filesystem::path& path) const override;
        bool IsDirectory(const std::filesystem::path& path) const override;
        Result<Unit> CreateDirectories(const std::filesystem::path& path) override;
        Result<FileLocation> Canonical(const std::filesystem::path& path) const override;
        Result<Unit> DeleteFile(const std::filesystem::path& path) override;

    private:
        std::vector<ApprovedRoot> roots_;
    };
}
