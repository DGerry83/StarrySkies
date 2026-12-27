#include "DmuiGeneratorView.h"

#include "DmuiStrings.h"

#include <DearModdingUI/CUIAPI.h>
#include <TheStars/Core/SettingDescriptor.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace
{
    using StarrySkies::DmuiStrings::EnglishCStr;
    using StarrySkies::DmuiStrings::TranslationKeyCStr;

    enum FixedLabelIndex : std::size_t
    {
        LabelSectionCatalog = 0,
        LabelSectionMain,
        LabelSectionAdvanced,
        LabelSectionGalactic,
        LabelSectionRotation,
        LabelCatalogActive,
        LabelCatalogNone,
        LabelCatalogReadOnly,
        LabelCatalogReadOnlyTip,
        LabelCatalogSave,
        LabelCatalogSaveAs,
        LabelCatalogSaveRecipe,
        LabelCatalogLoadRecipe,
        LabelCatalogRevertPreview,
        LabelCatalogUnlock,
        LabelCatalogUnsaved,
        LabelCommonFileName,
        LabelConfirmUnlock,
        LabelConfirmOverwrite,
        LabelConfirmRevert,
        LabelCommonRevert,
        LabelCommonOverwrite,
        LabelCommonCancel,
        LabelRotationX,
        LabelRotationY,
        LabelRotationZ,
        LabelRotationTip,
        LabelGenerationGenerate,
        LabelGenerationCancel,
        LabelGenerationGenerating,
        LabelErrorInvalidSettings,
        FixedLabelCount
    };

    constexpr std::size_t kEditableFieldCount = 21;
    constexpr std::size_t kFieldLabelBase = FixedLabelCount;
    constexpr std::size_t kFieldTipBase = kFieldLabelBase + kEditableFieldCount;
    constexpr std::size_t kTotalLabelCount = kFieldTipBase + kEditableFieldCount;
    static_assert(kTotalLabelCount <= 90);

    const char* const kFixedLabelKeys[FixedLabelCount] = {
        "catalog.section",
        "section.mainGeneration",
        "section.advancedGeneration",
        "section.galacticStructure",
        "render.rotationSection",
        "catalog.active",
        "catalog.none",
        "catalog.readOnly",
        "catalog.readOnlyTip",
        "catalog.save",
        "catalog.saveAs",
        "catalog.saveRecipe",
        "catalog.loadRecipe",
        "catalog.revertPreview",
        "catalog.unlock",
        "catalog.unsaved",
        "common.fileName",
        "confirm.unlock",
        "confirm.overwrite",
        "confirm.revert",
        "common.revert",
        "common.overwrite",
        "common.cancel",
        "render.rotationX",
        "render.rotationY",
        "render.rotationZ",
        "render.rotationTip",
        "generation.generate",
        "generation.cancel",
        "generation.generating",
        "error.invalidSettings"
    };

    enum class FieldGroup
    {
        Main,
        Advanced,
        Galactic
    };

    enum class FieldKind
    {
        SeedInput,
        IntSlider,
        FloatSlider
    };

    struct FieldMeta
    {
        const char* descriptorId;
        float StarrySkies::GenerationSettings::* floatMember;
        int StarrySkies::GenerationSettings::* intMember;
        const char* labelKey;
        const char* tipKey;
        float minValue;
        float maxValue;
        FieldKind kind;
        FieldGroup group;
    };

    FieldMeta MakeField(
        const char* descriptorId,
        float StarrySkies::GenerationSettings::* floatMember,
        int StarrySkies::GenerationSettings::* intMember,
        const char* labelKey,
        const char* tipKey,
        float fallbackMin,
        float fallbackMax,
        FieldKind kind,
        FieldGroup group)
    {
        FieldMeta meta{descriptorId, floatMember, intMember, labelKey, tipKey,
            fallbackMin, fallbackMax, kind, group};
        const TheStars::SettingDescriptor* descriptor = TheStars::FindSettingDescriptor(descriptorId);
        if (descriptor != nullptr)
        {
            if (kind != FieldKind::SeedInput)
            {
                meta.minValue = static_cast<float>(descriptor->UiMinimum);
                meta.maxValue = static_cast<float>(descriptor->UiMaximum);
            }
            else
            {
                meta.minValue = static_cast<float>(descriptor->Minimum);
                meta.maxValue = static_cast<float>(descriptor->Maximum);
            }
            if (descriptor->UiStringId != nullptr && descriptor->UiStringId[0] != '\0')
            {
                meta.labelKey = descriptor->UiStringId;
            }
        }
        return meta;
    }

    const char* const kFieldWidgetIds[kEditableFieldCount] = {
        "##gen_seed",
        "##gen_count",
        "##gen_min_magnitude",
        "##gen_max_magnitude",
        "##gen_hero_count",
        "##gen_main_sequence",
        "##gen_red_giant",
        "##gen_color_saturation",
        "##gen_magnitude_bias",
        "##gen_population_bias",
        "##gen_clustering",
        "##gen_disc_flatness",
        "##gen_disc_falloff",
        "##gen_band_boost",
        "##gen_band_sharpness",
        "##gen_bulge_intensity",
        "##gen_bulge_width",
        "##gen_bulge_height",
        "##gen_bulge_softness",
        "##gen_bulge_noise_scale",
        "##gen_bulge_noise_strength"
    };

    const std::array<FieldMeta, kEditableFieldCount>& GetFieldTable() noexcept
    {
        static const std::array<FieldMeta, kEditableFieldCount> fields{{
            MakeField("generation.seed", nullptr, &StarrySkies::GenerationSettings::Seed,
                "generation.seed", "generation.seedTip", 0.0F, 2147483647.0F,
                FieldKind::SeedInput, FieldGroup::Main),
            MakeField("generation.count", nullptr, &StarrySkies::GenerationSettings::Count,
                "generation.size", "generation.sizeTip", 1000.0F, 100000.0F,
                FieldKind::IntSlider, FieldGroup::Main),
            MakeField("generation.minMagnitude", &StarrySkies::GenerationSettings::MinMagnitude, nullptr,
                "generation.minMagnitude", "generation.magnitudeTip", -2.0F, 3.0F,
                FieldKind::FloatSlider, FieldGroup::Main),
            MakeField("generation.maxMagnitude", &StarrySkies::GenerationSettings::MaxMagnitude, nullptr,
                "generation.maxMagnitude", "generation.magnitudeTip", 5.0F, 12.0F,
                FieldKind::FloatSlider, FieldGroup::Main),
            MakeField("generation.heroCount", nullptr, &StarrySkies::GenerationSettings::HeroCount,
                "generation.heroCount", "generation.heroCountTip", 16.0F, 1024.0F,
                FieldKind::IntSlider, FieldGroup::Main),
            MakeField("generation.mainSequenceStrength", &StarrySkies::GenerationSettings::MainSequenceStrength, nullptr,
                "generation.mainSequence", "generation.mainSequenceTip", 0.0F, 1.0F,
                FieldKind::FloatSlider, FieldGroup::Main),
            MakeField("generation.redGiantFrequency", &StarrySkies::GenerationSettings::RedGiantFrequency, nullptr,
                "generation.redGiant", "generation.redGiantTip", 0.0F, 1.0F,
                FieldKind::FloatSlider, FieldGroup::Main),
            MakeField("generation.colorSaturation", &StarrySkies::GenerationSettings::ColorSaturation, nullptr,
                "generation.colorSaturation", "generation.colorSaturationTip", 0.5F, 4.0F,
                FieldKind::FloatSlider, FieldGroup::Main),

            MakeField("generation.magnitudeBias", &StarrySkies::GenerationSettings::MagnitudeBias, nullptr,
                "generation.magnitudeBias", "generation.magnitudeBiasTip", 0.02F, 0.5F,
                FieldKind::FloatSlider, FieldGroup::Advanced),
            MakeField("generation.populationBias", &StarrySkies::GenerationSettings::PopulationBias, nullptr,
                "generation.populationBias", "generation.populationBiasTip", -1.0F, 1.0F,
                FieldKind::FloatSlider, FieldGroup::Advanced),
            MakeField("generation.clustering", &StarrySkies::GenerationSettings::Clustering, nullptr,
                "generation.clustering", "generation.clusteringTip", 0.0F, 1.0F,
                FieldKind::FloatSlider, FieldGroup::Advanced),

            MakeField("generation.discFlatness", &StarrySkies::GenerationSettings::DiscFlatness, nullptr,
                "generation.discFlatness", "generation.galacticTip", 0.0F, 1.0F,
                FieldKind::FloatSlider, FieldGroup::Galactic),
            MakeField("generation.discFalloff", &StarrySkies::GenerationSettings::DiscFalloff, nullptr,
                "generation.discFalloff", "generation.galacticTip", 0.5F, 10.0F,
                FieldKind::FloatSlider, FieldGroup::Galactic),
            MakeField("generation.bandBoost", &StarrySkies::GenerationSettings::BandBoost, nullptr,
                "generation.bandBoost", "generation.galacticTip", 0.0F, 10.0F,
                FieldKind::FloatSlider, FieldGroup::Galactic),
            MakeField("generation.bandSharpness", &StarrySkies::GenerationSettings::BandSharpness, nullptr,
                "generation.bandSharpness", "generation.galacticTip", 1.0F, 50.0F,
                FieldKind::FloatSlider, FieldGroup::Galactic),
            MakeField("generation.bulgeIntensity", &StarrySkies::GenerationSettings::BulgeIntensity, nullptr,
                "generation.bulgeIntensity", "generation.galacticTip", 0.0F, 20.0F,
                FieldKind::FloatSlider, FieldGroup::Galactic),
            MakeField("generation.bulgeWidth", &StarrySkies::GenerationSettings::BulgeWidth, nullptr,
                "generation.bulgeWidth", "generation.galacticTip", 0.01F, 1.57F,
                FieldKind::FloatSlider, FieldGroup::Galactic),
            MakeField("generation.bulgeHeight", &StarrySkies::GenerationSettings::BulgeHeight, nullptr,
                "generation.bulgeHeight", "generation.galacticTip", 0.01F, 1.0F,
                FieldKind::FloatSlider, FieldGroup::Galactic),
            MakeField("generation.bulgeSoftness", &StarrySkies::GenerationSettings::BulgeSoftness, nullptr,
                "generation.bulgeSoftness", "generation.galacticTip", 0.0F, 1.0F,
                FieldKind::FloatSlider, FieldGroup::Galactic),
            MakeField("generation.bulgeNoiseScale", &StarrySkies::GenerationSettings::BulgeNoiseScale, nullptr,
                "generation.bulgeNoiseScale", "generation.galacticTip", 0.0F, 100.0F,
                FieldKind::FloatSlider, FieldGroup::Galactic),
            MakeField("generation.bulgeNoiseStrength", &StarrySkies::GenerationSettings::BulgeNoiseStrength, nullptr,
                "generation.bulgeNoiseStrength", "generation.galacticTip", 0.0F, 1.0F,
                FieldKind::FloatSlider, FieldGroup::Galactic)
        }};
        return fields;
    }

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

    void CopyBounded(char* dst, std::size_t capacity, const char* src) noexcept
    {
        if (dst == nullptr || capacity == 0)
        {
            return;
        }
        std::size_t length = 0;
        if (src != nullptr)
        {
            length = std::strlen(src);
            if (length >= capacity)
            {
                length = capacity - 1;
            }
            if (length > 0)
            {
                std::memcpy(dst, src, length);
            }
        }
        dst[length] = '\0';
    }

    void DrawTextLine(const DMUI_UIAPI* ui, DMUI_ClientHandle client, const char* text) noexcept
    {
        if (ui == nullptr || text == nullptr)
        {
            return;
        }
        if (ui->text != nullptr)
        {
            (void)ui->text(client, text, std::strlen(text));
        }
        else if (ui->textWrapped != nullptr)
        {
            (void)ui->textWrapped(client, text, std::strlen(text));
        }
    }

    void ResolveTextInto(
        const DMUI_HostAPI* api,
        uint32_t abiMinor,
        const char* key,
        char* dst,
        std::size_t capacity) noexcept
    {
        CopyBounded(dst, capacity, "");
        if (key == nullptr || key[0] == '\0')
        {
            return;
        }

        bool resolved = false;
        if (api != nullptr && abiMinor >= 2u && api->resolveText != nullptr)
        {
            const char* textKey = TranslationKeyCStr(key);
            const char* resolveKey = textKey[0] != '\0' ? textKey : key;
            char buffer[StarrySkies::DmuiGeneratorView::kLabelCapacity]{};
            uint32_t required = 0;
            const DMUI_Result result = api->resolveText(
                StarrySkies::DmuiStrings::kOwner.data(),
                resolveKey,
                buffer,
                static_cast<uint32_t>(sizeof(buffer)),
                &required);
            if (result == DMUI_RESULT_OK && required > 1u
                && required <= sizeof(buffer) && required <= capacity
                && buffer[required - 1] == '\0')
            {
                std::memcpy(dst, buffer, required);
                resolved = true;
            }
        }

        if (!resolved)
        {
            const char* fallback = EnglishCStr(key);
            CopyBounded(dst, capacity, fallback[0] != '\0' ? fallback : key);
        }
    }

    std::wstring WideFromUtf8(const char* utf8)
    {
        if (utf8 == nullptr || utf8[0] == '\0')
        {
            return std::wstring();
        }
        wchar_t wide[256]{};
        const int count = ::MultiByteToWideChar(CP_UTF8, 0, utf8, -1, wide, 255);
        if (count > 1)
        {
            return std::wstring(wide, static_cast<std::size_t>(count - 1));
        }
        std::size_t index = 0;
        while (utf8[index] != '\0' && index < 255)
        {
            wide[index] = static_cast<wchar_t>(static_cast<unsigned char>(utf8[index]));
            ++index;
        }
        return std::wstring(wide, index);
    }

    void NarrowWideToUtf8(char* dst, std::size_t capacity, const std::wstring& src) noexcept
    {
        if (dst == nullptr || capacity == 0)
        {
            return;
        }
        std::size_t out = 0;
        for (std::size_t i = 0; i < src.size() && out + 1 < capacity; ++i)
        {
            const wchar_t wc = src[i];
            dst[out++] = (wc >= 0 && wc < 0x80) ? static_cast<char>(wc) : '?';
        }
        dst[out] = '\0';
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

        bool Visible() const noexcept { return open_; }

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

    class IdBracket final
    {
    public:
        IdBracket(
            const DMUI_UIAPI* ui,
            DMUI_ClientHandle client,
            const char* id,
            DMUI_Result& firstError) noexcept
            : ui_(ui)
            , client_(client)
        {
            if (ui_ != nullptr && ui_->pushIDString != nullptr && ui_->popID != nullptr)
            {
                const DMUI_Result result = ui_->pushIDString(client_, id);
                RecordResult(result, firstError);
                open_ = result == DMUI_RESULT_OK;
            }
        }

        ~IdBracket()
        {
            if (open_)
            {
                (void)ui_->popID(client_);
            }
        }

        IdBracket(const IdBracket&) = delete;
        IdBracket& operator=(const IdBracket&) = delete;

    private:
        const DMUI_UIAPI* ui_;
        DMUI_ClientHandle client_;
        bool open_{false};
    };
}

namespace StarrySkies
{
    DmuiGeneratorView::DmuiGeneratorView(
        GeneratorPresenter& presenter,
        const DmuiHostBridge& bridge,
        std::filesystem::path userCatalogRoot) noexcept
        : presenter_(&presenter)
        , bridge_(&bridge)
        , userCatalogRoot_(std::move(userCatalogRoot))
    {
        try
        {
            NarrowWideToUtf8(catalogFileName_, sizeof(catalogFileName_), presenter.GetSnapshot().FileName);
            if (catalogFileName_[0] == '\0')
            {
                CopyBounded(catalogFileName_, sizeof(catalogFileName_), "MyStarfield.bin");
            }
            CopyBounded(lastSyncedFileName_, sizeof(lastSyncedFileName_), catalogFileName_);
            CopyBounded(recipeFileName_, sizeof(recipeFileName_), "MyStarfield.recipe.json");
        }
        catch (...)
        {
            CopyBounded(catalogFileName_, sizeof(catalogFileName_), "MyStarfield.bin");
            CopyBounded(lastSyncedFileName_, sizeof(lastSyncedFileName_), catalogFileName_);
            CopyBounded(recipeFileName_, sizeof(recipeFileName_), "MyStarfield.recipe.json");
        }
    }

    DmuiGeneratorView::~DmuiGeneratorView()
    {
        CancelDialogs();
    }

    DmuiPageRegistration DmuiGeneratorView::GetPageRegistration() noexcept
    {
        DmuiPageRegistration registration{};
        registration.id = kPageId;
        registration.displayName = kPageDisplayName;
        registration.summary = nullptr;
        registration.iconName = nullptr;
        registration.draw = &DmuiGeneratorView::PageDrawThunk;
        registration.userData = this;
        registration.sortKey = kPageSortKey;
        registration.kind = DMUI_PAGE_KIND_SETTINGS;
        return registration;
    }

    DmuiPageRegistration DmuiGeneratorView::GetOverlayPageRegistration() noexcept
    {
        DmuiPageRegistration registration{};
        registration.id = kOverlayPageId;
        registration.displayName = kOverlayPageDisplayName;
        registration.summary = nullptr;
        registration.iconName = nullptr;
        registration.draw = &DmuiGeneratorView::OverlayPageDrawThunk;
        registration.userData = this;
        registration.sortKey = kPageSortKey;
        registration.kind = DMUI_PAGE_KIND_OVERLAY;
        return registration;
    }

    std::array<DmuiPageRegistration, 2> DmuiGeneratorView::GetPageRegistrations() noexcept
    {
        return {GetPageRegistration(), GetOverlayPageRegistration()};
    }

    std::array<DmuiActionRegistration, 2> DmuiGeneratorView::GetActionRegistrations() noexcept
    {
        DmuiActionRegistration openAction{};
        openAction.id = kActionOpenId;
        openAction.displayLabel = "$app.open";
        openAction.iconName = nullptr;
        openAction.tooltip = nullptr;
        openAction.sortKey = 0;
        openAction.callback = &DmuiGeneratorView::OpenActionThunk;
        openAction.userData = this;

        DmuiActionRegistration toggleAction{};
        toggleAction.id = kActionTogglePreviewId;
        toggleAction.displayLabel = "$app.togglePreview";
        toggleAction.iconName = nullptr;
        toggleAction.tooltip = nullptr;
        toggleAction.sortKey = 1;
        toggleAction.callback = &DmuiGeneratorView::TogglePreviewActionThunk;
        toggleAction.userData = this;

        return {openAction, toggleAction};
    }

    DMUI_Result DMUI_CALL DmuiGeneratorView::PageDrawThunk(void* userData) noexcept
    {
        auto* self = static_cast<DmuiGeneratorView*>(userData);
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

    DMUI_Result DMUI_CALL DmuiGeneratorView::OverlayPageDrawThunk(void* userData) noexcept
    {
        auto* self = static_cast<DmuiGeneratorView*>(userData);
        if (self == nullptr)
        {
            return DMUI_RESULT_OK;
        }
        try
        {
            return self->DrawOverlayFromBridge();
        }
        catch (...)
        {
            return DMUI_RESULT_CALLBACK_FAILED;
        }
    }

    DMUI_Result DMUI_CALL DmuiGeneratorView::OpenActionThunk(void* userData) noexcept
    {
        auto* self = static_cast<DmuiGeneratorView*>(userData);
        if (self == nullptr)
        {
            return DMUI_RESULT_OK;
        }
        try
        {
            (void)self->OpenGeneratorPage();
            return DMUI_RESULT_OK;
        }
        catch (...)
        {
            return DMUI_RESULT_CALLBACK_FAILED;
        }
    }

    DMUI_Result DMUI_CALL DmuiGeneratorView::TogglePreviewActionThunk(void* userData) noexcept
    {
        auto* self = static_cast<DmuiGeneratorView*>(userData);
        if (self == nullptr)
        {
            return DMUI_RESULT_OK;
        }
        try
        {
            (void)self->TogglePreview();
            return DMUI_RESULT_OK;
        }
        catch (...)
        {
            return DMUI_RESULT_CALLBACK_FAILED;
        }
    }

    DMUI_Result DmuiGeneratorView::DrawFromBridge() noexcept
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
        SyncOverlayLifecycle();
        return DrawForSurface(*api, bridge_->GetAbiMinor(), bridge_->GetClientHandle(), "gen_settings_page");
    }

    DMUI_Result DmuiGeneratorView::DrawOverlayFromBridge() noexcept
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
        SyncOverlayLifecycle();
        return DrawForSurface(*api, bridge_->GetAbiMinor(), bridge_->GetClientHandle(), "gen_preview_overlay");
    }

    DMUI_Result DmuiGeneratorView::Draw(
        const DMUI_HostAPI& api,
        uint32_t abiMinor,
        DMUI_ClientHandle client) noexcept
    {
        return DrawForSurface(api, abiMinor, client, "gen_settings_page");
    }

    DMUI_Result DmuiGeneratorView::DrawForSurface(
        const DMUI_HostAPI& api,
        uint32_t abiMinor,
        DMUI_ClientHandle client,
        const char* surfaceId) noexcept
    {
        try
        {
            if (client == DMUI_INVALID_CLIENT_HANDLE || api.ui == nullptr)
            {
                return DMUI_RESULT_OK;
            }
            activeSurfaceId_ = surfaceId;
            if (!stringsResolved_)
            {
                RefreshStrings(&api, abiMinor);
            }
            const GeneratorViewSnapshot& snapshot = presenter_->GetSnapshot();
            SyncCatalogFileNameFromSnapshot(snapshot);
            if (!statusResolved_ || snapshot.StatusRevision != lastStatusRevision_)
            {
                lastStatusRevision_ = snapshot.StatusRevision;
                statusResolved_ = true;
                if (!snapshot.StatusMessage.empty())
                {
                    CopyBounded(statusText_, sizeof(statusText_), snapshot.StatusMessage.c_str());
                }
                else
                {
                    ResolveTextInto(&api, abiMinor, snapshot.StatusKey.c_str(),
                        statusText_, sizeof(statusText_));
                }
            }

            DMUI_Result firstError = DMUI_RESULT_OK;
            try
            {
                firstError = RenderBody(api, abiMinor, client);
            }
            catch (...)
            {
                return DMUI_RESULT_CALLBACK_FAILED;
            }
            PollActiveDialog(api, client, firstError);
            return firstError;
        }
        catch (...)
        {
            return DMUI_RESULT_CALLBACK_FAILED;
        }
    }

    void DmuiGeneratorView::RefreshStrings(const DMUI_HostAPI* api, uint32_t abiMinor) noexcept
    {
        const auto& fields = GetFieldTable();
        bool hostLanguagePending = false;
        const bool canResolve = api != nullptr && abiMinor >= 2u && api->resolveText != nullptr;

        for (std::size_t index = 0; index < kTotalLabelCount; ++index)
        {
            const char* key = nullptr;
            if (index < FixedLabelCount)
            {
                key = kFixedLabelKeys[index];
            }
            else if (index < kFieldTipBase)
            {
                key = fields[index - kFieldLabelBase].labelKey;
            }
            else
            {
                key = fields[index - kFieldTipBase].tipKey;
            }

            bool resolved = false;
            auto& slot = labelCache_[index];
            if (canResolve)
            {
                const char* textKey = TranslationKeyCStr(key);
                const char* resolveKey = textKey[0] != '\0' ? textKey : key;
                char buffer[kLabelCapacity]{};
                uint32_t required = 0;
                const DMUI_Result result = api->resolveText(
                    DmuiStrings::kOwner.data(),
                    resolveKey,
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
                const char* fallback = EnglishCStr(key);
                std::memcpy(slot.data(), fallback, std::strlen(fallback) + 1);
            }
        }

        stringsResolved_ = !hostLanguagePending;
    }

    bool DmuiGeneratorView::AreStringsResolved() const noexcept
    {
        return stringsResolved_;
    }

    const char* DmuiGeneratorView::Label(std::size_t index) const noexcept
    {
        return labelCache_[index].data();
    }

    void DmuiGeneratorView::SyncCatalogFileNameFromSnapshot(const GeneratorViewSnapshot& snapshot) noexcept
    {
        char current[256]{};
        NarrowWideToUtf8(current, sizeof(current), snapshot.FileName);
        if (std::strcmp(current, lastSyncedFileName_) != 0)
        {
            CopyBounded(catalogFileName_, sizeof(catalogFileName_), current);
            CopyBounded(lastSyncedFileName_, sizeof(lastSyncedFileName_), current);
        }
    }

    DMUI_Result DmuiGeneratorView::RenderBody(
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

        const GeneratorViewSnapshot& snapshot = presenter_->GetSnapshot();
        const auto& fields = GetFieldTable();

        IdBracket idScope(ui, client, activeSurfaceId_, firstError);

        if (api.drawSectionHeader != nullptr)
        {
            RecordResult(api.drawSectionHeader(client, Label(LabelSectionCatalog), 0u), firstError);
        }
        if (statusText_[0] != '\0')
        {
            DrawTextLine(ui, client, statusText_);
        }

        {
            FieldBracket field(api, client, "catalog.active", Label(LabelCatalogActive), nullptr, firstError);
            if (field.Visible())
            {
                char activeLine[512]{};
                if (snapshot.HasActiveCatalog && !snapshot.ActiveMetadata.DisplayName.empty())
                {
                    std::snprintf(
                        activeLine,
                        sizeof(activeLine),
                        "%s (%llu)",
                        snapshot.ActiveMetadata.DisplayName.c_str(),
                        static_cast<unsigned long long>(snapshot.ActiveStarCount));
                }
                else
                {
                    std::snprintf(activeLine, sizeof(activeLine), "%s", Label(LabelCatalogNone));
                }
                DrawTextLine(ui, client, activeLine);

                if (snapshot.HasActiveCatalog
                    && (snapshot.CatalogDirty || snapshot.ActiveSourcePath.empty()))
                {
                    DrawTextLine(ui, client, Label(LabelCatalogUnsaved));
                }
            }
        }

        {
            FieldBracket field(api, client, "catalog.readOnly",
                Label(LabelCatalogReadOnly), Label(LabelCatalogReadOnlyTip), firstError);
            if (field.Visible() && ui->checkbox != nullptr)
            {
                DisabledBracket disabled(ui, client, snapshot.HasActiveCatalog ? 0u : 1u, firstError);
                uint32_t value = snapshot.ReadOnlyLocked ? 1u : 0u;
                uint32_t changed = 0;
                const DMUI_Result result =
                    ui->checkbox(client, "##catalog_readonly", &value, &changed);
                RecordResult(result, firstError);
                if (result == DMUI_RESULT_OK && changed != 0u && snapshot.HasActiveCatalog)
                {
                    if (value == 0u && snapshot.ReadOnlyLocked)
                    {
                        OpenUnlockDialog(api, client);
                    }
                    else if (value != 0u && snapshot.ProtectionUnlocked)
                    {
                        (void)presenter_->Lock();
                    }
                }
            }
        }

        {
            DisabledBracket disabled(ui, client, snapshot.ReadOnlyLocked ? 0u : 1u, firstError);
            if (ui->button != nullptr)
            {
                uint32_t pressed = 0;
                const DMUI_Result result =
                    ui->button(client, Label(LabelCatalogUnlock), DMUI_Vec2{0.0f, 0.0f}, &pressed);
                RecordResult(result, firstError);
                if (result == DMUI_RESULT_OK && pressed != 0u && snapshot.ReadOnlyLocked)
                {
                    OpenUnlockDialog(api, client);
                }
            }
        }

        {
            DisabledBracket disabled(ui, client, HasUserCatalogRoot() ? 0u : 1u, firstError);
            if (ui->button != nullptr)
            {
                uint32_t pressed = 0;
                DMUI_Result result =
                    ui->button(client, Label(LabelCatalogLoadRecipe), DMUI_Vec2{0.0f, 0.0f}, &pressed);
                RecordResult(result, firstError);
                if (result == DMUI_RESULT_OK && pressed != 0u && HasUserCatalogRoot())
                {
                    (void)presenter_->LoadRecipe(BuildRecipePath());
                }
            }
            if (ui->button != nullptr)
            {
                uint32_t pressed = 0;
                DMUI_Result result =
                    ui->button(client, Label(LabelCatalogSaveRecipe), DMUI_Vec2{0.0f, 0.0f}, &pressed);
                RecordResult(result, firstError);
                if (result == DMUI_RESULT_OK && pressed != 0u && HasUserCatalogRoot())
                {
                    OpenConfirmDialog(api, client, DialogPurpose::SaveRecipe,
                        Label(LabelCatalogSaveRecipe), Label(LabelConfirmOverwrite));
                }
            }
        }

        {
            DisabledBracket disabled(ui, client, snapshot.HasActiveCatalog ? 0u : 1u, firstError);
            if (ui->button != nullptr)
            {
                uint32_t pressed = 0;
                DMUI_Result result =
                    ui->button(client, Label(LabelCatalogSaveAs), DMUI_Vec2{0.0f, 0.0f}, &pressed);
                RecordResult(result, firstError);
                if (result == DMUI_RESULT_OK && pressed != 0u && snapshot.HasActiveCatalog)
                {
                    OpenConfirmDialog(api, client, DialogPurpose::SaveAs,
                        Label(LabelCatalogSaveAs), Label(LabelConfirmOverwrite));
                }
            }
            if (ui->button != nullptr)
            {
                uint32_t pressed = 0;
                DMUI_Result result =
                    ui->button(client, Label(LabelCatalogSave), DMUI_Vec2{0.0f, 0.0f}, &pressed);
                RecordResult(result, firstError);
                if (result == DMUI_RESULT_OK && pressed != 0u && snapshot.HasActiveCatalog)
                {
                    OpenConfirmDialog(api, client, DialogPurpose::Save,
                        Label(LabelCatalogSave), Label(LabelConfirmOverwrite));
                }
            }
        }

        {
            DisabledBracket disabled(ui, client, snapshot.CanRevert ? 0u : 1u, firstError);
            if (ui->button != nullptr)
            {
                uint32_t pressed = 0;
                const DMUI_Result result =
                    ui->button(client, Label(LabelCatalogRevertPreview), DMUI_Vec2{0.0f, 0.0f}, &pressed);
                RecordResult(result, firstError);
                if (result == DMUI_RESULT_OK && pressed != 0u && snapshot.CanRevert)
                {
                    OpenConfirmDialog(api, client, DialogPurpose::Revert,
                        Label(LabelCatalogRevertPreview), Label(LabelConfirmRevert));
                }
            }
        }

        {
            FieldBracket field(api, client, "catalog.fileName", Label(LabelCommonFileName), nullptr, firstError);
            if (field.Visible() && ui->inputText != nullptr)
            {
                uint32_t changed = 0;
                const DMUI_Result result = ui->inputText(client, "##catalog_file_name",
                    catalogFileName_, static_cast<uint32_t>(sizeof(catalogFileName_)),
                    DMUI_UI_INPUT_TEXT_FLAGS_NONE, &changed);
                RecordResult(result, firstError);
                if (result == DMUI_RESULT_OK && changed != 0u)
                {
                    CopyBounded(lastSyncedFileName_, sizeof(lastSyncedFileName_), catalogFileName_);
                    try
                    {
                        (void)presenter_->SetFileName(WideFromUtf8(catalogFileName_));
                    }
                    catch (...)
                    {
                    }
                }
            }
        }

        {
            FieldBracket field(api, client, "catalog.recipeFileName",
                Label(LabelCommonFileName), Label(LabelCatalogLoadRecipe), firstError);
            if (field.Visible() && ui->inputText != nullptr)
            {
                uint32_t changed = 0;
                const DMUI_Result result = ui->inputText(client, "##recipe_file_name",
                    recipeFileName_, static_cast<uint32_t>(sizeof(recipeFileName_)),
                    DMUI_UI_INPUT_TEXT_FLAGS_NONE, &changed);
                RecordResult(result, firstError);
            }
        }

        if (api.drawSectionHeader != nullptr)
        {
            RecordResult(api.drawSectionHeader(client, Label(LabelSectionRotation), 0u), firstError);
        }
        for (uint32_t axis = 0; axis < 3; ++axis)
        {
            DrawRotationField(api, client, axis,
                snapshot.HasActiveCatalog && !snapshot.ReadOnlyLocked, firstError);
        }

        const FieldGroup groups[3] = {
            FieldGroup::Main, FieldGroup::Advanced, FieldGroup::Galactic};
        const std::size_t groupLabels[3] = {
            LabelSectionMain, LabelSectionAdvanced, LabelSectionGalactic};

        for (std::size_t groupIndex = 0; groupIndex < 3; ++groupIndex)
        {
            if (api.drawSectionHeader != nullptr)
            {
                RecordResult(
                    api.drawSectionHeader(client, Label(groupLabels[groupIndex]), 0u), firstError);
            }

            for (std::size_t i = 0; i < kEditableFieldCount; ++i)
            {
                if (fields[i].group == groups[groupIndex])
                {
                    DrawGenerationField(api, client, i, !snapshot.ReadOnlyLocked, firstError);
                }

                if (groups[groupIndex] == FieldGroup::Main && i == 7)
                {
                    if (ui->button != nullptr)
                    {
                        uint32_t pressed = 0;
                        const DMUI_Result result =
                            ui->button(client, Label(LabelGenerationGenerate), DMUI_Vec2{0.0f, 0.0f}, &pressed);
                        RecordResult(result, firstError);
                        if (result == DMUI_RESULT_OK && pressed != 0u)
                        {
                            (void)presenter_->Generate();
                        }
                    }

                    {
                        DisabledBracket cancelDisabled(ui, client,
                            snapshot.State == GenerationState::Generating ? 0u : 1u, firstError);
                        if (ui->button != nullptr)
                        {
                            uint32_t pressed = 0;
                            const DMUI_Result result =
                                ui->button(client, Label(LabelGenerationCancel), DMUI_Vec2{0.0f, 0.0f}, &pressed);
                            RecordResult(result, firstError);
                            if (result == DMUI_RESULT_OK && pressed != 0u
                                && snapshot.State == GenerationState::Generating)
                            {
                                (void)presenter_->CancelGeneration();
                            }
                        }
                    }

                    if (ui->progressBar != nullptr
                        && (snapshot.Progress.has_value()
                            || snapshot.State == GenerationState::Generating
                            || snapshot.State == GenerationState::Cancelling))
                    {
                        float fraction = 0.0f;
                        if (snapshot.Progress.has_value())
                        {
                            fraction = static_cast<float>(std::clamp(*snapshot.Progress, 0.0, 1.0));
                        }
                        const char* overlayText = Label(LabelGenerationGenerating);
                        RecordResult(ui->progressBar(client, fraction,
                            DMUI_Vec2{0.0f, 0.0f}, overlayText, std::strlen(overlayText)), firstError);
                    }
                }
            }
        }

        if (!snapshot.ValidationErrors.empty())
        {
            DrawTextLine(ui, client, Label(LabelErrorInvalidSettings));
            for (const ValidationError& error : snapshot.ValidationErrors)
            {
                char line[1200]{};
                std::snprintf(line, sizeof(line), "%s: %s", error.Field.c_str(), error.Message.c_str());
                DrawTextLine(ui, client, line);
            }
        }

        if (snapshot.LastError.has_value() && !snapshot.LastError->Message.empty())
        {
            DrawTextLine(ui, client, snapshot.LastError->Message.c_str());
        }

        return firstError;
    }

    void DmuiGeneratorView::DrawGenerationField(
        const DMUI_HostAPI& api,
        DMUI_ClientHandle client,
        std::size_t fieldIndex,
        bool enabled,
        DMUI_Result& firstError)
    {
        const auto& fields = GetFieldTable();
        const FieldMeta& meta = fields[fieldIndex];
        const GeneratorViewSnapshot& snapshot = presenter_->GetSnapshot();
        const std::size_t labelIndex = kFieldLabelBase + fieldIndex;
        const std::size_t tipIndex = kFieldTipBase + fieldIndex;

        FieldBracket field(api, client, meta.descriptorId,
            Label(labelIndex), Label(tipIndex), firstError);
        if (!field.Visible())
        {
            return;
        }

        const DMUI_UIAPI* ui = api.ui;
        DisabledBracket disabled(ui, client, enabled ? 0u : 1u, firstError);
        GenerationSettings candidate = snapshot.DraftRecipe.Settings;

        if (meta.kind == FieldKind::SeedInput)
        {
            if (ui != nullptr && ui->inputScalar != nullptr)
            {
                int value = snapshot.DraftRecipe.Settings.*(meta.intMember);
                int step = 1;
                int fastStep = 100;
                uint32_t changed = 0;
                const DMUI_Result result = ui->inputScalar(client,
                    kFieldWidgetIds[fieldIndex], DMUI_UI_DATA_TYPE_S32, &value, sizeof(int),
                    &step, sizeof(step), &fastStep, sizeof(fastStep),
                    "%d", DMUI_UI_INPUT_TEXT_FLAGS_NONE, &changed);
                RecordResult(result, firstError);
                if (result == DMUI_RESULT_OK && changed != 0u && enabled)
                {
                    candidate.*(meta.intMember) = value;
                    (void)presenter_->SetGenerationSettings(candidate);
                }
            }
        }
        else if (meta.kind == FieldKind::IntSlider)
        {
            if (ui != nullptr && ui->sliderScalar != nullptr)
            {
                int value = snapshot.DraftRecipe.Settings.*(meta.intMember);
                int minValue = static_cast<int>(meta.minValue);
                int maxValue = static_cast<int>(meta.maxValue);
                uint32_t changed = 0;
                const DMUI_Result result = ui->sliderScalar(client,
                    kFieldWidgetIds[fieldIndex], DMUI_UI_DATA_TYPE_S32, &value, sizeof(int),
                    &minValue, sizeof(int), &maxValue, sizeof(int),
                    "%d", DMUI_UI_SLIDER_FLAGS_NONE, &changed);
                RecordResult(result, firstError);
                if (result == DMUI_RESULT_OK && changed != 0u && enabled)
                {
                    candidate.*(meta.intMember) = value;
                    (void)presenter_->SetGenerationSettings(candidate);
                }
            }
        }
        else
        {
            if (ui != nullptr && ui->sliderScalar != nullptr)
            {
                float value = snapshot.DraftRecipe.Settings.*(meta.floatMember);
                float minValue = meta.minValue;
                float maxValue = meta.maxValue;
                uint32_t changed = 0;
                const DMUI_Result result = ui->sliderScalar(client,
                    kFieldWidgetIds[fieldIndex], DMUI_UI_DATA_TYPE_FLOAT, &value, sizeof(float),
                    &minValue, sizeof(float), &maxValue, sizeof(float),
                    "%.3f", DMUI_UI_SLIDER_FLAGS_NONE, &changed);
                RecordResult(result, firstError);
                if (result == DMUI_RESULT_OK && changed != 0u && enabled)
                {
                    candidate.*(meta.floatMember) = value;
                    (void)presenter_->SetGenerationSettings(candidate);
                }
            }
        }

        MaybeFieldFeedback(api, client, meta.descriptorId, snapshot, firstError);
    }

    void DmuiGeneratorView::DrawRotationField(
        const DMUI_HostAPI& api,
        DMUI_ClientHandle client,
        uint32_t axisIndex,
        bool enabled,
        DMUI_Result& firstError)
    {
        static constexpr const char* kFieldIds[3] = {
            "metadata.rotationX", "metadata.rotationY", "metadata.rotationZ"};
        static constexpr const char* kWidgetIds[3] = {
            "##gen_rotation_x", "##gen_rotation_y", "##gen_rotation_z"};
        const std::size_t labelIndices[3] = {LabelRotationX, LabelRotationY, LabelRotationZ};

        const GeneratorViewSnapshot& snapshot = presenter_->GetSnapshot();
        FieldBracket field(api, client, kFieldIds[axisIndex], Label(labelIndices[axisIndex]),
            Label(LabelRotationTip), firstError);
        if (!field.Visible())
        {
            return;
        }

        const DMUI_UIAPI* ui = api.ui;
        {
            DisabledBracket disabled(ui, client, enabled ? 0u : 1u, firstError);
            if (ui != nullptr && ui->sliderScalar != nullptr)
            {
                float value = snapshot.ActiveMetadata.Rotation.X;
                if (axisIndex == 1)
                {
                    value = snapshot.ActiveMetadata.Rotation.Y;
                }
                else if (axisIndex == 2)
                {
                    value = snapshot.ActiveMetadata.Rotation.Z;
                }
                float minValue = 0.0f;
                float maxValue = 360.0f;
                uint32_t changed = 0;
                const DMUI_Result result = ui->sliderScalar(client, kWidgetIds[axisIndex],
                    DMUI_UI_DATA_TYPE_FLOAT, &value, sizeof(float),
                    &minValue, sizeof(float), &maxValue, sizeof(float),
                    "%.2f", DMUI_UI_SLIDER_FLAGS_NONE, &changed);
                RecordResult(result, firstError);
                if (result == DMUI_RESULT_OK && changed != 0u && enabled)
                {
                    if (axisIndex == 0)
                    {
                        (void)presenter_->SetRotationX(value);
                    }
                    else if (axisIndex == 1)
                    {
                        (void)presenter_->SetRotationY(value);
                    }
                    else
                    {
                        (void)presenter_->SetRotationZ(value);
                    }
                }
            }
        }

        MaybeFieldFeedback(api, client, kFieldIds[axisIndex], snapshot, firstError);
    }

    void DmuiGeneratorView::MaybeFieldFeedback(
        const DMUI_HostAPI& api,
        DMUI_ClientHandle client,
        const char* fieldId,
        const GeneratorViewSnapshot& snapshot,
        DMUI_Result& firstError) noexcept
    {
        if (api.setFieldFeedback == nullptr || fieldId == nullptr)
        {
            return;
        }

        const std::string* message = nullptr;
        for (const ValidationError& error : snapshot.ValidationErrors)
        {
            if (error.Field == fieldId && !error.Message.empty())
            {
                message = &error.Message;
                break;
            }
        }
        if (message == nullptr && snapshot.LastError.has_value()
            && snapshot.LastError->Field.has_value()
            && *snapshot.LastError->Field == fieldId
            && !snapshot.LastError->Message.empty())
        {
            message = &snapshot.LastError->Message;
        }
        if (message == nullptr)
        {
            return;
        }

        char buffer[1024]{};
        CopyBounded(buffer, sizeof(buffer), message->c_str());
        DMUI_FieldFeedback feedback{};
        feedback.severity = DMUI_FIELD_FEEDBACK_SEVERITY_ERROR;
        feedback.message = buffer;
        RecordResult(api.setFieldFeedback(client, &feedback), firstError);
    }

    bool DmuiGeneratorView::HasUserCatalogRoot() const noexcept
    {
        if (!userCatalogRoot_.empty())
        {
            return true;
        }
        const GeneratorViewSnapshot& snapshot = presenter_->GetSnapshot();
        return snapshot.BrowserRoot == CatalogBrowserRoot::User && !snapshot.CurrentRootPath.empty();
    }

    std::filesystem::path DmuiGeneratorView::ResolveUserCatalogRoot() const
    {
        if (!userCatalogRoot_.empty())
        {
            return userCatalogRoot_;
        }
        const GeneratorViewSnapshot& snapshot = presenter_->GetSnapshot();
        if (snapshot.BrowserRoot == CatalogBrowserRoot::User)
        {
            return snapshot.CurrentRootPath;
        }
        return std::filesystem::path();
    }

    std::filesystem::path DmuiGeneratorView::BuildCatalogFileNamePath() const
    {
        return std::filesystem::path(WideFromUtf8(catalogFileName_));
    }

    std::filesystem::path DmuiGeneratorView::BuildRecipePath() const
    {
        return ResolveUserCatalogRoot() / std::filesystem::path(WideFromUtf8(recipeFileName_));
    }

    void DmuiGeneratorView::OpenUnlockDialog(const DMUI_HostAPI& api, DMUI_ClientHandle client) noexcept
    {
        char body[1024]{};
        const char* text = Label(LabelConfirmUnlock);
        const char* token = std::strstr(text, "{name}");
        if (token != nullptr)
        {
            const std::size_t prefixLength = static_cast<std::size_t>(token - text);
            CopyBounded(body, sizeof(body), "");
            const std::size_t maxPrefix = prefixLength < sizeof(body) - 1 ? prefixLength : sizeof(body) - 1;
            std::memcpy(body, text, maxPrefix);
            body[maxPrefix] = '\0';

            const GeneratorViewSnapshot& snapshot = presenter_->GetSnapshot();
            const char* name = (snapshot.HasActiveCatalog && !snapshot.ActiveMetadata.DisplayName.empty())
                ? snapshot.ActiveMetadata.DisplayName.c_str()
                : Label(LabelCatalogNone);
            char nameBuffer[256]{};
            CopyBounded(nameBuffer, sizeof(nameBuffer), name);
            const std::size_t used = std::strlen(body);
            const std::size_t nameLength = std::strlen(nameBuffer);
            if (used + nameLength < sizeof(body))
            {
                std::memcpy(body + used, nameBuffer, nameLength + 1);
            }

            const char* suffix = token + 6;
            const std::size_t after = std::strlen(body);
            const std::size_t suffixLength = std::strlen(suffix);
            if (after + suffixLength < sizeof(body))
            {
                std::memcpy(body + after, suffix, suffixLength + 1);
            }
        }
        else
        {
            CopyBounded(body, sizeof(body), text);
        }

        OpenConfirmDialog(api, client, DialogPurpose::Unlock,
            Label(LabelCatalogUnlock), body);
    }

    void DmuiGeneratorView::OpenConfirmDialog(
        const DMUI_HostAPI& api,
        DMUI_ClientHandle client,
        DialogPurpose purpose,
        const char* title,
        const char* body) noexcept
    {
        if (activeDialog_ != DMUI_INVALID_DIALOG_HANDLE || api.requestDialog == nullptr)
        {
            return;
        }

        char titleBuffer[512]{};
        char bodyBuffer[1024]{};
        CopyBounded(titleBuffer, sizeof(titleBuffer), title);
        CopyBounded(bodyBuffer, sizeof(bodyBuffer), body);
        CopyBounded(dialogTitle_, sizeof(dialogTitle_), titleBuffer);
        CopyBounded(dialogBody_, sizeof(dialogBody_), bodyBuffer);

        const char* acceptLabel = Label(LabelCommonOverwrite);
        if (purpose == DialogPurpose::Unlock)
        {
            acceptLabel = Label(LabelCatalogUnlock);
        }
        else if (purpose == DialogPurpose::Revert)
        {
            acceptLabel = Label(LabelCommonRevert);
        }

        DMUI_DialogDescriptor descriptor{};
        descriptor.kind = DMUI_DIALOG_KIND_CONFIRM;
        descriptor.title = dialogTitle_;
        descriptor.body = dialogBody_;
        descriptor.acceptLabel = acceptLabel;
        descriptor.cancelLabel = Label(LabelCommonCancel);
        descriptor.hint = nullptr;
        descriptor.initialText = nullptr;
        descriptor.maximumTextBytes = 0;

        DMUI_DialogHandle handle = DMUI_INVALID_DIALOG_HANDLE;
        const DMUI_Result result = api.requestDialog(client, &descriptor, &handle);
        if (result == DMUI_RESULT_OK && handle != DMUI_INVALID_DIALOG_HANDLE)
        {
            activeDialog_ = handle;
            pendingPurpose_ = purpose;
            dialogApi_ = &api;
            dialogClient_ = client;
        }
    }

    void DmuiGeneratorView::PollActiveDialog(
        const DMUI_HostAPI& api,
        DMUI_ClientHandle client,
        DMUI_Result& firstError) noexcept
    {
        if (activeDialog_ == DMUI_INVALID_DIALOG_HANDLE)
        {
            return;
        }
        if (api.pollDialogEvent == nullptr)
        {
            if (api.cancelDialog != nullptr)
            {
                (void)api.cancelDialog(client, activeDialog_);
            }
            activeDialog_ = DMUI_INVALID_DIALOG_HANDLE;
            pendingPurpose_ = DialogPurpose::None;
            return;
        }

        for (uint32_t guard = 0;
            guard < 8u && activeDialog_ != DMUI_INVALID_DIALOG_HANDLE;
            ++guard)
        {
            DMUI_DialogEvent event{};
            const DMUI_Result pollResult =
                api.pollDialogEvent(client, activeDialog_, &event, nullptr, 0);
            if (pollResult != DMUI_RESULT_OK)
            {
                RecordResult(pollResult, firstError);
                if (pollResult != DMUI_RESULT_BUSY)
                {
                    if (api.cancelDialog != nullptr)
                    {
                        (void)api.cancelDialog(client, activeDialog_);
                    }
                    activeDialog_ = DMUI_INVALID_DIALOG_HANDLE;
                    pendingPurpose_ = DialogPurpose::None;
                }
                return;
            }

            if (event.kind == DMUI_DIALOG_EVENT_PENDING)
            {
                return;
            }
            if (event.kind == DMUI_DIALOG_EVENT_CANCELLED
                || event.kind == DMUI_DIALOG_EVENT_COMPLETED)
            {
                activeDialog_ = DMUI_INVALID_DIALOG_HANDLE;
                pendingPurpose_ = DialogPurpose::None;
                return;
            }
            if (event.kind != DMUI_DIALOG_EVENT_SUBMITTED)
            {
                return;
            }

            switch (pendingPurpose_)
            {
            case DialogPurpose::Unlock:
                (void)presenter_->Unlock();
                break;
            case DialogPurpose::Revert:
                (void)presenter_->RevertPreview(true);
                break;
            case DialogPurpose::Save:
                (void)presenter_->Save(true);
                break;
            case DialogPurpose::SaveAs:
                (void)presenter_->SaveAs(BuildCatalogFileNamePath(), true);
                break;
            case DialogPurpose::SaveRecipe:
                (void)presenter_->SaveRecipe(BuildRecipePath(), true);
                break;
            case DialogPurpose::None:
            default:
                break;
            }

            if (api.resolveDialogSubmission == nullptr)
            {
                if (api.cancelDialog != nullptr)
                {
                    (void)api.cancelDialog(client, activeDialog_);
                }
                activeDialog_ = DMUI_INVALID_DIALOG_HANDLE;
                pendingPurpose_ = DialogPurpose::None;
                return;
            }

            const DMUI_Result resolveResult = api.resolveDialogSubmission(
                client, activeDialog_, event.submissionId, 1u, nullptr);
            RecordResult(resolveResult, firstError);
            if (resolveResult != DMUI_RESULT_OK)
            {
                if (api.cancelDialog != nullptr)
                {
                    (void)api.cancelDialog(client, activeDialog_);
                }
                activeDialog_ = DMUI_INVALID_DIALOG_HANDLE;
                pendingPurpose_ = DialogPurpose::None;
                return;
            }
        }
    }

    void DmuiGeneratorView::CancelDialogs() noexcept
    {
        try
        {
            if (activeDialog_ != DMUI_INVALID_DIALOG_HANDLE
                && dialogApi_ != nullptr && dialogApi_->cancelDialog != nullptr)
            {
                (void)dialogApi_->cancelDialog(dialogClient_, activeDialog_);
            }
        }
        catch (...)
        {
        }
        activeDialog_ = DMUI_INVALID_DIALOG_HANDLE;
        pendingPurpose_ = DialogPurpose::None;
        dialogApi_ = nullptr;
        dialogClient_ = DMUI_INVALID_CLIENT_HANDLE;
    }

    bool DmuiGeneratorView::IsDialogActive() const noexcept
    {
        return activeDialog_ != DMUI_INVALID_DIALOG_HANDLE;
    }

    bool DmuiGeneratorView::IsOverlayOpen() const noexcept
    {
        return overlayOpen_;
    }

    DMUI_Result DmuiGeneratorView::OpenGeneratorPage() noexcept
    {
        try
        {
            if (bridge_ == nullptr || bridge_->IsShutdown())
            {
                return DMUI_RESULT_OK;
            }
            const DMUI_PageHandle pageHandle = bridge_->FindPageHandle(kPageId);
            if (pageHandle == DMUI_INVALID_PAGE_HANDLE)
            {
                return DMUI_RESULT_PAGE_NOT_FOUND;
            }
            return bridge_->SelectPage(pageHandle);
        }
        catch (...)
        {
            return DMUI_RESULT_CALLBACK_FAILED;
        }
    }

    DMUI_Result DmuiGeneratorView::TogglePreview() noexcept
    {
        try
        {
            if (bridge_ == nullptr || bridge_->IsShutdown() || !bridge_->IsReady())
            {
                return DMUI_RESULT_OK;
            }
            const bool next = !presenter_->GetPreviewVisible();
            if (next)
            {
                return OpenOverlayInternal(true);
            }
            return CloseOverlayInternal(true);
        }
        catch (...)
        {
            return DMUI_RESULT_CALLBACK_FAILED;
        }
    }

    DMUI_Result DmuiGeneratorView::OpenOverlayInternal(bool persistVisible) noexcept
    {
        if (bridge_ == nullptr)
        {
            return DMUI_RESULT_HOST_NOT_INITIALIZED;
        }
        if (bridge_->GetAbiMinor() < 1u)
        {
            if (persistVisible)
            {
                (void)presenter_->SetPreviewVisible(false);
            }
            return DMUI_RESULT_UNSUPPORTED_ABI;
        }

        const DMUI_PageHandle overlayHandle = GetOverlayHandle();
        if (overlayHandle == DMUI_INVALID_PAGE_HANDLE)
        {
            if (persistVisible)
            {
                (void)presenter_->SetPreviewVisible(false);
            }
            return DMUI_RESULT_PAGE_NOT_FOUND;
        }

        if (persistVisible)
        {
            (void)presenter_->SetPreviewVisible(true);
        }

        DMUI_Result result = bridge_->RequestFrame(overlayHandle);
        if (result != DMUI_RESULT_OK)
        {
            if (persistVisible)
            {
                (void)presenter_->SetPreviewVisible(false);
            }
            return result;
        }

        if (configuredOverlayHandle_ != overlayHandle)
        {
            DMUI_ManagedOverlayOptions options{};
            options.anchor = DMUI_OVERLAY_ANCHOR_TOP_RIGHT;
            options.offset = DMUI_Vec2{24.0f, 24.0f};
            options.size = DMUI_Vec2{420.0f, 0.0f};
            options.minimumSize = DMUI_Vec2{320.0f, 0.0f};
            options.maximumSize = DMUI_Vec2{520.0f, 0.0f};
            options.opacity = 1.0f;
            options.contentScale = 1.0f;
            options.backgroundVisible = 1u;
            options.borderVisible = 1u;
            options.allowArrangement = 1u;

            result = bridge_->ConfigureOverlay(overlayHandle, options);
            if (result != DMUI_RESULT_OK)
            {
                (void)bridge_->ReleaseFrame(overlayHandle);
                if (persistVisible)
                {
                    (void)presenter_->SetPreviewVisible(false);
                }
                return result;
            }
            configuredOverlayHandle_ = overlayHandle;
        }

        result = bridge_->RequestOverlayFocus(overlayHandle);
        if (result != DMUI_RESULT_OK)
        {
            (void)bridge_->ReleaseFrame(overlayHandle);
            if (persistVisible)
            {
                (void)presenter_->SetPreviewVisible(false);
            }
            return result;
        }

        overlayOpen_ = true;
        overlayWasFocused_ = false;
        initialOpenAttempted_ = true;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DmuiGeneratorView::CloseOverlayInternal(bool persistVisible) noexcept
    {
        DMUI_Result firstError = DMUI_RESULT_OK;
        if (bridge_ != nullptr && !bridge_->IsShutdown())
        {
            const DMUI_PageHandle overlayHandle = GetOverlayHandle();
            if (overlayHandle != DMUI_INVALID_PAGE_HANDLE)
            {
                DMUI_Result result = bridge_->ReleaseOverlayFocus(overlayHandle);
                if (result != DMUI_RESULT_OK && result != DMUI_RESULT_UNSUPPORTED_ABI
                    && firstError == DMUI_RESULT_OK)
                {
                    firstError = result;
                }
                result = bridge_->ReleaseFrame(overlayHandle);
                if (result != DMUI_RESULT_OK && result != DMUI_RESULT_UNSUPPORTED_ABI
                    && firstError == DMUI_RESULT_OK)
                {
                    firstError = result;
                }
            }
        }

        if (persistVisible)
        {
            (void)presenter_->SetPreviewVisible(false);
        }
        overlayOpen_ = false;
        overlayWasFocused_ = false;
        return firstError == DMUI_RESULT_OK ? DMUI_RESULT_OK : firstError;
    }

    DMUI_PageHandle DmuiGeneratorView::GetOverlayHandle() noexcept
    {
        if (bridge_ == nullptr)
        {
            return DMUI_INVALID_PAGE_HANDLE;
        }
        if (cachedOverlayHandle_ != DMUI_INVALID_PAGE_HANDLE)
        {
            return cachedOverlayHandle_;
        }
        cachedOverlayHandle_ = bridge_->FindPageHandle(kOverlayPageId);
        return cachedOverlayHandle_;
    }

    void DmuiGeneratorView::SyncOverlayLifecycle() noexcept
    {
        try
        {
            if (bridge_ == nullptr || !bridge_->IsReady())
            {
                return;
            }

            const bool preferredVisible = presenter_->GetPreviewVisible();
            if (preferredVisible && !overlayOpen_ && !initialOpenAttempted_)
            {
                (void)OpenOverlayInternal(false);
            }

            if (overlayOpen_ && bridge_->GetAbiMinor() >= 1u)
            {
                DMUI_OverlayFocusInfo info{};
                const DMUI_PageHandle overlayHandle = GetOverlayHandle();
                if (overlayHandle != DMUI_INVALID_PAGE_HANDLE
                    && bridge_->QueryOverlayFocus(overlayHandle, info) == DMUI_RESULT_OK)
                {
                    if (info.focused != 0u)
                    {
                        overlayWasFocused_ = true;
                    }
                    else if (overlayWasFocused_ && info.endReason != DMUI_OVERLAY_FOCUS_END_NONE)
                    {
                        (void)CloseOverlayInternal(true);
                        initialOpenAttempted_ = true;
                    }
                }
            }
        }
        catch (...)
        {
        }
    }
}
