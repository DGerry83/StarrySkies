#include "RenderingPresenter.h"

#include "../../Core/Rendering/RenderSettingsValidator.h"

#include <cmath>
#include <utility>

namespace
{
    bool IsUnitInterval(float value, float minimum, float maximum) noexcept
    {
        return std::isfinite(value) && value >= minimum && value <= maximum;
    }
}

namespace StarrySkies
{
    RenderingPresenter::RenderingPresenter(
        SettingsService& settings,
        PublishCallback publish,
        IErrorPresenter* errorPresenter,
        CaptureCallback capture,
        DiagnosticLoggingCallback diagnosticLogging)
        : settings_(&settings)
        , publish_(std::move(publish))
        , capture_(std::move(capture))
        , diagnosticLogging_(std::move(diagnosticLogging))
        , errorPresenter_(errorPresenter)
    {
    }

    RenderSettings RenderingPresenter::GetRenderSettings() const noexcept
    {
        return settings_->GetRenderSettings();
    }

    SettingsSnapshot RenderingPresenter::GetSnapshot() const noexcept
    {
        return settings_->GetSnapshotCopy();
    }

    float RenderingPresenter::GetExposure() const noexcept
    {
        return GetRenderSettings().Exposure;
    }

    StarSizeMode RenderingPresenter::GetSizeMode() const noexcept
    {
        return GetRenderSettings().SizeMode;
    }

    float RenderingPresenter::GetAngularSigma() const noexcept
    {
        return GetRenderSettings().AngularSigma;
    }

    float RenderingPresenter::GetLegacyPixelSigma() const noexcept
    {
        return GetRenderSettings().LegacyPixelSigma;
    }

    BloomQuality RenderingPresenter::GetBloomQuality() const noexcept
    {
        return GetRenderSettings().Quality;
    }

    bool RenderingPresenter::IsDiagnosticLoggingEnabled() const noexcept
    {
        return settings_->GetSnapshotCopy().DiagnosticLogging;
    }

    bool RenderingPresenter::AngularSigmaEnabled() const noexcept
    {
        return GetSizeMode() == StarSizeMode::Angular;
    }

    bool RenderingPresenter::LegacySigmaEnabled() const noexcept
    {
        return GetSizeMode() == StarSizeMode::Legacy;
    }

    bool RenderingPresenter::SetExposure(float value) noexcept
    {
        if (mutationInProgress_)
        {
            return false;
        }
        MutationScope scope(mutationInProgress_);
        if (!IsUnitInterval(value, kMinExposure, kMaxExposure))
        {
            ReportInvalid("render.exposure", "Exposure must be finite and within [-2, 8] EV.");
            return false;
        }
        RenderSettings candidate = GetRenderSettings();
        candidate.Exposure = value;
        return ValidateApplyAndPublish(candidate, "render.exposure");
    }

    bool RenderingPresenter::SetSizeMode(StarSizeMode mode) noexcept
    {
        if (mutationInProgress_)
        {
            return false;
        }
        MutationScope scope(mutationInProgress_);
        if (mode != StarSizeMode::Angular && mode != StarSizeMode::Legacy)
        {
            ReportInvalid("render.starSizeMode", "Star size mode must be Angular or Legacy.");
            return false;
        }
        RenderSettings candidate = GetRenderSettings();
        candidate.SizeMode = mode;
        return ValidateApplyAndPublish(candidate, "render.starSizeMode");
    }

    bool RenderingPresenter::SetAngularSigma(float value) noexcept
    {
        if (mutationInProgress_)
        {
            return false;
        }
        MutationScope scope(mutationInProgress_);
        if (!IsUnitInterval(value, kMinAngularSigma, kMaxAngularSigma))
        {
            ReportInvalid("render.angularSigma", "Angular sigma must be finite and within [1, 2] arcminutes.");
            return false;
        }
        RenderSettings candidate = GetRenderSettings();
        candidate.AngularSigma = value;
        return ValidateApplyAndPublish(candidate, "render.angularSigma");
    }

    bool RenderingPresenter::SetLegacyPixelSigma(float value) noexcept
    {
        if (mutationInProgress_)
        {
            return false;
        }
        MutationScope scope(mutationInProgress_);
        if (!IsUnitInterval(value, kMinLegacyPixelSigma, kMaxLegacyPixelSigma))
        {
            ReportInvalid("render.legacyPixelSigma", "Legacy sigma must be finite and within [0.5, 4] pixels.");
            return false;
        }
        RenderSettings candidate = GetRenderSettings();
        candidate.LegacyPixelSigma = value;
        return ValidateApplyAndPublish(candidate, "render.legacyPixelSigma");
    }

    bool RenderingPresenter::SetBloomQuality(BloomQuality quality) noexcept
    {
        if (mutationInProgress_)
        {
            return false;
        }
        MutationScope scope(mutationInProgress_);
        if (quality != BloomQuality::Original && quality != BloomQuality::SmoothQuarter
            && quality != BloomQuality::SmoothHalf)
        {
            ReportInvalid("render.bloomQuality", "Bloom quality must be Original, SmoothQuarter, or SmoothHalf.");
            return false;
        }
        RenderSettings candidate = GetRenderSettings();
        candidate.Quality = quality;
        return ValidateApplyAndPublish(candidate, "render.bloomQuality");
    }

