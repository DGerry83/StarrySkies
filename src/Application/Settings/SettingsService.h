#pragma once

#include "ISettingsRepository.h"
#include "../Persistence/IClock.h"

#include <filesystem>
#include <mutex>
#include <optional>

namespace StarrySkies
{
    class SettingsService final
    {
    public:
        SettingsService(ISettingsRepository& repository, IClock& clock) noexcept;
        ~SettingsService() = default;

        SettingsService(const SettingsService&) = delete;
        SettingsService& operator=(const SettingsService&) = delete;
        SettingsService(SettingsService&&) = delete;
        SettingsService& operator=(SettingsService&&) = delete;

        bool Load(const std::filesystem::path& path) noexcept;
        const SettingsSnapshot& GetSnapshot() const noexcept;
        SettingsSnapshot GetSnapshotCopy() const noexcept;
        RenderSettings GetRenderSettings() const noexcept;
        std::optional<Error> GetLastWarning() const noexcept;
        bool UpdateRenderSettings(const RenderSettings& settings) noexcept;
        bool UpdateRecipe(const GenerationRecipe& recipe) noexcept;
        bool UpdateActiveCatalogPath(const std::filesystem::path& path) noexcept;
        bool UpdateUiState(const UiState& ui) noexcept;
        bool SetDetailedGpuDiagnostics(bool enabled) noexcept;
        bool SetDiagnosticLogging(bool enabled) noexcept;
        bool ResetDefaults() noexcept;
        bool Flush(bool force) noexcept;
        const std::optional<Error>& LastWarning() const noexcept;

    private:
        void MarkDirty() noexcept;
        void SetExceptionWarning(const char* message) noexcept;

        mutable std::mutex mutex_;
        ISettingsRepository* repository_;
        IClock* clock_;
        SettingsSnapshot snapshot_{};
        std::filesystem::path path_{};
        std::optional<Error> warning_{};
        bool dirty_{false};
        double lastEditMs_{0.0};
    };
}
