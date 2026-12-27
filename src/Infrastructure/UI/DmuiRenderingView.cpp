#include "DmuiRenderingView.h"

#include <DearModdingUI/CUIAPI.h>

#include "DmuiStrings.h"

#include <cstring>

namespace
{
    using StarrySkies::DmuiStrings::EnglishCStr;
    using StarrySkies::DmuiStrings::TranslationKeyCStr;

    constexpr const char* kLabelKeys[] = {
        "render.section",
        "render.exposure",
        "render.exposureTip",
        "render.starSizeMode",
        "render.sizeAngular",
        "render.sizeLegacy",
        "render.starSoftness",
        "render.starSoftnessTip",
        "render.bloomMode",
        "render.bloomGame",
        "render.bloomCustom",
        "render.bloomOff",
        "render.bloomModeTip",
        "render.customBloomPipeline",
        "render.bloomClassic",
        "render.bloomSoft",
        "render.bloomThreshold",
        "render.bloomThresholdTip",
        "render.bloomIntensity",
        "render.bloomIntensityTip",
        "render.extinction",
        "render.extinctionTip",
        "render.dimming",
        "render.dimmingTip",
        "common.resetDefaults"
    };

    void RecordResult(DMUI_Result result, DMUI_Result& firstError) noexcept
    {
        if (result != DMUI_RESULT_OK
            && result != DMUI_RESULT_BUSY
            && result != DMUI_RESULT_UNSUPPORTED_ABI
            && firstError == DMUI_RESULT_OK)
        {
            firstError = result;
        }
    }

    class FieldBracket final
    {
    public:
        FieldBracket(
            const DMUI_HostAPI& api,
            DMUI_ClientHandle client,
            const char* id,
            const char* label,
            const char* description,
            DMUI_Result& firstError) noexcept
            : api_(&api)
            , client_(client)
        {
            if (api.beginField == nullptr || api.endField == nullptr)
            {
                return;
            }
            DMUI_FieldBeginOptions options{DMUI_FIELD_LAYOUT_LABEL_VALUE};
            uint32_t visible = 0;
            const DMUI_Result result = api.beginField(client, id, label, description, &options, &visible);
            RecordResult(result, firstError);
            open_ = result == DMUI_RESULT_OK && visible != 0u;
        }

        ~FieldBracket()
        {
            if (open_)
            {
                DMUI_FieldEndOptions options{0u, 0u};
                uint32_t resetPressed = 0;
                (void)api_->endField(client_, &options, &resetPressed);
            }
        }

        FieldBracket(const FieldBracket&) = delete;
        FieldBracket& operator=(const FieldBracket&) = delete;

        bool Visible() const noexcept
        {
            return open_;
        }

    private:
        const DMUI_HostAPI* api_;
        DMUI_ClientHandle client_;
        bool open_{false};
    };

    class DisabledBracket final
    {
    public:
        DisabledBracket(
            const DMUI_UIAPI* ui,
            DMUI_ClientHandle client,
            uint32_t disabled,
            DMUI_Result& firstError) noexcept
            : ui_(ui)
            , client_(client)
        {
            if (ui_ != nullptr && ui_->beginDisabled != nullptr && ui_->endDisabled != nullptr)
            {
                const DMUI_Result result = ui_->beginDisabled(client_, disabled);
                RecordResult(result, firstError);
                open_ = result == DMUI_RESULT_OK;
            }
        }

        ~DisabledBracket()
        {
            if (open_)
            {
                (void)ui_->endDisabled(client_);
            }
        }

        DisabledBracket(const DisabledBracket&) = delete;
        DisabledBracket& operator=(const DisabledBracket&) = delete;

    private:
        const DMUI_UIAPI* ui_;
        DMUI_ClientHandle client_;
        bool open_{false};
    };

    class ComboBracket final
    {
    public:
        ComboBracket(
            const DMUI_UIAPI* ui,
            DMUI_ClientHandle client,
            const char* label,
            const char* preview,
            DMUI_Result& firstError) noexcept
            : ui_(ui)
            , client_(client)
        {
            if (ui_ != nullptr && ui_->beginCombo != nullptr && ui_->endCombo != nullptr)
            {
                uint32_t visible = 0;
                const DMUI_Result result =
                    ui_->beginCombo(client_, label, preview, DMUI_UI_COMBO_FLAGS_NONE, &visible);
                RecordResult(result, firstError);
                open_ = result == DMUI_RESULT_OK && visible != 0u;
            }
        }

