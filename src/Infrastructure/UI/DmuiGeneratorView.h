#pragma once

#include "DmuiHostBridge.h"
#include "Application/Presentation/GeneratorPresenter.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>

namespace StarrySkies
{
    class DmuiGeneratorView
    {
    public:
        static constexpr std::size_t kLabelCapacity = 512;
        inline static constexpr char kPageId[] = "generator";
        inline static constexpr char kPageDisplayName[] = "$page.generator";
        inline static constexpr char kOverlayPageId[] = "generator_preview";
        inline static constexpr char kOverlayPageDisplayName[] = "$page.generator";
        inline static constexpr char kActionOpenId[] = "app.open";
        inline static constexpr char kActionTogglePreviewId[] = "app.togglePreview";
        static constexpr int32_t kPageSortKey = 2;

        DmuiGeneratorView(
            GeneratorPresenter& presenter,
            const DmuiHostBridge& bridge,
            std::filesystem::path userCatalogRoot = {}) noexcept;
        virtual ~DmuiGeneratorView();

        DmuiGeneratorView(const DmuiGeneratorView&) = delete;
        DmuiGeneratorView& operator=(const DmuiGeneratorView&) = delete;
        DmuiGeneratorView(DmuiGeneratorView&&) = delete;
        DmuiGeneratorView& operator=(DmuiGeneratorView&&) = delete;

        DmuiPageRegistration GetPageRegistration() noexcept;
        DmuiPageRegistration GetOverlayPageRegistration() noexcept;
        std::array<DmuiPageRegistration, 2> GetPageRegistrations() noexcept;
        std::array<DmuiActionRegistration, 2> GetActionRegistrations() noexcept;

        static DMUI_Result DMUI_CALL PageDrawThunk(void* userData) noexcept;
        static DMUI_Result DMUI_CALL OverlayPageDrawThunk(void* userData) noexcept;
        static DMUI_Result DMUI_CALL OpenActionThunk(void* userData) noexcept;
        static DMUI_Result DMUI_CALL TogglePreviewActionThunk(void* userData) noexcept;

        DMUI_Result DrawFromBridge() noexcept;
        DMUI_Result DrawOverlayFromBridge() noexcept;
        DMUI_Result Draw(const DMUI_HostAPI& api, uint32_t abiMinor, DMUI_ClientHandle client) noexcept;

        void RefreshStrings(const DMUI_HostAPI* api, uint32_t abiMinor) noexcept;
        bool AreStringsResolved() const noexcept;
        void CancelDialogs() noexcept;

        DMUI_Result OpenGeneratorPage() noexcept;
        DMUI_Result TogglePreview() noexcept;
        bool IsOverlayOpen() const noexcept;
        bool IsDialogActive() const noexcept;

    protected:
        virtual DMUI_Result RenderBody(
            const DMUI_HostAPI& api,
            uint32_t abiMinor,
            DMUI_ClientHandle client);

    private:
        enum class DialogPurpose : uint8_t
        {
            None = 0,
            Unlock,
            Revert,
            Save,
            SaveAs,
            SaveRecipe
        };

        DMUI_Result DrawForSurface(
            const DMUI_HostAPI& api,
            uint32_t abiMinor,
            DMUI_ClientHandle client,
            const char* surfaceId) noexcept;
        void SyncOverlayLifecycle() noexcept;
        DMUI_Result OpenOverlayInternal(bool persistVisible) noexcept;
        DMUI_Result CloseOverlayInternal(bool persistVisible) noexcept;
        DMUI_PageHandle GetOverlayHandle() noexcept;
        bool HasUserCatalogRoot() const noexcept;
        std::filesystem::path ResolveUserCatalogRoot() const;
        std::filesystem::path BuildCatalogFileNamePath() const;
        std::filesystem::path BuildRecipePath() const;
        void SyncCatalogFileNameFromSnapshot(const GeneratorViewSnapshot& snapshot) noexcept;

        void OpenConfirmDialog(
            const DMUI_HostAPI& api,
            DMUI_ClientHandle client,
            DialogPurpose purpose,
            const char* title,
            const char* body) noexcept;
        void OpenUnlockDialog(const DMUI_HostAPI& api, DMUI_ClientHandle client) noexcept;
        void PollActiveDialog(const DMUI_HostAPI& api, DMUI_ClientHandle client, DMUI_Result& firstError) noexcept;

        const char* Label(std::size_t index) const noexcept;
        void DrawGenerationField(
            const DMUI_HostAPI& api,
            DMUI_ClientHandle client,
            std::size_t fieldIndex,
            bool enabled,
            DMUI_Result& firstError);
        void DrawRotationField(
            const DMUI_HostAPI& api,
            DMUI_ClientHandle client,
            uint32_t axisIndex,
            bool enabled,
            DMUI_Result& firstError);
        void MaybeFieldFeedback(
            const DMUI_HostAPI& api,
            DMUI_ClientHandle client,
            const char* fieldId,
            const GeneratorViewSnapshot& snapshot,
            DMUI_Result& firstError) noexcept;

        GeneratorPresenter* presenter_;
        const DmuiHostBridge* bridge_;
        std::filesystem::path userCatalogRoot_{};

        std::array<std::array<char, kLabelCapacity>, 90> labelCache_{};
        bool stringsResolved_{false};

        char statusText_[1024]{};
        uint64_t lastStatusRevision_{0};
        bool statusResolved_{false};

        char catalogFileName_[256]{};
        char lastSyncedFileName_[256]{};
        char recipeFileName_[256]{};

        char dialogTitle_[512]{};
        char dialogBody_[1024]{};
        DMUI_DialogHandle activeDialog_{DMUI_INVALID_DIALOG_HANDLE};
        DialogPurpose pendingPurpose_{DialogPurpose::None};
        const DMUI_HostAPI* dialogApi_{nullptr};
        DMUI_ClientHandle dialogClient_{DMUI_INVALID_CLIENT_HANDLE};

        DMUI_PageHandle cachedOverlayHandle_{DMUI_INVALID_PAGE_HANDLE};
        DMUI_PageHandle configuredOverlayHandle_{DMUI_INVALID_PAGE_HANDLE};
        bool overlayOpen_{false};
        bool overlayWasFocused_{false};
        bool initialOpenAttempted_{false};
        const char* activeSurfaceId_{"gen_settings_page"};
    };
}