    bool RenderingPresenter::SetDiagnosticLogging(bool enabled) noexcept
    {
        if (mutationInProgress_)
        {
            return false;
        }
        MutationScope scope(mutationInProgress_);
        const bool previous = IsDiagnosticLoggingEnabled();
        if (!settings_->SetDiagnosticLogging(enabled))
        {
            return false;
        }
        try
        {
            if (diagnosticLogging_)
            {
                diagnosticLogging_(enabled);
            }
        }
        catch (...)
        {
            (void)settings_->SetDiagnosticLogging(previous);
            ReportException("diagnostics.logging", "Diagnostic logging publication failed with an exception.");
            return false;
        }
        lastError_.reset();
        return true;
    }

    bool RenderingPresenter::ResetDefaults() noexcept
    {
        if (mutationInProgress_)
        {
            return false;
        }
        MutationScope scope(mutationInProgress_);
        const RenderSettings previous = settings_->GetSnapshotCopy().Render;
        if (!settings_->ResetDefaults())
        {
            ReportInvalid("render", "Settings service rejected defaults reset.");
            return false;
        }
        return PublishAndRestore(settings_->GetSnapshotCopy().Render, previous, "render");
    }

    bool RenderingPresenter::CaptureAlignmentReference() noexcept
    {
        if (mutationInProgress_)
        {
            return false;
        }
        MutationScope scope(mutationInProgress_);
        if (!capture_)
        {
            ReportInvalid("alignment.capture", "Alignment capture is unavailable.");
            return false;
        }
        try
        {
            const auto captured = capture_();
            if (captured.HasError())
            {
                ReportInvalid("alignment.capture", captured.Error().Message.c_str());
                return false;
            }
            return true;
        }
        catch (...)
        {
            ReportException("alignment.capture", "Alignment capture failed with an exception.");
            return false;
        }
    }

    const std::optional<Error>& RenderingPresenter::LastError() const noexcept
    {
        return lastError_;
    }

    std::optional<Error> RenderingPresenter::LastWarning() const noexcept
    {
        return settings_->GetLastWarning();
    }

    bool RenderingPresenter::ValidateApplyAndPublish(const RenderSettings& candidate, const char* field) noexcept
    {
        ValidationResult validation{};
        try
        {
            validation = RenderSettingsValidator::Validate(candidate);
        }
        catch (...)
        {
            ReportException(field, "Render settings validation failed with an exception.");
            return false;
        }

        if (validation.HasErrors())
        {
            ReportInvalid(field, validation.Errors.front().Message.c_str());
            return false;
        }

        const RenderSettings previous = settings_->GetSnapshotCopy().Render;
        try
        {
            if (!settings_->UpdateRenderSettings(candidate))
            {
                ReportInvalid(field, "Settings service rejected render settings update.");
                return false;
            }
        }
        catch (...)
        {
            ReportException(field, "Render settings update failed with an exception.");
            return false;
        }
        return PublishAndRestore(candidate, previous, field);
    }

    bool RenderingPresenter::PublishAndRestore(
        const RenderSettings& candidate,
        const RenderSettings& previous,
        const char* field) noexcept
    {
        try
        {
            if (publish_)
            {
                Result<Unit> published = publish_(candidate);
                if (published.HasError())
                {
                    Error error = published.Error();
                    if (settings_->GetSnapshotCopy().Render == candidate)
                    {
                        (void)settings_->UpdateRenderSettings(previous);
                    }
                    try
                    {
                        error.Field = std::string(field ? field : "render");
                    }
                    catch (...)
                    {
                    }
                    StoreError(error);
                    NotifyErrors(error);
                    return false;
                }
            }
        }
        catch (...)
        {
            if (settings_->GetSnapshotCopy().Render == candidate)
            {
                (void)settings_->UpdateRenderSettings(previous);
            }
            ReportException(field, "Render settings publication failed with an exception.");
            return false;
        }

        lastError_.reset();
        return true;
    }

    void RenderingPresenter::ReportInvalid(const char* field, const char* message) noexcept
    {
        try
        {
            Error error{};
            error.Code = ErrorCode::InvalidArgument;
            error.Message = message ? message : "Invalid settings value.";
            if (field != nullptr)
            {
                error.Field = std::string(field);
            }
            StoreError(error);
            NotifyErrors(error);
        }
        catch (...)
        {
        }
    }

    void RenderingPresenter::ReportException(const char* field, const char* message) noexcept
    {
        try
        {
            Error error{};
            error.Code = ErrorCode::Unknown;
            error.Message = message ? message : "Settings operation failed with an exception.";
            if (field != nullptr)
            {
                error.Field = std::string(field);
            }
            StoreError(error);
            NotifyErrors(error);
        }
        catch (...)
        {
        }
    }

    void RenderingPresenter::StoreError(const Error& error) noexcept
    {
        try
        {
            lastError_ = error;
        }
        catch (...)
        {
        }
    }

    void RenderingPresenter::NotifyErrors(const Error& error) noexcept
    {
        if (errorPresenter_ != nullptr)
        {
            try
            {
                (void)errorPresenter_->Notify(error);
            }
            catch (...)
            {
            }
        }
    }
}
