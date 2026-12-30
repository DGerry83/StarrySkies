#include "SettingsService.h"

#include "../../Core/Generation/RecipeValidator.h"
#include "../../Core/Rendering/RenderSettingsValidator.h"

#include <utility>

namespace
{
    constexpr double kDebounceMs = 500.0;
    constexpr int kMinPreviewPanelWidth = 320;
    constexpr int kMaxPreviewPanelWidth = 520;

    bool IsValidScale(int scale) noexcept
    {
        return scale == 100 || scale == 125 || scale == 150 || scale == 200;
    }

    bool IsValidPage(const std::string& page) noexcept
    {
        return page == "page.rendering" || page == "page.catalogs"
            || page == "page.generator" || page == "page.diagnostics";
    }

    bool IsUtf8EncodablePath(const std::filesystem::path& path) noexcept
    {
        try
        {
            const std::u8string u8 = path.u8string();
            return u8.find(char8_t{0}) == std::u8string::npos;
        }
        catch (...)
        {
            return false;
        }
    }

    bool IsValidUi(const StarrySkies::UiState& ui) noexcept
    {
        if (!IsValidScale(ui.Scale))
        {
            return false;
        }
        if (ui.PreviewPanelWidth < kMinPreviewPanelWidth || ui.PreviewPanelWidth > kMaxPreviewPanelWidth)
        {
            return false;
        }
        if (!IsValidPage(ui.CurrentPage))
        {
            return false;
        }
        if (ui.SelectedCatalog.has_value()
            && (ui.SelectedCatalog->empty() || !IsUtf8EncodablePath(*ui.SelectedCatalog)))
        {
            return false;
        }
        return true;
    }

    StarrySkies::Error MakeExceptionError(const char* message, const std::filesystem::path& path)
    {
        StarrySkies::Error error;
        error.Code = StarrySkies::ErrorCode::Unknown;
        error.Message = message;
        if (!path.empty())
        {
            error.Path = path;
        }
        return error;
    }
}

namespace StarrySkies
{
    SettingsService::SettingsService(ISettingsRepository& repository, IClock& clock) noexcept
        : repository_(&repository)
        , clock_(&clock)
    {
    }

    bool SettingsService::Load(const std::filesystem::path& path) noexcept
    {
        const std::lock_guard lock(mutex_);
        try
        {
            path_ = path;
            snapshot_ = SettingsSnapshot{};
            dirty_ = false;
            lastEditMs_ = 0.0;
            warning_.reset();

            Result<SettingsSnapshot> loaded = repository_->Load(path);
            if (loaded.HasValue())
            {
                snapshot_ = std::move(loaded.Value());
                if (snapshot_.Render.BloomMode == BloomMode::Custom
                    || snapshot_.Render.BloomMode == BloomMode::Off)
                {
                    snapshot_.Render.BloomMode = BloomMode::Game;
                    MarkDirty();
                }
                return true;
            }

            if (loaded.Error().Code != ErrorCode::NotFound)
            {
                warning_ = loaded.Error();
            }
            return false;
        }
        catch (...)
        {
            try
            {
                snapshot_ = SettingsSnapshot{};
                dirty_ = false;
                lastEditMs_ = 0.0;
                warning_ = MakeExceptionError("Settings load failed with an exception.", path);
            }
            catch (...)
            {
            }
            return false;
        }
    }

    const SettingsSnapshot& SettingsService::GetSnapshot() const noexcept
    {
        return snapshot_;
    }

    SettingsSnapshot SettingsService::GetSnapshotCopy() const noexcept
    {
        const std::lock_guard lock(mutex_);
        try
        {
            return snapshot_;
        }
        catch (...)
        {
            return SettingsSnapshot{};
        }
    }

    RenderSettings SettingsService::GetRenderSettings() const noexcept
    {
        const std::lock_guard lock(mutex_);
        return snapshot_.Render;
    }

    std::optional<Error> SettingsService::GetLastWarning() const noexcept
    {
        const std::lock_guard lock(mutex_);
        try
        {
            return warning_;
        }
        catch (...)
        {
            return std::nullopt;
        }
    }