        ~ComboBracket()
        {
            if (open_)
            {
                (void)ui_->endCombo(client_);
            }
        }

        ComboBracket(const ComboBracket&) = delete;
        ComboBracket& operator=(const ComboBracket&) = delete;

        bool Visible() const noexcept
        {
            return open_;
        }

    private:
        const DMUI_UIAPI* ui_;
        DMUI_ClientHandle client_;
        bool open_{false};
    };
}

namespace StarrySkies
{
    DmuiRenderingView::DmuiRenderingView(RenderingPresenter& presenter, const DmuiHostBridge& bridge) noexcept
        : presenter_(&presenter)
        , bridge_(&bridge)
    {
    }

    DmuiPageRegistration DmuiRenderingView::GetPageRegistration() noexcept
    {
        DmuiPageRegistration registration{};
        registration.id = kPageId;
        registration.displayName = kPageDisplayName;
        registration.summary = nullptr;
        registration.iconName = nullptr;
        registration.draw = &DmuiRenderingView::PageDrawThunk;
        registration.userData = this;
        registration.sortKey = 0;
        return registration;
    }

    DMUI_Result DMUI_CALL DmuiRenderingView::PageDrawThunk(void* userData) noexcept
    {
        auto* self = static_cast<DmuiRenderingView*>(userData);
        if (self == nullptr)
        {
            return DMUI_RESULT_OK;
        }
        try
        {
            return self->DrawFromBridge();
        }
        catch (...)
        {
            return DMUI_RESULT_CALLBACK_FAILED;
        }
    }

    DMUI_Result DmuiRenderingView::DrawFromBridge() noexcept
    {
        if (bridge_ == nullptr || !bridge_->IsReady())
        {
            return DMUI_RESULT_OK;
        }
        const DMUI_HostAPI* api = bridge_->GetApi();
        if (api == nullptr || bridge_->GetClientHandle() == DMUI_INVALID_CLIENT_HANDLE)
        {
            return DMUI_RESULT_OK;
        }
        return Draw(*api, bridge_->GetAbiMinor(), bridge_->GetClientHandle());
    }

    DMUI_Result DmuiRenderingView::Draw(
        const DMUI_HostAPI& api,
        uint32_t abiMinor,
        DMUI_ClientHandle client) noexcept
    {
        try
        {
            if (client == DMUI_INVALID_CLIENT_HANDLE || api.ui == nullptr)
            {
                return DMUI_RESULT_OK;
            }
            if (!stringsResolved_)
            {
                RefreshStrings(&api, abiMinor);
            }
            return RenderBody(api, abiMinor, client);
        }
        catch (...)
        {
            return DMUI_RESULT_CALLBACK_FAILED;
        }
    }

    void DmuiRenderingView::RefreshStrings(const DMUI_HostAPI* api, uint32_t abiMinor) noexcept
    {
        bool hostLanguagePending = false;
        const bool canResolve = api != nullptr && abiMinor >= 2u && api->resolveText != nullptr;

        for (std::size_t index = 0; index < LabelCount; ++index)
        {
            bool resolved = false;
            auto& slot = labelCache_[index];
            if (canResolve)
            {
                char buffer[kLabelCapacity]{};
                uint32_t required = 0;
                const DMUI_Result result = api->resolveText(
                    DmuiStrings::kOwner.data(),
                    TranslationKeyCStr(kLabelKeys[index]),
                    buffer,
                    static_cast<uint32_t>(sizeof(buffer)),
                    &required);
                if (result == DMUI_RESULT_OK && required > 1u && required <= sizeof(buffer)
                    && buffer[required - 1] == '\0')
                {
                    std::memcpy(slot.data(), buffer, required);
                    resolved = true;
                }
                else if (result == DMUI_RESULT_HOST_NOT_READY)
                {
                    hostLanguagePending = true;
                }
            }

            if (!resolved)
            {
                const char* fallback = EnglishCStr(kLabelKeys[index]);
                const std::size_t length = std::strlen(fallback);
                std::memcpy(slot.data(), fallback, length + 1);
            }
        }

        stringsResolved_ = !hostLanguagePending;
    }

