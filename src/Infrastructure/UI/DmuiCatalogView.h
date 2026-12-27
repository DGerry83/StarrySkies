#pragma once

#include "DmuiHostBridge.h"
#include "Application/Presentation/CatalogBrowserPresenter.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

namespace StarrySkies
{
    struct CatalogViewActionTable
    {
        void* context{nullptr};
        const GeneratorViewSnapshot& (*getSnapshot)(void* context){nullptr};
        bool (*selectRoot)(void* context, CatalogBrowserRoot root){nullptr};
        bool (*refresh)(void* context){nullptr};
        bool (*selectEntry)(void* context, const std::filesystem::path& path){nullptr};
        bool (*setFileName)(void* context, const std::wstring& fileName){nullptr};
        bool (*loadSelected)(void* context){nullptr};
        bool (*save)(void* context, bool overwriteConfirmed){nullptr};
        bool (*saveAs)(void* context, bool overwriteConfirmed){nullptr};
        bool (*deleteSelected)(void* context, bool confirmed){nullptr};
        bool (*unlock)(void* context){nullptr};
        bool (*lock)(void* context){nullptr};
        bool (*revertPreview)(void* context, bool confirmed){nullptr};
    };

    class DmuiCatalogView
    {
    public:
        static constexpr std::size_t kLabelCapacity = 512;
        static constexpr std::size_t kFileNameCapacity = 512;
        static constexpr std::size_t kDialogBodyCapacity = 1024;
        static constexpr std::size_t kDialogTextCapacity = 1024;
        static constexpr std::size_t kStatusCapacity = 1024;
        static constexpr int kMaxDialogPollIterations = 16;

        inline static constexpr char kPageId[] = "catalogs";
        inline static constexpr char kPageDisplayName[] = "$page.catalogs";
        inline static constexpr char kFieldFileName[] = "catalog.fileName";
        inline static constexpr char kFieldRootPath[] = "catalog.rootPath";

        using OpenFolderCallback = void (*)(const std::filesystem::path& root, void* userData);

        DmuiCatalogView(
            CatalogBrowserPresenter& presenter,
            const DmuiHostBridge& bridge,
            OpenFolderCallback openFolder = nullptr,
            void* openFolderContext = nullptr) noexcept;
        DmuiCatalogView(
            const CatalogViewActionTable& actions,
            const DmuiHostBridge* bridge = nullptr,
            OpenFolderCallback openFolder = nullptr,
            void* openFolderContext = nullptr) noexcept;
        virtual ~DmuiCatalogView() = default;

        DmuiCatalogView(const DmuiCatalogView&) = delete;
        DmuiCatalogView& operator=(const DmuiCatalogView&) = delete;
        DmuiCatalogView(DmuiCatalogView&&) = delete;
        DmuiCatalogView& operator=(DmuiCatalogView&&) = delete;

        DmuiPageRegistration GetPageRegistration() noexcept;
        static DMUI_Result DMUI_CALL PageDrawThunk(void* userData) noexcept;

        DMUI_Result DrawFromBridge() noexcept;
        DMUI_Result Draw(const DMUI_HostAPI& api, uint32_t abiMinor, DMUI_ClientHandle client) noexcept;
        void RefreshStrings(const DMUI_HostAPI* api, uint32_t abiMinor) noexcept;
        bool AreStringsResolved() const noexcept;

        DMUI_Result CancelActiveDialog(const DMUI_HostAPI& api, DMUI_ClientHandle client) noexcept;
        bool HasActiveDialog() const noexcept;

    protected:
        virtual DMUI_Result RenderBody(const DMUI_HostAPI& api, uint32_t abiMinor, DMUI_ClientHandle client);

    private:
        enum class LabelIndex : std::size_t
        {
            SectionLabel = 0,
            UserRootLabel,
            GameRootLabel,
            RefreshLabel,
            OpenFolderLabel,
            DirectoryLabel,
            ActiveLabel,
            NoneLabel,
            FileNameLabel,
            LoadLabel,
            SaveLabel,
            SaveAsLabel,
            SaveAsTitleLabel,
            DeleteLabel,
            ReadOnlyLabel,
            ReadOnlyPrefixLabel,
            ReadOnlyTipLabel,
            UnlockLabel,
            RevertLabel,
            UnsavedLabel,
            OverwriteBodyLabel,
            OverwriteAcceptLabel,
            ConfirmUnlockBodyLabel,
            ConfirmDeleteBodyLabel,
            ConfirmRevertBodyLabel,
            CancelLabel,
            RevertAcceptLabel,
            FileNameRequiredErrorLabel,
            FileExtensionErrorLabel,
            LabelCount
        };

        enum class PendingAction
        {
            None = 0,
            Save,
            SaveAs,
            Delete,
            Unlock,
            Revert
        };

        const char* Label(LabelIndex index) const noexcept;
        const GeneratorViewSnapshot& Snapshot() const noexcept;
        void UpdateStatusCache(const DMUI_HostAPI& api, uint32_t abiMinor, const GeneratorViewSnapshot& snapshot) noexcept;
        void SyncFileNameBuffer(const GeneratorViewSnapshot& snapshot);
        void DrawEntries(const DMUI_HostAPI& api, DMUI_ClientHandle client, const GeneratorViewSnapshot& snapshot, DMUI_Result& firstError);
        void OpenConfirmDialog(
            const DMUI_HostAPI& api,
            DMUI_ClientHandle client,
            const char* title,
            const char* bodyTemplate,
            const char* acceptLabel,
            const char* name,
            PendingAction action,
            DMUI_Result& firstError);
        void PollDialog(const DMUI_HostAPI& api, DMUI_ClientHandle client, DMUI_Result& firstError);
        DMUI_Result CancelDialogRaw(const DMUI_HostAPI& api, DMUI_ClientHandle client) noexcept;
        void DispatchConfirmedAction(PendingAction action);
        void ResetDialog() noexcept;
        void DrawFilenameFeedback(const DMUI_HostAPI& api, DMUI_ClientHandle client, DMUI_Result& firstError) noexcept;
        bool InvokeOpenFolder(
            const DMUI_HostAPI& api,
            DMUI_ClientHandle client,
            const GeneratorViewSnapshot& snapshot,
            DMUI_Result& firstError);

        CatalogViewActionTable actions_{};
        const DmuiHostBridge* bridge_{nullptr};
        OpenFolderCallback openFolder_{nullptr};
        void* openFolderContext_{nullptr};
        std::array<std::array<char, kLabelCapacity>, static_cast<std::size_t>(LabelIndex::LabelCount)> labelCache_{};
        bool stringsResolved_{false};
        std::array<char, kStatusCapacity> statusCache_{};
        std::uint64_t cachedStatusRevision_{0};
        bool statusCacheValid_{false};
        std::array<char, kFileNameCapacity> fileNameBuffer_{};
        std::wstring lastSyncedFileName_{};
        bool fileNameSynced_{false};
        bool fileNameValid_{true};
        DMUI_DialogHandle dialogHandle_{DMUI_INVALID_DIALOG_HANDLE};
        PendingAction pendingAction_{PendingAction::None};
        std::array<char, kDialogBodyCapacity> dialogBody_{};
        std::array<char, kDialogTextCapacity> dialogText_{};
    };
}
