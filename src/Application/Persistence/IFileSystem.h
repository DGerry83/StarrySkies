#pragma once

#include "Result.h"

#include <filesystem>
#include <string>

namespace StarrySkies
{
    enum class FileRootKind
    {
        BuiltIn,
        UserCatalog,
        Settings,
        Log
    };

    struct ApprovedRoot
    {
        std::filesystem::path Path;
        FileRootKind Kind{FileRootKind::UserCatalog};
        bool ReadOnly{false};

        bool operator==(const ApprovedRoot&) const = default;
    };

    struct FileLocation
    {
        FileRootKind Root{FileRootKind::UserCatalog};
        std::filesystem::path Path;
        std::wstring Extension;

        bool operator==(const FileLocation&) const = default;
    };

    class IFileSystem
    {
    public:
        virtual ~IFileSystem() = default;

        virtual bool Exists(const std::filesystem::path& path) const = 0;
        virtual bool IsDirectory(const std::filesystem::path& path) const = 0;
        virtual Result<Unit> CreateDirectories(const std::filesystem::path& path) = 0;
        virtual Result<FileLocation> Canonical(const std::filesystem::path& path) const = 0;
        virtual Result<Unit> DeleteFile(const std::filesystem::path& path) = 0;
    };
}