    bool DmuiRenderingView::AreStringsResolved() const noexcept
    {
        return stringsResolved_;
    }

    const char* DmuiRenderingView::Label(LabelIndex index) const noexcept
    {
        return labelCache_[index].data();
    }

    DMUI_Result DmuiRenderingView::RenderBody(
        const DMUI_HostAPI& api,
        uint32_t,
        DMUI_ClientHandle client)
    {
        DMUI_Result firstError = DMUI_RESULT_OK;
        const DMUI_UIAPI* ui = api.ui;
        if (ui == nullptr || api.beginField == nullptr || api.endField == nullptr)
        {
            return DMUI_RESULT_OK;
        }

        if (api.drawSectionHeader != nullptr)
        {
            RecordResult(api.drawSectionHeader(client, Label(SectionLabel), 0u), firstError);
        }

        DrawFloatSlider(
            api, client,
            kFieldExposure, Label(ExposureLabel), Label(ExposureTip), "##exposure",
            presenter_->GetExposure(),
            RenderingPresenter::kMinExposure, RenderingPresenter::kMaxExposure,
            true, &RenderingPresenter::SetExposure, "render.exposure", firstError);

        {
            const ChoiceOption options[] = {
                {Label(SizeAngular), static_cast<int>(StarSizeMode::Angular)},
                {Label(SizeLegacy), static_cast<int>(StarSizeMode::Legacy)}
            };
            DrawChoiceCombo(
                api, client,
                kFieldSizeMode, Label(SizeModeLabel), nullptr, "##sizeMode",
                options, 2, static_cast<int>(presenter_->GetSizeMode()),
                true, ChoiceKind::SizeMode, "render.starSizeMode", firstError);
        }

        DrawFloatSlider(
            api, client,
            kFieldAngularSigma, Label(StarSoftness), Label(StarSoftnessTip), "##angularSigma",
            presenter_->GetAngularSigma(),
            RenderingPresenter::kMinAngularSigma, RenderingPresenter::kMaxAngularSigma,
            presenter_->AngularSigmaEnabled(), &RenderingPresenter::SetAngularSigma,
            "render.angularSigma", firstError);

        DrawFloatSlider(
            api, client,
            kFieldLegacySigma, Label(StarSoftness), Label(StarSoftnessTip), "##legacyPixelSigma",
            presenter_->GetLegacyPixelSigma(),
            RenderingPresenter::kMinLegacyPixelSigma, RenderingPresenter::kMaxLegacyPixelSigma,
            presenter_->LegacySigmaEnabled(), &RenderingPresenter::SetLegacyPixelSigma,
            "render.legacyPixelSigma", firstError);

        {
            const ChoiceOption options[] = {
                {Label(BloomGame), static_cast<int>(BloomMode::Game)},
                {Label(BloomCustom), static_cast<int>(BloomMode::Custom)},
                {Label(BloomOff), static_cast<int>(BloomMode::Off)}
            };
            DrawChoiceCombo(
                api, client,
                kFieldBloomMode, Label(BloomModeLabel), Label(BloomModeTip), "##bloomMode",
                options, 3, static_cast<int>(presenter_->GetBloomMode()),
                true, ChoiceKind::BloomMode, "render.bloomMode", firstError);
        }

        {
            const ChoiceOption options[] = {
                {Label(BloomClassic), static_cast<int>(CustomBloomPipeline::Classic)},
                {Label(BloomSoft), static_cast<int>(CustomBloomPipeline::SoftHdr)}
            };
            DrawChoiceCombo(
                api, client,
                kFieldBloomPipeline, Label(PipelineLabel), nullptr, "##customBloomPipeline",
                options, 2, static_cast<int>(presenter_->GetBloomPipeline()),
                presenter_->CustomControlsEnabled(), ChoiceKind::Pipeline,
                "render.customBloomPipeline", firstError);
        }

        DrawFloatSlider(
            api, client,
            kFieldBloomThreshold, Label(ThresholdLabel), Label(ThresholdTip), "##bloomThreshold",
            presenter_->GetBloomThresholdUi(),
            RenderingPresenter::kMinBloomThresholdUi, RenderingPresenter::kMaxBloomThresholdUi,
            presenter_->CustomControlsEnabled(), &RenderingPresenter::SetBloomThresholdUi,
            "render.bloomThreshold", firstError);

        DrawFloatSlider(
            api, client,
            kFieldBloomIntensity, Label(IntensityLabel), Label(IntensityTip), "##bloomIntensity",
            presenter_->GetBloomIntensityUi(),
            RenderingPresenter::kMinBloomIntensityUi, RenderingPresenter::kMaxBloomIntensityUi,
            presenter_->CustomControlsEnabled(), &RenderingPresenter::SetBloomIntensityUi,
            "render.bloomIntensity", firstError);

        DrawFloatSlider(
            api, client,
            kFieldExtinction, Label(ExtinctionLabel), Label(ExtinctionTip), "##extinction",
            presenter_->GetExtinction(),
            RenderingPresenter::kMinExtinction, RenderingPresenter::kMaxExtinction,
            true, &RenderingPresenter::SetExtinction, "render.extinction", firstError);

        DrawFloatSlider(
            api, client,
            kFieldDimming, Label(DimmingLabel), Label(DimmingTip), "##dimming",
            presenter_->GetDimming(),
            RenderingPresenter::kMinDimming, RenderingPresenter::kMaxDimming,
            true, &RenderingPresenter::SetDimming, "render.dimming", firstError);

        {
            const ChoiceOption options[] = {
                {"100%", 100},
                {"125%", 125},
                {"150%", 150},
                {"200%", 200}
            };
            DrawChoiceCombo(
                api, client,
                kFieldUiScale, "UI Scale", nullptr, "##uiScale",
                options, 4, presenter_->GetUiScale(),
                true, ChoiceKind::UiScale, "ui.scale", firstError);
        }

        {
            FieldBracket field(api, client, kFieldDetailedGpu, "Detailed GPU diagnostics", nullptr, firstError);
            if (field.Visible())
            {
                DisabledBracket disabled(ui, client, 0u, firstError);
                if (ui->checkbox != nullptr)
                {
                    uint32_t value = presenter_->IsDetailedGpuDiagnosticsEnabled() ? 1u : 0u;
                    uint32_t changed = 0;
                    const DMUI_Result result = ui->checkbox(client, "##detailedGpu", &value, &changed);
                    RecordResult(result, firstError);
                    if (result == DMUI_RESULT_OK && changed != 0u)
                    {
                        (void)presenter_->SetDetailedGpuDiagnostics(value != 0u);
                    }
                }
                MaybeFieldFeedback(api, client, "diagnostics.detailedGpu", firstError);
            }
        }

        if (ui->button != nullptr)
        {
            uint32_t pressed = 0;
            const DMUI_Result result =
                ui->button(client, Label(ResetDefaultsLabel), DMUI_Vec2{0.0f, 0.0f}, &pressed);
            RecordResult(result, firstError);
            if (result == DMUI_RESULT_OK && pressed != 0u)
            {
                (void)presenter_->ResetDefaults();
            }
        }

        const auto& error = presenter_->LastError();
        if (error.has_value() && !error->Message.empty() && ui->textWrapped != nullptr)
        {
            RecordResult(ui->textWrapped(client, error->Message.c_str(), error->Message.size()), firstError);
        }

        return firstError;
    }

