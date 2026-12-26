#pragma once

#include "ISettingsRepository.h"
#include "../Persistence/IClock.h"

#include <filesystem>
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
        bool UpdateRenderSettings(const RenderSettings& settings) noexcept;
        bool UpdateUiState(const UiState& ui) noexcept;
        bool SetDetailedGpuDiagnostics(bool enabled) noexcept;
        bool ResetDefaults() noexcept;
        bool Flush(bool force) noexcept;
        const std::optional<Error>& LastWarning() const noexcept;

    private:
        void MarkDirty() noexcept;
        void SetExceptionWarning(const char* message) noexcept;

        ISettingsRepository* repository_;
        IClock* clock_;
        SettingsSnapshot snapshot_{};
        std::filesystem::path path_{};
        std::optional<Error> warning_{};
        bool dirty_{false};
        double lastEditMs_{0.0};
    };
}
