#pragma once

#include "GeneratorPresenter.h"

#include <filesystem>
#include <optional>
#include <string>

namespace StarrySkies
{
    class CatalogBrowserPresenter
    {
    public:
        explicit CatalogBrowserPresenter(GeneratorPresenter& shared) noexcept;
        virtual ~CatalogBrowserPresenter() = default;

        CatalogBrowserPresenter(const CatalogBrowserPresenter&) = delete;
        CatalogBrowserPresenter& operator=(const CatalogBrowserPresenter&) = delete;
        CatalogBrowserPresenter(CatalogBrowserPresenter&&) = delete;
        CatalogBrowserPresenter& operator=(CatalogBrowserPresenter&&) = delete;

        const GeneratorViewSnapshot& GetSnapshot() const noexcept;
        std::filesystem::path CurrentRootPath() const noexcept;

        bool SelectRoot(CatalogBrowserRoot root) noexcept;
        bool SelectUserRoot() noexcept;
        bool SelectGameRoot() noexcept;
        bool Refresh() noexcept;

        bool SelectEntry(const std::filesystem::path& path) noexcept;
        bool SetFileName(const std::wstring& fileName) noexcept;

        bool LoadSelected() noexcept;
        bool Load(const std::filesystem::path& path) noexcept;

        bool Save(bool overwriteConfirmed) noexcept;
        bool SaveAs(bool overwriteConfirmed) noexcept;
        bool SaveAs(const std::filesystem::path& fileName, bool overwriteConfirmed) noexcept;

        bool DeleteSelected(bool confirmed) noexcept;
        bool Delete(const std::filesystem::path& path, bool confirmed) noexcept;

        bool Unlock() noexcept;
        bool Lock() noexcept;
        bool SetProtectionUnlocked(bool unlocked) noexcept;

        bool RevertPreview(bool confirmed) noexcept;
        const std::optional<Error>& LastError() const noexcept;

    private:
        GeneratorPresenter* shared_;
    };
}
