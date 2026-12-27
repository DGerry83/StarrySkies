#pragma once

#include "DmuiHostBridge.h"
#include "Application/Presentation/RenderingPresenter.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace StarrySkies
{
    class DmuiRenderingView
    {
    public:
        static constexpr std::size_t kLabelCapacity = 512;
        inline static constexpr char kPageId[] = "rendering";
        inline static constexpr char kPageDisplayName[] = "$page.rendering";

        inline static constexpr char kFieldExposure[] = "exposure";
        inline static constexpr char kFieldSizeMode[] = "sizeMode";
        inline static constexpr char kFieldAngularSigma[] = "angularSigma";
        inline static constexpr char kFieldLegacySigma[] = "legacyPixelSigma";
        inline static constexpr char kFieldBloomMode[] = "bloomMode";
        inline static constexpr char kFieldBloomPipeline[] = "customBloomPipeline";
        inline static constexpr char kFieldBloomThreshold[] = "bloomThreshold";
        inline static constexpr char kFieldBloomIntensity[] = "bloomIntensity";
        inline static constexpr char kFieldExtinction[] = "extinction";
        inline static constexpr char kFieldDimming[] = "dimming";
        inline static constexpr char kFieldUiScale[] = "uiScale";
        inline static constexpr char kFieldDetailedGpu[] = "detailedGpu";

        DmuiRenderingView(RenderingPresenter& presenter, const DmuiHostBridge& bridge) noexcept;
        virtual ~DmuiRenderingView() = default;

        DmuiRenderingView(const DmuiRenderingView&) = delete;
        DmuiRenderingView& operator=(const DmuiRenderingView&) = delete;
        DmuiRenderingView(DmuiRenderingView&&) = delete;
        DmuiRenderingView& operator=(DmuiRenderingView&&) = delete;

        DmuiPageRegistration GetPageRegistration() noexcept;
        static DMUI_Result DMUI_CALL PageDrawThunk(void* userData) noexcept;

        DMUI_Result DrawFromBridge() noexcept;
        DMUI_Result Draw(const DMUI_HostAPI& api, uint32_t abiMinor, DMUI_ClientHandle client) noexcept;
        void RefreshStrings(const DMUI_HostAPI* api, uint32_t abiMinor) noexcept;
        bool AreStringsResolved() const noexcept;

    protected:
        virtual DMUI_Result RenderBody(const DMUI_HostAPI& api, uint32_t abiMinor, DMUI_ClientHandle client);

    private:
        enum LabelIndex : std::size_t
        {
            SectionLabel = 0,
            ExposureLabel,
            ExposureTip,
            SizeModeLabel,
            SizeAngular,
            SizeLegacy,
            StarSoftness,
            StarSoftnessTip,
            BloomModeLabel,
            BloomGame,
            BloomCustom,
            BloomOff,
            BloomModeTip,
            PipelineLabel,
            BloomClassic,
            BloomSoft,
            ThresholdLabel,
            ThresholdTip,
            IntensityLabel,
            IntensityTip,
            ExtinctionLabel,
            ExtinctionTip,
            DimmingLabel,
            DimmingTip,
            ResetDefaultsLabel,
            LabelCount
        };

        enum class ChoiceKind
        {
            SizeMode,
            BloomMode,
            Pipeline,
            UiScale
        };

        struct ChoiceOption
        {
            const char* label;
            int value;
        };

        const char* Label(LabelIndex index) const noexcept;
        void DrawFloatSlider(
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
            DMUI_Result& firstError);
        void DrawChoiceCombo(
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
            DMUI_Result& firstError);
        bool ApplyChoice(ChoiceKind kind, int value) noexcept;
        void MaybeFieldFeedback(
            const DMUI_HostAPI& api,
            DMUI_ClientHandle client,
            const char* errorField,
            DMUI_Result& firstError) noexcept;

        RenderingPresenter* presenter_;
        const DmuiHostBridge* bridge_;
        std::array<std::array<char, kLabelCapacity>, LabelCount> labelCache_{};
        bool stringsResolved_{false};
    };
}