    void DmuiRenderingView::DrawFloatSlider(
        const DMUI_HostAPI& api,
        DMUI_ClientHandle client,
        const char* fieldId,
        const char* label,
        const char* description,
        const char* widgetId,
        float value,
        float minValue,
        float maxValue,
        bool enabled,
        bool (RenderingPresenter::*setter)(float) noexcept,
        const char* errorField,
        DMUI_Result& firstError)
    {
        FieldBracket field(api, client, fieldId, label, description, firstError);
        if (!field.Visible())
        {
            return;
        }

        {
            DisabledBracket disabled(api.ui, client, enabled ? 0u : 1u, firstError);
            const DMUI_UIAPI* ui = api.ui;
            if (ui != nullptr && ui->sliderScalar != nullptr)
            {
                float candidate = value;
                uint32_t changed = 0;
                const DMUI_Result result = ui->sliderScalar(
                    client,
                    widgetId,
                    DMUI_UI_DATA_TYPE_FLOAT,
                    &candidate,
                    static_cast<uint32_t>(sizeof(float)),
                    &minValue,
                    static_cast<uint32_t>(sizeof(float)),
                    &maxValue,
                    static_cast<uint32_t>(sizeof(float)),
                    "%.2f",
                    DMUI_UI_SLIDER_FLAGS_NONE,
                    &changed);
                RecordResult(result, firstError);
                if (result == DMUI_RESULT_OK && changed != 0u && enabled)
                {
                    (void)(presenter_->*setter)(candidate);
                }
            }
        }

        MaybeFieldFeedback(api, client, errorField, firstError);
    }

