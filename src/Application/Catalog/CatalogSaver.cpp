#include "CatalogSaver.h"

#include "../../Core/Catalog/CatalogValidator.h"

#include <cwctype>
#include <string>
#include <system_error>
#include <utility>

namespace
{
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
        if (root.empty())
        {
            return false;
        }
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

    std::filesystem::path NormalizeRootPath(
        const StarrySkies::IFileSystem& fileSystem,
        const std::filesystem::path& rootPath)
    {
        auto canonical = fileSystem.Canonical(rootPath);
        if (canonical.HasValue())
        {
            return canonical.Value().Path;
        }
        std::error_code ec;
        auto absolute = std::filesystem::absolute(rootPath, ec);
        return (ec ? rootPath : absolute).lexically_normal();
    }

    StarrySkies::Error MakeSaveError(
        StarrySkies::ErrorCode code,
        const char* message,
        const std::filesystem::path& path)
    {
        StarrySkies::Error error;
        error.Code = code;
        error.Message = message;
        error.Path = path;
        return error;
    }
}

namespace StarrySkies
{
    CatalogSaver::CatalogSaver(
        ICatalogRepository& repository,
        IFileSystem& fileSystem,
        std::vector<ApprovedRoot> approvedRoots) noexcept
        : repository_(&repository)
        , fileSystem_(&fileSystem)
        , approvedRoots_(std::move(approvedRoots))
    {
    }

    Result<SaveReceipt> CatalogSaver::Save(
        const std::filesystem::path& path,
        const Catalog& catalog,
        bool overwrite) const
    {
        const ValidationResult validation = CatalogValidator::Validate(catalog);
        if (!validation.IsValid())
        {
            const ValidationError& first = validation.Errors.front();
            Error error = MakeSaveError(ErrorCode::InvalidArgument, first.Message.c_str(), path);
            error.Field = first.Field;
            return Result<SaveReceipt>::Failure(std::move(error));
        }

        auto locationResult = fileSystem_->Canonical(path);
        if (!locationResult.HasValue())
        {
            Error error = locationResult.Error();
            if (!error.Path.has_value())
            {
                error.Path = path;
            }
            return Result<SaveReceipt>::Failure(std::move(error));
        }
        const std::filesystem::path targetPath = locationResult.Value().Path;

        const ApprovedRoot* matchedRoot = nullptr;
        std::size_t bestLength = 0;
        for (const ApprovedRoot& root : approvedRoots_)
        {
            const auto rootCanonical = NormalizeRootPath(*fileSystem_, root.Path);
            if (!IsPathInsideRoot(targetPath, rootCanonical))
            {
                continue;
            }
            const std::size_t length = rootCanonical.native().size();
            if (matchedRoot == nullptr || length > bestLength)
            {
                matchedRoot = &root;
                bestLength = length;
            }
        }

        const bool allowedRootKind =
            matchedRoot != nullptr &&
            matchedRoot->Kind == FileRootKind::UserCatalog &&
            locationResult.Value().Root == FileRootKind::UserCatalog;
        if (!allowedRootKind)
        {
            return Result<SaveReceipt>::Failure(MakeSaveError(
                ErrorCode::OutsideRoot,
                "Catalogs must be saved under the Starry Skies user catalog directory.",
                targetPath));
        }
        if (matchedRoot->ReadOnly)
        {
            return Result<SaveReceipt>::Failure(MakeSaveError(
                ErrorCode::ReadOnlyRoot,
                "Target catalog root is read-only.",
                targetPath));
        }
        if (fileSystem_->IsDirectory(targetPath))
        {
            return Result<SaveReceipt>::Failure(MakeSaveError(
                ErrorCode::IsDirectory,
                "Target catalog path is a directory.",
                targetPath));
        }

        return repository_->Save(targetPath, catalog, overwrite);
    }
}
