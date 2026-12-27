#include "CatalogBrowserPresenter.h"

namespace StarrySkies
{
    CatalogBrowserPresenter::CatalogBrowserPresenter(GeneratorPresenter& shared) noexcept
        : shared_(&shared)
    {
    }

    const GeneratorViewSnapshot& CatalogBrowserPresenter::GetSnapshot() const noexcept
    {
        return shared_->GetSnapshot();
    }

    std::filesystem::path CatalogBrowserPresenter::CurrentRootPath() const noexcept
    {
        return shared_->CurrentRootPath();
    }

    bool CatalogBrowserPresenter::SelectRoot(CatalogBrowserRoot root) noexcept
    {
        return shared_->SelectRoot(root);
    }

    bool CatalogBrowserPresenter::SelectUserRoot() noexcept
    {
        return shared_->SelectRoot(CatalogBrowserRoot::User);
    }

    bool CatalogBrowserPresenter::SelectGameRoot() noexcept
    {
        return shared_->SelectRoot(CatalogBrowserRoot::Game);
    }

    bool CatalogBrowserPresenter::Refresh() noexcept
    {
        return shared_->Refresh();
    }

    bool CatalogBrowserPresenter::SelectEntry(const std::filesystem::path& path) noexcept
    {
        return shared_->SelectEntry(path);
    }

    bool CatalogBrowserPresenter::SetFileName(const std::wstring& fileName) noexcept
    {
        return shared_->SetFileName(fileName);
    }

    bool CatalogBrowserPresenter::LoadSelected() noexcept
    {
        return shared_->LoadSelected();
    }

    bool CatalogBrowserPresenter::Load(const std::filesystem::path& path) noexcept
    {
        return shared_->LoadCatalog(path);
    }

    bool CatalogBrowserPresenter::Save(bool overwriteConfirmed) noexcept
    {
        return shared_->Save(overwriteConfirmed);
    }

    bool CatalogBrowserPresenter::SaveAs(bool overwriteConfirmed) noexcept
    {
        return shared_->SaveAs(shared_->GetSnapshot().FileName, overwriteConfirmed);
    }

    bool CatalogBrowserPresenter::SaveAs(
        const std::filesystem::path& fileName,
        bool overwriteConfirmed) noexcept
    {
        return shared_->SaveAs(fileName, overwriteConfirmed);
    }

    bool CatalogBrowserPresenter::DeleteSelected(bool confirmed) noexcept
    {
        return shared_->DeleteSelected(confirmed);
    }

    bool CatalogBrowserPresenter::Delete(
        const std::filesystem::path& path,
        bool confirmed) noexcept
    {
        return shared_->Delete(path, confirmed);
    }

    bool CatalogBrowserPresenter::Unlock() noexcept
    {
        return shared_->Unlock();
    }

    bool CatalogBrowserPresenter::Lock() noexcept
    {
        return shared_->Lock();
    }

    bool CatalogBrowserPresenter::SetProtectionUnlocked(bool unlocked) noexcept
    {
        return shared_->SetProtectionUnlocked(unlocked);
    }

    bool CatalogBrowserPresenter::RevertPreview(bool confirmed) noexcept
    {
        return shared_->RevertPreview(confirmed);
    }

    const std::optional<Error>& CatalogBrowserPresenter::LastError() const noexcept
    {
        return shared_->LastError();
    }
}
