#pragma once

#include "IErrorPresenter.h"
#include "IUiPreview.h"
#include "../../Core/Catalog/ValidationResult.h"
#include "../Catalog/CatalogLoader.h"
#include "../Catalog/CatalogSaver.h"
#include "../Catalog/ICatalogRepository.h"
#include "../Generation/GenerationJobQueue.h"
#include "../Generation/IRecipeRepository.h"
#include "../Persistence/IFileSystem.h"
#include "../Settings/SettingsService.h"

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace StarrySkies
{
    enum class CatalogBrowserRoot
    {
        User,
        Game
    };

    struct GeneratorViewSnapshot
    {
        GenerationRecipe DraftRecipe{};
        GenerationState State{GenerationState::Idle};
        std::optional<double> Progress{};
        bool Busy{false};
        bool CanRevert{false};
        bool DraftDirty{false};
        bool CatalogDirty{false};
        bool ProtectionUnlocked{false};
        bool ReadOnlyLocked{false};
        bool HasActiveCatalog{false};
        CatalogMetadata ActiveMetadata{};
        std::size_t ActiveStarCount{0};
        std::filesystem::path ActiveSourcePath{};
        CatalogBrowserRoot BrowserRoot{CatalogBrowserRoot::User};
        CatalogSummaryList BrowserEntries{};
        std::filesystem::path SelectedPath{};
        std::wstring FileName{L"MyStarfield.bin"};
        std::filesystem::path CurrentRootPath{};
        std::string StatusKey{"status.ready"};
        std::string StatusMessage{};
        std::optional<Error> LastError{};
        std::vector<ValidationError> ValidationErrors{};
        std::uint64_t Revision{1};
        std::uint64_t StatusRevision{1};
    };

    class GeneratorPresenter
    {
    public:
        GeneratorPresenter(
            SettingsService& settings,
            GenerationJobQueue& queue,
            ICatalogRepository& catalogRepo,
            CatalogSaver& catalogSaver,
            IRecipeRepository& recipeRepo,
            IFileSystem& fileSystem,
            IUiPreview& preview,
            std::filesystem::path userCatalogRoot,
            std::filesystem::path gameCatalogRoot,
            IErrorPresenter* errorPresenter = nullptr);
        virtual ~GeneratorPresenter();

        GeneratorPresenter(const GeneratorPresenter&) = delete;
        GeneratorPresenter& operator=(const GeneratorPresenter&) = delete;
        GeneratorPresenter(GeneratorPresenter&&) = delete;
        GeneratorPresenter& operator=(GeneratorPresenter&&) = delete;

        const GeneratorViewSnapshot& GetSnapshot() const noexcept;
        GenerationRecipe GetDraftRecipe() const noexcept;

        bool SetGenerationSettings(const GenerationSettings& settings) noexcept;
        bool SetRotation(const EulerDegrees& rotation) noexcept;
        bool SetRotationX(float value) noexcept;
        bool SetRotationY(float value) noexcept;
        bool SetRotationZ(float value) noexcept;

        bool NewCatalog() noexcept;
        bool Generate() noexcept;
        bool CancelGeneration() noexcept;
        Result<Unit> Pump();
        void Shutdown() noexcept;
        bool IsShutdown() const noexcept;
        const std::optional<Error>& LastError() const noexcept;

        const Catalog* GetActiveCatalog() const noexcept;
        const Catalog* GetPreviousCatalog() const noexcept;

        bool GetPreviewVisible() const noexcept;
        bool SetPreviewVisible(bool visible) noexcept;

        bool LoadCatalog(const std::filesystem::path& path) noexcept;
        bool SaveAs(const std::filesystem::path& fileName, bool overwriteConfirmed) noexcept;
        bool Save(bool overwriteConfirmed) noexcept;
        bool RevertPreview(bool confirmed) noexcept;
        bool Unlock() noexcept;
        bool Lock() noexcept;
        bool SetProtectionUnlocked(bool unlocked) noexcept;

        bool LoadRecipe(const std::filesystem::path& path) noexcept;
        bool SaveRecipe(const std::filesystem::path& path, bool overwrite) noexcept;

        bool SelectRoot(CatalogBrowserRoot root) noexcept;
        bool Refresh() noexcept;
        bool SelectEntry(const std::filesystem::path& path) noexcept;
        bool SetFileName(const std::wstring& fileName) noexcept;
        bool LoadSelected() noexcept;
        bool DeleteSelected(bool confirmed) noexcept;
        bool Delete(const std::filesystem::path& path, bool confirmed) noexcept;

        std::filesystem::path CurrentRootPath() const noexcept;

        static bool IsSafeCatalogFileName(const std::filesystem::path& fileName) noexcept;

    private:
        enum class CatalogTaskKind
        {
            Load,
            SaveAs,
            Save,
            Enumerate,
            Delete,
            LoadRecipe,
            SaveRecipe
        };

        struct CatalogTask
        {
            CatalogTaskKind Kind{CatalogTaskKind::Load};
            std::filesystem::path Path{};
            Catalog CatalogCopy{};
            GenerationRecipe RecipeCopy{};
            bool Overwrite{false};
        };

        struct CatalogTaskResult
        {
            CatalogTaskKind Kind{CatalogTaskKind::Load};
            bool Success{false};
            std::filesystem::path RequestedPath{};
            std::filesystem::path SavedPath{};
            std::optional<Catalog> LoadedCatalog{};
            std::optional<GenerationRecipe> RecipeResult{};
            std::optional<Error> ErrorInfo{};
            std::optional<Error> SidecarError{};
            CatalogSummaryList RefreshedEntries{};
            bool HasRefreshedEntries{false};
        };

        bool EnqueueTask(CatalogTask task) noexcept;
        void WorkerMain() noexcept;
        CatalogTaskResult ExecuteTask(const CatalogTask& task) noexcept;
        void ApplyCatalogResult(CatalogTaskResult& result) noexcept;
        void ApplyGeneratedCatalog(Catalog& catalog) noexcept;

        bool IsProtectedActive() const noexcept;
        static bool IsProtectedCatalog(const Catalog& catalog, const std::filesystem::path& gameRoot) noexcept;
        void RefreshSnapshotFields() noexcept;
        void BumpRevision() noexcept;
        void SetStatus(std::string_view key, std::string_view message) noexcept;
        void RecordError(const Error& error, std::string_view statusKey) noexcept;
        bool FailInvalid(const char* field, const std::string& message, ErrorCode code = ErrorCode::InvalidArgument) noexcept;

        SettingsService* settings_;
        GenerationJobQueue* queue_;
        ICatalogRepository* catalogRepo_;
        CatalogSaver* catalogSaver_;
        IRecipeRepository* recipeRepo_;
        IFileSystem* fileSystem_;
        IUiPreview* preview_;
        IErrorPresenter* errorPresenter_;
        std::filesystem::path userCatalogRoot_;
        std::filesystem::path gameCatalogRoot_;

        CatalogLoader catalogLoader_;
        GenerationRecipe draftRecipe_{};
        std::optional<Catalog> activeCatalog_{};
        std::optional<Catalog> previousCatalog_{};
        bool hasGeneratedPreview_{false};
        bool previewVisible_{false};
        bool draftDirty_{false};
        bool catalogDirty_{false};
        bool protectionUnlocked_{false};

        GenerationState generationState_{GenerationState::Idle};
        std::optional<double> progress_{};
        std::optional<double> lastReportedProgress_{};
        GenerationJobId lastSubmittedJobId_{0};
        bool cancelRequestedForJob_{false};
        bool cancellingObserved_{false};

        mutable std::mutex stagedMutex_;
        GenerationJobId stagedJobId_{0};
        std::optional<Catalog> stagedCatalog_{};

        CatalogBrowserRoot browserRoot_{CatalogBrowserRoot::User};
        CatalogSummaryList browserEntries_{};
        std::filesystem::path selectedPath_{};
        std::wstring fileName_{L"MyStarfield.bin"};

        mutable std::mutex workerMutex_;
        std::condition_variable workerCv_;
        std::deque<CatalogTask> pendingTasks_{};
        std::vector<CatalogTaskResult> completedTasks_{};
        std::thread workerThread_;
        bool workerStop_{false};
        std::size_t outstandingTasks_{0};

        std::atomic<bool> shutdown_{false};
        std::uint64_t nextCatalogSequence_{0};
        GeneratorViewSnapshot snapshot_{};
    };
}
