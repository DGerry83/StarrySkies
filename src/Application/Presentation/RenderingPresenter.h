#pragma once

#include "IErrorPresenter.h"
#include "../Settings/SettingsService.h"

#include <filesystem>
#include <functional>
#include <optional>

namespace StarrySkies
{
    class RenderingPresenter final
    {
    public:
        using PublishCallback = std::function<Result<Unit>(const RenderSettings&)>;
        using CaptureCallback = std::function<Result<std::filesystem::path>()>;
        using DiagnosticLoggingCallback = std::function<void(bool)>;

        static constexpr float kMinExposure = -2.0F;
        static constexpr float kMaxExposure = 8.0F;
        static constexpr float kMinAngularSigma = 1.0F;
        static constexpr float kMaxAngularSigma = 2.0F;
        static constexpr float kMinLegacyPixelSigma = 0.5F;
        static constexpr float kMaxLegacyPixelSigma = 4.0F;

        RenderingPresenter(
            SettingsService& settings,
            PublishCallback publish,
            IErrorPresenter* errorPresenter = nullptr,
            CaptureCallback capture = nullptr,
            DiagnosticLoggingCallback diagnosticLogging = nullptr);
        ~RenderingPresenter() = default;

        RenderingPresenter(const RenderingPresenter&) = delete;
        RenderingPresenter& operator=(const RenderingPresenter&) = delete;
        RenderingPresenter(RenderingPresenter&&) = delete;
        RenderingPresenter& operator=(RenderingPresenter&&) = delete;

        RenderSettings GetRenderSettings() const noexcept;
        SettingsSnapshot GetSnapshot() const noexcept;
        float GetExposure() const noexcept;
        StarSizeMode GetSizeMode() const noexcept;
        float GetAngularSigma() const noexcept;
        float GetLegacyPixelSigma() const noexcept;
        BloomQuality GetBloomQuality() const noexcept;
        bool IsDiagnosticLoggingEnabled() const noexcept;

        bool AngularSigmaEnabled() const noexcept;
        bool LegacySigmaEnabled() const noexcept;

        bool SetExposure(float value) noexcept;
        bool SetSizeMode(StarSizeMode mode) noexcept;
        bool SetAngularSigma(float value) noexcept;
        bool SetLegacyPixelSigma(float value) noexcept;
        bool SetBloomQuality(BloomQuality quality) noexcept;
        bool SetDiagnosticLogging(bool enabled) noexcept;
        bool ResetDefaults() noexcept;
        bool CaptureAlignmentReference() noexcept;

        const std::optional<Error>& LastError() const noexcept;
        std::optional<Error> LastWarning() const noexcept;

    private:
        class MutationScope final
        {
        public:
            explicit MutationScope(bool& flag) noexcept : flag_(&flag) { flag = true; }
            ~MutationScope() { *flag_ = false; }
            MutationScope(const MutationScope&) = delete;
            MutationScope& operator=(const MutationScope&) = delete;

        private:
            bool* flag_;
        };

        bool ValidateApplyAndPublish(const RenderSettings& candidate, const char* field) noexcept;
        bool PublishAndRestore(const RenderSettings& candidate, const RenderSettings& previous, const char* field) noexcept;
        void ReportInvalid(const char* field, const char* message) noexcept;
        void ReportException(const char* field, const char* message) noexcept;
        void ReportError(const Error& error) noexcept;
        void StoreError(const Error& error) noexcept;
        void NotifyErrors(const Error& error) noexcept;

        SettingsService* settings_;
        PublishCallback publish_;
        CaptureCallback capture_;
        DiagnosticLoggingCallback diagnosticLogging_;
        IErrorPresenter* errorPresenter_;
        std::optional<Error> lastError_{};
        bool mutationInProgress_{false};
    };
}
