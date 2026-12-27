#include "RenderingPresenter.h"

#include "../../Core/Rendering/RenderSettingsValidator.h"

#include <cmath>
#include <utility>

namespace
{
    bool IsValidScaleValue(int scale) noexcept
    {
        return scale == 100 || scale == 125 || scale == 150 || scale == 200;
    }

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
        IErrorPresenter* errorPresenter)
        : settings_(&settings)
        , publish_(std::move(publish))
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

    BloomMode RenderingPresenter::GetBloomMode() const noexcept
    {
        return GetRenderSettings().BloomMode;
    }

    CustomBloomPipeline RenderingPresenter::GetBloomPipeline() const noexcept
    {
        return GetRenderSettings().BloomPipeline;
    }

    float RenderingPresenter::GetBloomThresholdUi() const noexcept
    {
        return BloomThresholdToUi(GetRenderSettings().BloomThreshold);
    }

    float RenderingPresenter::GetBloomIntensityUi() const noexcept
    {
        return BloomIntensityToUi(GetRenderSettings().BloomIntensity);
    }

    float RenderingPresenter::GetExtinction() const noexcept
    {
        return GetRenderSettings().Extinction;
    }

    float RenderingPresenter::GetDimming() const noexcept
    {
        return GetRenderSettings().Dimming;
    }

    int RenderingPresenter::GetUiScale() const noexcept
    {
        return GetSnapshot().Ui.Scale;
    }

    bool RenderingPresenter::IsDetailedGpuDiagnosticsEnabled() const noexcept
    {
        return GetSnapshot().DetailedGpuDiagnostics;
    }

    bool RenderingPresenter::CustomControlsEnabled() const noexcept
    {
        return GetBloomMode() == BloomMode::Custom;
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

    bool RenderingPresenter::SetBloomMode(BloomMode mode) noexcept
    {
        if (mutationInProgress_)
        {
            return false;
        }
        MutationScope scope(mutationInProgress_);
        if (mode != BloomMode::Game && mode != BloomMode::Custom && mode != BloomMode::Off)
        {
            ReportInvalid("render.bloomMode", "Bloom mode must be Game, Custom, or Off.");
            return false;
        }
        RenderSettings candidate = GetRenderSettings();
        candidate.BloomMode = mode;
        return ValidateApplyAndPublish(candidate, "render.bloomMode");
    }

    bool RenderingPresenter::SetBloomPipeline(CustomBloomPipeline pipeline) noexcept
    {
        if (mutationInProgress_)
        {
            return false;
        }
        MutationScope scope(mutationInProgress_);
        if (pipeline != CustomBloomPipeline::Classic && pipeline != CustomBloomPipeline::SoftHdr)
        {
            ReportInvalid("render.customBloomPipeline", "Custom bloom pipeline must be Classic or SoftHdr.");
            return false;
        }
        RenderSettings candidate = GetRenderSettings();
        candidate.BloomPipeline = pipeline;
        return ValidateApplyAndPublish(candidate, "render.customBloomPipeline");
    }

    bool RenderingPresenter::SetBloomThresholdUi(float value) noexcept
    {
        if (mutationInProgress_)
        {
            return false;
        }
        MutationScope scope(mutationInProgress_);
        if (!IsUnitInterval(value, kMinBloomThresholdUi, kMaxBloomThresholdUi))
        {
            ReportInvalid("render.bloomThreshold", "Bloom threshold UI value must be finite and within [0, 10].");
            return false;
        }
        RenderSettings candidate = GetRenderSettings();
        candidate.BloomThreshold = BloomThresholdFromUi(value);
        return ValidateApplyAndPublish(candidate, "render.bloomThreshold");
    }

    bool RenderingPresenter::SetBloomIntensityUi(float value) noexcept
    {
        if (mutationInProgress_)
        {
            return false;
        }
        MutationScope scope(mutationInProgress_);
        if (!IsUnitInterval(value, kMinBloomIntensityUi, kMaxBloomIntensityUi))
        {
            ReportInvalid("render.bloomIntensity", "Bloom intensity UI value must be finite and within [0, 2].");
            return false;
        }
        RenderSettings candidate = GetRenderSettings();
        candidate.BloomIntensity = BloomIntensityFromUi(value);
        return ValidateApplyAndPublish(candidate, "render.bloomIntensity");
    }

    bool RenderingPresenter::SetExtinction(float value) noexcept
    {
        if (mutationInProgress_)
        {
            return false;
        }
        MutationScope scope(mutationInProgress_);
        if (!IsUnitInterval(value, kMinExtinction, kMaxExtinction))
        {
            ReportInvalid("render.extinction", "Extinction must be finite and within [0, 2].");
            return false;
        }
        RenderSettings candidate = GetRenderSettings();
        candidate.Extinction = value;
        return ValidateApplyAndPublish(candidate, "render.extinction");
    }

    bool RenderingPresenter::SetDimming(float value) noexcept
    {
        if (mutationInProgress_)
        {
            return false;
        }
        MutationScope scope(mutationInProgress_);
        if (!IsUnitInterval(value, kMinDimming, kMaxDimming))
        {
            ReportInvalid("render.dimming", "Dimming must be finite and within [0, 2].");
            return false;
        }
        RenderSettings candidate = GetRenderSettings();
        candidate.Dimming = value;
        return ValidateApplyAndPublish(candidate, "render.dimming");
    }

    bool RenderingPresenter::SetUiScale(int scale) noexcept
    {
        if (mutationInProgress_)
        {
            return false;
        }
        MutationScope scope(mutationInProgress_);
        if (!IsValidScaleValue(scale))
        {
            ReportInvalid("ui.scale", "UI scale must be 100, 125, 150, or 200.");
            return false;
        }
        try
        {
            UiState ui = settings_->GetSnapshotCopy().Ui;
            ui.Scale = scale;
            if (!settings_->UpdateUiState(ui))
            {
                ReportInvalid("ui.scale", "Settings service rejected UI scale update.");
                return false;
            }
            lastError_.reset();
            return true;
        }
        catch (...)
        {
            ReportException("ui.scale", "UI scale update failed with an exception.");
            return false;
        }
    }

    bool RenderingPresenter::SetDetailedGpuDiagnostics(bool enabled) noexcept
    {
        if (mutationInProgress_)
        {
            return false;
        }
        MutationScope scope(mutationInProgress_);
        if (!settings_->SetDetailedGpuDiagnostics(enabled))
        {
            ReportInvalid("diagnostics.detailedGpu", "Settings service rejected GPU diagnostics update.");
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