    bool SettingsService::UpdateRenderSettings(const RenderSettings& settings) noexcept
    {
        const std::lock_guard lock(mutex_);
        try
        {
            if (RenderSettingsValidator::Validate(settings).HasErrors())
            {
                return false;
            }
        }
        catch (...)
        {
            return false;
        }
        snapshot_.Render = settings;
        MarkDirty();
        return true;
    }

    bool SettingsService::UpdateRecipe(const GenerationRecipe& recipe) noexcept
    {
        const std::lock_guard lock(mutex_);
        try
        {
            if (RecipeValidator::Validate(recipe).HasErrors())
            {
                return false;
            }
            GenerationRecipe candidate = recipe;
            candidate.SchemaVersion = 1;
            candidate.AlgorithmVersion = 1;
            candidate.Settings.AlgorithmVersion = 1;
            snapshot_.Recipe = std::move(candidate);
        }
        catch (...)
        {
            SetExceptionWarning("Settings recipe update failed with an exception.");
            return false;
        }
        MarkDirty();
        return true;
    }

    bool SettingsService::UpdateActiveCatalogPath(const std::filesystem::path& path) noexcept
    {
        const std::lock_guard lock(mutex_);
        if (!IsUtf8EncodablePath(path))
        {
            return false;
        }
        try
        {
            snapshot_.ActiveCatalogPath = path;
        }
        catch (...)
        {
            SetExceptionWarning("Settings active catalog path update failed with an exception.");
            return false;
        }
        MarkDirty();
        return true;
    }

    bool SettingsService::UpdateUiState(const UiState& ui) noexcept
    {
        const std::lock_guard lock(mutex_);
        if (!IsValidUi(ui))
        {
            return false;
        }
        try
        {
            UiState candidate = ui;
            snapshot_.Ui = std::move(candidate);
        }
        catch (...)
        {
            SetExceptionWarning("Settings UI update failed with an exception.");
            return false;
        }
        MarkDirty();
        return true;
    }

    bool SettingsService::SetDetailedGpuDiagnostics(bool enabled) noexcept
    {
        const std::lock_guard lock(mutex_);
        snapshot_.DetailedGpuDiagnostics = enabled;
        MarkDirty();
        return true;
    }

    bool SettingsService::SetDiagnosticLogging(bool enabled) noexcept
    {
        const std::lock_guard lock(mutex_);
        snapshot_.DiagnosticLogging = enabled;
        MarkDirty();
        return true;
    }

    bool SettingsService::ResetDefaults() noexcept
    {
        const std::lock_guard lock(mutex_);
        snapshot_.Render = RenderSettings{};
        MarkDirty();
        return true;
    }

    bool SettingsService::Flush(bool force) noexcept
    {
        const std::lock_guard lock(mutex_);
        if (!dirty_)
        {
            return false;
        }

        if (!force)
        {
            double nowMs = 0.0;
            try
            {
                nowMs = clock_->NowMilliseconds();
            }
            catch (...)
            {
                SetExceptionWarning("Settings clock read failed during flush.");
                return false;
            }
            if (!(nowMs - lastEditMs_ >= kDebounceMs))
            {
                return false;
            }
        }

        try
        {
            Result<SaveReceipt> saved = repository_->Save(path_, snapshot_);
            if (saved.HasError())
            {
                dirty_ = true;
                warning_ = saved.Error();
                return false;
            }
            dirty_ = false;
            warning_.reset();
            return true;
        }
        catch (...)
        {
            dirty_ = true;
            SetExceptionWarning("Settings save failed with an exception.");
            return false;
        }
    }

    const std::optional<Error>& SettingsService::LastWarning() const noexcept
    {
        return warning_;
    }

    void SettingsService::MarkDirty() noexcept
    {
        dirty_ = true;
        try
        {
            lastEditMs_ = clock_->NowMilliseconds();
        }
        catch (...)
        {
            SetExceptionWarning("Settings clock read failed during edit.");
        }
    }

    void SettingsService::SetExceptionWarning(const char* message) noexcept
    {
        try
        {
            warning_ = MakeExceptionError(message, path_);
        }
        catch (...)
        {
        }
    }
}