    void DmuiRenderingView::DrawChoiceCombo(
        const DMUI_HostAPI& api,
        DMUI_ClientHandle client,
        const char* fieldId,
        const char* label,
        const char* description,
        const char* widgetLabel,
        const ChoiceOption* options,
        std::size_t count,
        int currentValue,
        bool enabled,
        ChoiceKind kind,
        const char* errorField,
        DMUI_Result& firstError)
    {
        FieldBracket field(api, client, fieldId, label, description, firstError);
        if (!field.Visible())
        {
            return;
        }

        const char* preview = "Unavailable";
        for (std::size_t index = 0; index < count; ++index)
        {
            if (options[index].value == currentValue)
            {
                preview = options[index].label;
                break;
            }
        }

        {
            DisabledBracket disabled(api.ui, client, enabled ? 0u : 1u, firstError);
            const DMUI_UIAPI* ui = api.ui;
            ComboBracket combo(ui, client, widgetLabel, preview, firstError);
            if (combo.Visible() && ui != nullptr && ui->selectable != nullptr)
            {
                for (std::size_t index = 0; index < count; ++index)
                {
                    uint32_t pressed = 0;
                    const DMUI_Result result = ui->selectable(
                        client,
                        options[index].label,
                        options[index].value == currentValue ? 1u : 0u,
                        DMUI_UI_SELECTABLE_FLAGS_NONE,
                        DMUI_Vec2{0.0f, 0.0f},
                        &pressed);
                    RecordResult(result, firstError);
                    if (result == DMUI_RESULT_OK && pressed != 0u)
                    {
                        if (enabled)
                        {
                            (void)ApplyChoice(kind, options[index].value);
                        }
                        break;
                    }
                }
            }
        }

        MaybeFieldFeedback(api, client, errorField, firstError);
    }

    bool DmuiRenderingView::ApplyChoice(ChoiceKind kind, int value) noexcept
    {
        switch (kind)
        {
            case ChoiceKind::SizeMode:
                return presenter_->SetSizeMode(static_cast<StarSizeMode>(value));
            case ChoiceKind::BloomMode:
                return presenter_->SetBloomMode(static_cast<BloomMode>(value));
            case ChoiceKind::Pipeline:
                return presenter_->SetBloomPipeline(static_cast<CustomBloomPipeline>(value));
            case ChoiceKind::UiScale:
                return presenter_->SetUiScale(value);
            default:
                return false;
        }
    }

    void DmuiRenderingView::MaybeFieldFeedback(
        const DMUI_HostAPI& api,
        DMUI_ClientHandle client,
        const char* errorField,
        DMUI_Result& firstError) noexcept
    {
        if (api.setFieldFeedback == nullptr)
        {
            return;
        }
        const auto& error = presenter_->LastError();
        if (!error.has_value() || !error->Field.has_value() || *error->Field != errorField
            || error->Message.empty())
        {
            return;
        }

        char message[1024]{};
        const std::size_t length = error->Message.size() < sizeof(message) - 1
            ? error->Message.size()
            : sizeof(message) - 1;
        std::memcpy(message, error->Message.data(), length);

        DMUI_FieldFeedback feedback{};
        feedback.severity = DMUI_FIELD_FEEDBACK_SEVERITY_ERROR;
        feedback.message = message;
        RecordResult(api.setFieldFeedback(client, &feedback), firstError);
    }
}
