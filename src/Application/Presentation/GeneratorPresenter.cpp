#include "GeneratorPresenter.h"

#include "../../Core/Generation/RecipeValidator.h"

#include <algorithm>
#include <cmath>
#include <cwctype>
#include <exception>
#include <utility>

namespace
{
    bool EqualsIgnoreCaseW(const std::wstring& lhs, const std::wstring& rhs) noexcept
    {
        if (lhs.size() != rhs.size())
        {
            return false;
        }
        for (std::size_t i = 0; i < lhs.size(); ++i)
        {
            if (std::towlower(lhs[i]) != std::towlower(rhs[i]))
            {
                return false;
            }
        }
        return true;
    }

    std::wstring LowerW(std::wstring value)
    {
        std::transform(
            value.begin(),
            value.end(),
            value.begin(),
            [](wchar_t ch)
            {
                return static_cast<wchar_t>(std::towlower(ch));
            });
        return value;
    }

    bool IsSamePathLexical(
        const std::filesystem::path& lhs,
        const std::filesystem::path& rhs) noexcept
    {
        if (lhs.empty() || rhs.empty())
        {
            return false;
        }
        try
        {
            const auto a = std::filesystem::absolute(lhs).lexically_normal();
            const auto b = std::filesystem::absolute(rhs).lexically_normal();
            return EqualsIgnoreCaseW(a.wstring(), b.wstring());
        }
        catch (...)
        {
            return false;
        }
    }

    bool IsPathInsideRoot(
        const std::filesystem::path& candidate,
        const std::filesystem::path& root,
        bool allowRootItself) noexcept
    {
        if (candidate.empty() || root.empty())
        {
            return false;
        }
        try
        {
            const auto c = std::filesystem::absolute(candidate).lexically_normal();
            const auto r = std::filesystem::absolute(root).lexically_normal();
            if (allowRootItself && EqualsIgnoreCaseW(c.wstring(), r.wstring()))
            {
                return true;
            }
            auto cit = c.begin();
            const auto cend = c.end();
            for (auto rit = r.begin(); rit != r.end(); ++rit)
            {
                if (cit == cend || !EqualsIgnoreCaseW(cit->wstring(), rit->wstring()))
                {
                    return false;
                }
                ++cit;
            }
            return cit != cend;
        }
        catch (...)
        {
            return false;
        }
    }

    bool HasExtensionIgnoreCase(const std::filesystem::path& path, const std::wstring& expected) noexcept
    {
        try
        {
            return LowerW(path.extension().wstring()) == LowerW(expected);
        }
        catch (...)
        {
            return false;
        }
    }

    bool IsDotBinPath(const std::filesystem::path& path) noexcept
    {
        return !path.empty() && HasExtensionIgnoreCase(path, L".bin");
    }

    bool IsRecipeJsonPath(const std::filesystem::path& path) noexcept
    {
        try
        {
            if (path.empty() || !HasExtensionIgnoreCase(path, L".json"))
            {
                return false;
            }
            const std::wstring stem = path.stem().wstring();
            return !stem.empty() && stem != L"." && stem != L"..";
        }
        catch (...)
        {
            return false;
        }
    }

    std::filesystem::path SidecarPathFor(const std::filesystem::path& catalogPath)
    {
        return catalogPath.parent_path() / (catalogPath.stem().wstring() + L".recipe.json");
    }

    std::string PathText(const std::filesystem::path& path)
    {
        const auto utf8 = path.generic_u8string();
        return std::string(reinterpret_cast<const char*>(utf8.data()), utf8.size());
    }

    bool IsRotationComponentValid(float value) noexcept
    {
        return value == value && std::isfinite(value) && value >= 0.0F && value <= 360.0F;
    }

    StarrySkies::Error MakeError(
        StarrySkies::ErrorCode code,
        std::string message,
        std::optional<std::filesystem::path> path = std::nullopt,
        std::optional<std::string> field = std::nullopt)
    {
        StarrySkies::Error error;
        error.Code = code;
        error.Message = std::move(message);
        error.Path = std::move(path);
        error.Field = std::move(field);
        return error;
    }

    void ForceVersionOne(StarrySkies::GenerationRecipe& recipe) noexcept
    {
        recipe.SchemaVersion = 1;
        recipe.AlgorithmVersion = 1;
        recipe.Settings.AlgorithmVersion = 1;
    }
}

namespace StarrySkies
{
    GeneratorPresenter::GeneratorPresenter(
        SettingsService& settings,
        GenerationJobQueue& queue,
        ICatalogRepository& catalogRepo,
        CatalogSaver& catalogSaver,
        IRecipeRepository& recipeRepo,
        IFileSystem& fileSystem,
        IUiPreview& preview,
        std::filesystem::path userCatalogRoot,
        std::filesystem::path gameCatalogRoot,
        IErrorPresenter* errorPresenter)
        : settings_(&settings)
        , queue_(&queue)
        , catalogRepo_(&catalogRepo)
        , catalogSaver_(&catalogSaver)
        , recipeRepo_(&recipeRepo)
        , fileSystem_(&fileSystem)
        , preview_(&preview)
        , errorPresenter_(errorPresenter)
        , userCatalogRoot_(std::move(userCatalogRoot))
        , gameCatalogRoot_(std::move(gameCatalogRoot))
        , catalogLoader_(catalogRepo)
    {
        SettingsSnapshot settingsSnapshot = settings_->GetSnapshotCopy();
        previewVisible_ = settingsSnapshot.Ui.PreviewVisible;
        GenerationRecipe initialRecipe = settingsSnapshot.Recipe;
        ForceVersionOne(initialRecipe);
        if (!RecipeValidator::Validate(initialRecipe).HasErrors())
        {
            draftRecipe_ = std::move(initialRecipe);
        }
        else
        {
            draftRecipe_ = GenerationRecipe{};
        }

        if (!settingsSnapshot.ActiveCatalogPath.empty() &&
            IsPathInsideRoot(settingsSnapshot.ActiveCatalogPath, userCatalogRoot_, true))
        {
            selectedPath_ = settingsSnapshot.ActiveCatalogPath;
            fileName_ = selectedPath_.filename().wstring();
        }

        snapshot_.CurrentRootPath = CurrentRootPath();
        snapshot_.DraftRecipe = draftRecipe_;
        RefreshSnapshotFields();

        queue_->SetCatalogListener(
            [this](GenerationJobId jobId, const Catalog& catalog)
            {
                try
                {
                    std::lock_guard<std::mutex> lock(stagedMutex_);
                    if (!shutdown_ && stagedCatalog_.has_value())
                    {
                        return;
                    }
                    if (!shutdown_)
                    {
                        stagedJobId_ = jobId;
                        stagedCatalog_ = catalog;
                    }
                }
                catch (...)
                {
                }
            });

        workerThread_ = std::thread([this]()
        {
            WorkerMain();
        });
    }

    GeneratorPresenter::~GeneratorPresenter()
    {
        Shutdown();
    }

    const GeneratorViewSnapshot& GeneratorPresenter::GetSnapshot() const noexcept
    {
        return snapshot_;
    }

    GenerationRecipe GeneratorPresenter::GetDraftRecipe() const noexcept
    {
        return draftRecipe_;
    }

    bool GeneratorPresenter::IsProtectedCatalog(
        const Catalog& catalog,
        const std::filesystem::path& gameRoot) noexcept
    {
        if (catalog.Metadata.ReadOnly)
        {
            return true;
        }
        return !catalog.SourcePath.empty() &&
            IsPathInsideRoot(catalog.SourcePath, gameRoot, false);
    }

    bool GeneratorPresenter::IsProtectedActive() const noexcept
    {
        return activeCatalog_.has_value() &&
            IsProtectedCatalog(*activeCatalog_, gameCatalogRoot_);
    }

    bool GeneratorPresenter::SetGenerationSettings(const GenerationSettings& settings) noexcept
    {
        if (shutdown_)
        {
            return false;
        }
        if (IsProtectedActive() && !protectionUnlocked_)
        {
            RecordError(
                MakeError(
                    ErrorCode::PermissionDenied,
                    "Catalog is read-only; unlock before editing generation settings.",
                    std::nullopt,
                    std::string("header.flags")),
                "error.readOnly");
            RefreshSnapshotFields();
            return false;
        }

        GenerationRecipe candidate{};
        candidate.Settings = settings;
        ForceVersionOne(candidate);
        const ValidationResult validation = RecipeValidator::Validate(candidate);
        if (validation.HasErrors())
        {
            const ValidationError& first = validation.Errors.front();
            RecordError(
                MakeError(
                    ErrorCode::InvalidArgument,
                    first.Message,
                    std::nullopt,
                    first.Field),
                "error.invalidSettings");
            snapshot_.ValidationErrors = validation.Errors;
            RefreshSnapshotFields();
            return false;
        }

        draftRecipe_ = std::move(candidate);
        draftDirty_ = true;
        try
        {
            settings_->UpdateRecipe(draftRecipe_);
        }
        catch (...)
        {
        }
        snapshot_.ValidationErrors.clear();
        snapshot_.LastError.reset();
        SetStatus(
            "status.generationPending",
            "Generation settings changed. Generate to apply them.");
        RefreshSnapshotFields();
        return true;
    }

    bool GeneratorPresenter::SetRotation(const EulerDegrees& rotation) noexcept
    {
        if (shutdown_ || !activeCatalog_.has_value())
        {
            FailInvalid("metadata.rotation", "No active catalog for rotation edit.");
            RefreshSnapshotFields();
            return false;
        }
        if (IsProtectedActive() && !protectionUnlocked_)
        {
            RecordError(
                MakeError(
                    ErrorCode::PermissionDenied,
                    "Catalog is read-only; unlock before editing rotation.",
                    std::nullopt,
                    std::string("header.flags")),
                "error.readOnly");
            RefreshSnapshotFields();
            return false;
        }

        struct AxisCheck
        {
            float Value;
            const char* Field;
        };
        const AxisCheck axes[] = {
            {rotation.X, "metadata.rotationX"},
            {rotation.Y, "metadata.rotationY"},
            {rotation.Z, "metadata.rotationZ"},
        };
        for (const AxisCheck& axis : axes)
        {
            if (!IsRotationComponentValid(axis.Value))
            {
                RecordError(
                    MakeError(
                        ErrorCode::InvalidArgument,
                        "Rotation must be finite and within [0, 360] degrees.",
                        std::nullopt,
                        std::string(axis.Field)),
                    "error.invalidSettings");
                snapshot_.ValidationErrors = {
                    ValidationError{axis.Field, "Rotation must be finite and within [0, 360] degrees.", std::nullopt}};
                RefreshSnapshotFields();
                return false;
            }
        }

        activeCatalog_->Metadata.Rotation = rotation;
        catalogDirty_ = true;
        snapshot_.ValidationErrors.clear();
        snapshot_.LastError.reset();

        try
        {
            Result<Unit> shown = preview_->ShowPreview(*activeCatalog_);
            if (shown.HasError())
            {
                RecordError(shown.Error(), "status.ready");
            }
        }
        catch (...)
        {
            RecordError(
                MakeError(ErrorCode::Unknown, "Preview handoff failed after rotation edit."),
                "status.ready");
        }
        RefreshSnapshotFields();
        return true;
    }

    bool GeneratorPresenter::SetRotationX(float value) noexcept
    {
        EulerDegrees next = activeCatalog_.has_value()
            ? activeCatalog_->Metadata.Rotation
            : EulerDegrees{};
        next.X = value;
        return SetRotation(next);
    }

    bool GeneratorPresenter::SetRotationY(float value) noexcept
    {
        EulerDegrees next = activeCatalog_.has_value()
            ? activeCatalog_->Metadata.Rotation
            : EulerDegrees{};
        next.Y = value;
        return SetRotation(next);
    }

    bool GeneratorPresenter::SetRotationZ(float value) noexcept
    {
        EulerDegrees next = activeCatalog_.has_value()
            ? activeCatalog_->Metadata.Rotation
            : EulerDegrees{};
        next.Z = value;
        return SetRotation(next);
    }

    bool GeneratorPresenter::NewCatalog() noexcept
    {
        if (shutdown_)
        {
            return false;
        }
        if (snapshot_.Busy || outstandingTasks_ != 0
            || generationState_ == GenerationState::Generating
            || generationState_ == GenerationState::Cancelling)
        {
            FailInvalid("catalog.new", "Finish the current generation or catalog task before creating a new catalog.");
            RefreshSnapshotFields();
            return false;
        }

        try
        {
            if (activeCatalog_.has_value())
            {
                previousCatalog_ = *activeCatalog_;
            }
            else
            {
                previousCatalog_.reset();
            }

            Catalog fresh{};
            ++nextCatalogSequence_;
            if (nextCatalogSequence_ == 0)
            {
                ++nextCatalogSequence_;
            }
            fresh.Id = CatalogId{1, nextCatalogSequence_};
            fresh.Metadata.DisplayName = "Procedural Sky";
            fresh.Metadata.Origin = CatalogOrigin::Procedural;
            fresh.Metadata.ReadOnly = false;
            fresh.Metadata.HasCustomName = true;
            fresh.Metadata.GenerationSeed = draftRecipe_.Settings.Seed;
            fresh.Metadata.SourceName = "TheStars";
            fresh.Metadata.SourceVersion = "1";
            fresh.SourcePath.clear();
            activeCatalog_ = std::move(fresh);
            hasGeneratedPreview_ = true;
            draftDirty_ = true;
            catalogDirty_ = true;
            protectionUnlocked_ = false;
            selectedPath_.clear();
            fileName_ = L"MyStarfield.bin";
            snapshot_.ValidationErrors.clear();
            snapshot_.LastError.reset();

            Result<Unit> shown = preview_->ShowPreview(*activeCatalog_);
            if (shown.HasError())
            {
                RecordError(shown.Error(), "status.ready");
                RefreshSnapshotFields();
                return false;
            }
            SetStatus("status.generationPending", "New procedural catalog ready. Generate to create stars.");
            RefreshSnapshotFields();
            return true;
        }
        catch (...)
        {
            RecordError(MakeError(ErrorCode::Unknown, "Failed to create a new procedural catalog."), "status.ready");
            RefreshSnapshotFields();
            return false;
        }
    }

    bool GeneratorPresenter::Generate() noexcept
    {
        if (shutdown_)
        {
            return false;
        }

        const ValidationResult validation = RecipeValidator::Validate(draftRecipe_);
        if (validation.HasErrors())
        {
            const ValidationError& first = validation.Errors.front();
            RecordError(
                MakeError(ErrorCode::InvalidArgument, first.Message, std::nullopt, first.Field),
                "error.invalidSettings");
            snapshot_.ValidationErrors = validation.Errors;
            RefreshSnapshotFields();
            return false;
        }

        try
        {
            settings_->UpdateRecipe(draftRecipe_);
        }
        catch (...)
        {
        }

        Result<GenerationJobId> submitted = queue_->Submit(draftRecipe_);
        if (submitted.HasError())
        {
            RecordError(submitted.Error(), "error.invalidSettings");
            RefreshSnapshotFields();
            return false;
        }

        lastSubmittedJobId_ = submitted.Value();
        cancelRequestedForJob_ = false;
        cancellingObserved_ = false;
        generationState_ = queue_->State();
        progress_.reset();
        lastReportedProgress_.reset();
        snapshot_.ValidationErrors.clear();
        snapshot_.LastError.reset();
        SetStatus("generation.generating", "Generating...");

        try
        {
            preview_->ShowProgress(std::nullopt);
        }
        catch (...)
        {
        }

        RefreshSnapshotFields();
        return true;
    }

    bool GeneratorPresenter::CancelGeneration() noexcept
    {
        if (shutdown_)
        {
            return false;
        }
        Result<Unit> cancelled = queue_->CancelCurrent();
        if (cancelled.HasError())
        {
            RecordError(cancelled.Error(), "error.generation");
            RefreshSnapshotFields();
            return false;
        }

        generationState_ = queue_->State();
        if (generationState_ == GenerationState::Idle)
        {
            cancelRequestedForJob_ = false;
            cancellingObserved_ = false;
            snapshot_.LastError.reset();
            SetStatus("status.generationCancelled", "Generation cancelled.");
        }
        else
        {
            cancelRequestedForJob_ = true;
        }

        progress_ = queue_->Progress();
        if (progress_ != lastReportedProgress_)
        {
            preview_->ShowProgress(progress_);
            lastReportedProgress_ = progress_;
        }
        RefreshSnapshotFields();
        return true;
    }

    Result<Unit> GeneratorPresenter::Pump()
    {
        if (shutdown_)
        {
            return Result<Unit>::Success(Unit{});
        }

        bool changed = false;
        const GenerationState priorQueueState = queue_->State();

        try
        {
            queue_->Pump();
        }
        catch (...)
        {
            RecordError(MakeError(ErrorCode::Unknown, "Generation pump threw an exception."), "error.generation");
            changed = true;
        }

        std::optional<Catalog> generated;
        GenerationJobId generatedJobId = 0;
        try
        {
            std::lock_guard<std::mutex> lock(stagedMutex_);
            if (stagedCatalog_.has_value())
            {
                generated = std::move(stagedCatalog_);
                generatedJobId = stagedJobId_;
                stagedCatalog_.reset();
                stagedJobId_ = 0;
            }
        }
        catch (...)
        {
        }

        generationState_ = queue_->State();
        progress_ = queue_->Progress();

        if (generated.has_value() && generatedJobId != 0)
        {
            cancelRequestedForJob_ = false;
            cancellingObserved_ = false;
            ApplyGeneratedCatalog(*generated);
            changed = true;
        }
        else
        {
            if (generationState_ == GenerationState::Cancelling)
            {
                cancellingObserved_ = true;
                changed = true;
            }
            if (cancelRequestedForJob_ &&
                (generationState_ == GenerationState::Idle || generationState_ == GenerationState::Error))
            {
                cancelRequestedForJob_ = false;
                cancellingObserved_ = false;
                if (generationState_ == GenerationState::Idle)
                {
                    snapshot_.LastError.reset();
                    SetStatus("status.generationCancelled", "Generation cancelled.");
                }
                changed = true;
            }
            else if (generationState_ == GenerationState::Error &&
                priorQueueState != GenerationState::Error)
            {
                const std::optional<Error> lastError = queue_->LastError();
                if (lastError.has_value())
                {
                    RecordError(*lastError, "error.generation");
                }
                changed = true;
            }
            if (generationState_ != priorQueueState)
            {
                changed = true;
            }
        }

        if (progress_ != lastReportedProgress_)
        {
            try
            {
                preview_->ShowProgress(progress_);
            }
            catch (...)
            {
            }
            lastReportedProgress_ = progress_;
        }

        std::vector<CatalogTaskResult> ready;
        try
        {
            std::lock_guard<std::mutex> lock(workerMutex_);
            ready.swap(completedTasks_);
        }
        catch (...)
        {
        }

        for (CatalogTaskResult& result : ready)
        {
            if (outstandingTasks_ > 0)
            {
                --outstandingTasks_;
            }
            ApplyCatalogResult(result);
            changed = true;
        }

        const bool busyNow =
            generationState_ == GenerationState::Generating ||
            generationState_ == GenerationState::Cancelling ||
            outstandingTasks_ > 0;
        if (snapshot_.State != generationState_ ||
            snapshot_.Progress != progress_ ||
            snapshot_.Busy != busyNow)
        {
            changed = true;
        }

        if (changed)
        {
            RefreshSnapshotFields();
        }

        return Result<Unit>::Success(Unit{});
    }

    void GeneratorPresenter::ApplyGeneratedCatalog(Catalog& catalog) noexcept
    {
        try
        {
            catalog.SourcePath.clear();
            catalog.Metadata.ReadOnly = false;
            ++nextCatalogSequence_;
            if (nextCatalogSequence_ == 0)
            {
                ++nextCatalogSequence_;
            }
            catalog.Id = CatalogId{1, nextCatalogSequence_};

            if (!hasGeneratedPreview_)
            {
                if (activeCatalog_.has_value())
                {
                    previousCatalog_ = *activeCatalog_;
                }
                else
                {
                    previousCatalog_.reset();
                }
            }
            activeCatalog_ = std::move(catalog);
            hasGeneratedPreview_ = true;
            draftDirty_ = false;
            catalogDirty_ = true;
            protectionUnlocked_ = false;

            snapshot_.ValidationErrors.clear();
            snapshot_.LastError.reset();
            SetStatus(
                "status.generationComplete",
                "Generated " + std::to_string(activeCatalog_->Stars.size()) + " stars.");

            Result<Unit> shown = preview_->ShowPreview(*activeCatalog_);
            if (shown.HasError())
            {
                RecordError(shown.Error(), "status.ready");
            }
        }
        catch (...)
        {
            RecordError(
                MakeError(ErrorCode::Unknown, "Failed to publish generated preview."),
                "status.ready");
        }
    }

    void GeneratorPresenter::Shutdown() noexcept
    {
        if (shutdown_.exchange(true))
        {
            return;
        }

        try
        {
            queue_->SetCatalogListener(GenerationJobQueue::CatalogListener{});
            queue_->Shutdown();
        }
        catch (...)
        {
        }

        {
            std::lock_guard<std::mutex> lock(workerMutex_);
            workerStop_ = true;
            pendingTasks_.clear();
        }
        workerCv_.notify_all();

        if (workerThread_.joinable() &&
            workerThread_.get_id() != std::this_thread::get_id())
        {
            try
            {
                workerThread_.join();
            }
            catch (...)
            {
            }
        }

        {
            std::lock_guard<std::mutex> lock(workerMutex_);
            completedTasks_.clear();
            outstandingTasks_ = 0;
        }
        {
            std::lock_guard<std::mutex> lock(stagedMutex_);
            stagedCatalog_.reset();
            stagedJobId_ = 0;
        }

        protectionUnlocked_ = false;
        generationState_ = GenerationState::Idle;
        progress_.reset();
        try
        {
            RefreshSnapshotFields();
        }
        catch (...)
        {
        }
    }

    bool GeneratorPresenter::IsShutdown() const noexcept
    {
        return shutdown_;
    }

    const std::optional<Error>& GeneratorPresenter::LastError() const noexcept
    {
        return snapshot_.LastError;
    }

    const Catalog* GeneratorPresenter::GetActiveCatalog() const noexcept
    {
        return activeCatalog_.has_value() ? &*activeCatalog_ : nullptr;
    }

    const Catalog* GeneratorPresenter::GetPreviousCatalog() const noexcept
    {
        return previousCatalog_.has_value() ? &*previousCatalog_ : nullptr;
    }

    bool GeneratorPresenter::GetPreviewVisible() const noexcept
    {
        return previewVisible_;
    }

    bool GeneratorPresenter::SetPreviewVisible(bool visible) noexcept
    {
        if (previewVisible_ == visible)
        {
            return true;
        }
        try
        {
            UiState ui = settings_->GetSnapshotCopy().Ui;
            ui.PreviewVisible = visible;
            if (!settings_->UpdateUiState(ui))
            {
                return false;
            }
            previewVisible_ = visible;
            return true;
        }
        catch (...)
        {
            return false;
        }
    }

    bool GeneratorPresenter::LoadCatalog(const std::filesystem::path& path) noexcept
    {
        if (shutdown_)
        {
            return false;
        }
        if (!IsDotBinPath(path))
        {
            FailInvalid("fileName", "Catalog path must name a .bin file.");
            RefreshSnapshotFields();
            return false;
        }

        CatalogTask task;
        task.Kind = CatalogTaskKind::Load;
        task.Path = path;
        if (!EnqueueTask(std::move(task)))
        {
            FailInvalid("catalog.queue", "Catalog task could not be queued.", ErrorCode::Unknown);
            RefreshSnapshotFields();
            return false;
        }

        SetStatus("status.loadingCatalog", "Loading catalog...");
        RefreshSnapshotFields();
        return true;
    }

    bool GeneratorPresenter::SaveAs(
        const std::filesystem::path& fileName,
        bool overwriteConfirmed) noexcept
    {
        if (shutdown_)
        {
            return false;
        }
        if (!activeCatalog_.has_value())
        {
            FailInvalid("catalog.activePath", "No active catalog to save.");
            RefreshSnapshotFields();
            return false;
        }
        if (!IsSafeCatalogFileName(fileName))
        {
            const bool emptyName = fileName.empty() || fileName.filename().wstring() == L".bin";
            FailInvalid(
                "fileName",
                emptyName ? "Enter a file name." : "Choose a safe .bin file name under the user catalog directory.",
                ErrorCode::InvalidArgument);
            SetStatus(emptyName ? "error.fileNameRequired" : "error.fileExtension", "Choose a safe .bin file name.");
            RefreshSnapshotFields();
            return false;
        }
        if (IsProtectedActive() && !protectionUnlocked_)
        {
            RecordError(
                MakeError(
                    ErrorCode::PermissionDenied,
                    "Catalog is read-only; unlock before saving a copy.",
                    std::nullopt,
                    std::string("header.flags")),
                "error.readOnly");
            RefreshSnapshotFields();
            return false;
        }

        CatalogTask task;
        task.Kind = CatalogTaskKind::SaveAs;
        task.Path = userCatalogRoot_ / fileName;
        task.CatalogCopy = *activeCatalog_;
        task.CatalogCopy.Metadata.ReadOnly = false;
        task.RecipeCopy = draftRecipe_;
        task.Overwrite = overwriteConfirmed;

        if (!EnqueueTask(std::move(task)))
        {
            FailInvalid("catalog.queue", "Save task could not be queued.", ErrorCode::Unknown);
            RefreshSnapshotFields();
            return false;
        }

        SetStatus("status.savingCatalog", "Saving catalog...");
        RefreshSnapshotFields();
        return true;
    }

    bool GeneratorPresenter::Save(bool overwriteConfirmed) noexcept
    {
        if (shutdown_)
        {
            return false;
        }
        if (!activeCatalog_.has_value())
        {
            FailInvalid("catalog.activePath", "No active catalog to save.");
            RefreshSnapshotFields();
            return false;
        }
        const std::filesystem::path sourcePath = activeCatalog_->SourcePath;
        if (sourcePath.empty())
        {
            RecordError(
                MakeError(
                    ErrorCode::InvalidArgument,
                    "Unsaved catalog requires Save As under the user catalog directory.",
                    std::nullopt,
                    std::string("fileName")),
                "error.saveLocation");
            RefreshSnapshotFields();
            return false;
        }
        if (IsProtectedActive() || activeCatalog_->Metadata.ReadOnly)
        {
            RecordError(
                MakeError(
                    ErrorCode::PermissionDenied,
                    "Protected catalogs cannot be overwritten in place; save an unlocked copy with Save As.",
                    sourcePath,
                    std::string("header.flags")),
                "error.readOnly");
            RefreshSnapshotFields();
            return false;
        }
        if (!IsDotBinPath(sourcePath) ||
            !IsPathInsideRoot(sourcePath, userCatalogRoot_, false))
        {
            RecordError(
                MakeError(
                    ErrorCode::OutsideRoot,
                    "Catalogs must be saved under the Starry Skies user catalog directory.",
                    sourcePath),
                "error.saveLocation");
            RefreshSnapshotFields();
            return false;
        }

        CatalogTask task;
        task.Kind = CatalogTaskKind::Save;
        task.Path = sourcePath;
        task.CatalogCopy = *activeCatalog_;
        task.RecipeCopy = draftRecipe_;
        task.Overwrite = overwriteConfirmed;

        if (!EnqueueTask(std::move(task)))
        {
            FailInvalid("catalog.queue", "Save task could not be queued.", ErrorCode::Unknown);
            RefreshSnapshotFields();
            return false;
        }

        SetStatus("status.savingCatalog", "Saving catalog...");
        RefreshSnapshotFields();
        return true;
    }

    bool GeneratorPresenter::RevertPreview(bool confirmed) noexcept
    {
        if (shutdown_)
        {
            return false;
        }
        if (!confirmed)
        {
            FailInvalid("revert", "Preview revert requires confirmation.");
            RefreshSnapshotFields();
            return false;
        }
        if (!previousCatalog_.has_value())
        {
            FailInvalid("revert", "No previous catalog is available to revert to.");
            RefreshSnapshotFields();
            return false;
        }

        activeCatalog_ = std::move(previousCatalog_);
        previousCatalog_.reset();
        hasGeneratedPreview_ = false;
        protectionUnlocked_ = false;
        catalogDirty_ = activeCatalog_->SourcePath.empty();

        try
        {
            Result<Unit> reverted = preview_->RevertPreview(*activeCatalog_);
            if (reverted.HasError())
            {
                RecordError(reverted.Error(), "status.reverted");
                RefreshSnapshotFields();
                return false;
            }
        }
        catch (...)
        {
            RecordError(MakeError(ErrorCode::Unknown, "Preview revert handoff failed."), "status.reverted");
            RefreshSnapshotFields();
            return false;
        }

        snapshot_.LastError.reset();
        SetStatus("status.reverted", "Reverted to the previous catalog.");
        RefreshSnapshotFields();
        return true;
    }

    bool GeneratorPresenter::Unlock() noexcept
    {
        return SetProtectionUnlocked(true);
    }

    bool GeneratorPresenter::Lock() noexcept
    {
        return SetProtectionUnlocked(false);
    }

    bool GeneratorPresenter::SetProtectionUnlocked(bool unlocked) noexcept
    {
        if (shutdown_ || (unlocked && !activeCatalog_.has_value()))
        {
            return false;
        }
        protectionUnlocked_ = unlocked;
        if (!unlocked)
        {
            snapshot_.LastError.reset();
        }
        RefreshSnapshotFields();
        return true;
    }

    bool GeneratorPresenter::LoadRecipe(const std::filesystem::path& path) noexcept
    {
        if (shutdown_)
        {
            return false;
        }
        if (!IsRecipeJsonPath(path))
        {
            FailInvalid("fileName", "Recipe path must end in .json or .recipe.json.");
            SetStatus("error.fileExtension", "Choose a .json recipe file.");
            RefreshSnapshotFields();
            return false;
        }
        if (!IsPathInsideRoot(path, userCatalogRoot_, false))
        {
            RecordError(
                MakeError(
                    ErrorCode::OutsideRoot,
                    "Recipes must be loaded from the user catalog directory.",
                    path),
                "error.saveLocation");
            RefreshSnapshotFields();
            return false;
        }

        CatalogTask task;
        task.Kind = CatalogTaskKind::LoadRecipe;
        task.Path = path;
        if (!EnqueueTask(std::move(task)))
        {
            FailInvalid("recipe.queue", "Recipe load task could not be queued.", ErrorCode::Unknown);
            RefreshSnapshotFields();
            return false;
        }
        RefreshSnapshotFields();
        return true;
    }

    bool GeneratorPresenter::SaveRecipe(const std::filesystem::path& path, bool overwrite) noexcept
    {
        if (shutdown_)
        {
            return false;
        }
        if (!IsRecipeJsonPath(path))
        {
            FailInvalid("fileName", "Recipe path must end in .json or .recipe.json.");
            SetStatus("error.fileExtension", "Choose a .json recipe file.");
            RefreshSnapshotFields();
            return false;
        }
        if (!IsPathInsideRoot(path, userCatalogRoot_, false))
        {
            RecordError(
                MakeError(
                    ErrorCode::OutsideRoot,
                    "Recipes must be saved under the user catalog directory.",
                    path),
                "error.saveLocation");
            RefreshSnapshotFields();
            return false;
        }

        CatalogTask task;
        task.Kind = CatalogTaskKind::SaveRecipe;
        task.Path = path;
        task.RecipeCopy = draftRecipe_;
        task.Overwrite = overwrite;
        if (!EnqueueTask(std::move(task)))
        {
            FailInvalid("recipe.queue", "Recipe save task could not be queued.", ErrorCode::Unknown);
            RefreshSnapshotFields();
            return false;
        }

        RefreshSnapshotFields();
        return true;
    }

    bool GeneratorPresenter::SelectRoot(CatalogBrowserRoot root) noexcept
    {
        if (shutdown_)
        {
            return false;
        }
        browserRoot_ = root;
        selectedPath_.clear();
        fileName_ = L"MyStarfield.bin";
        return Refresh();
    }

    bool GeneratorPresenter::Refresh() noexcept
    {
        if (shutdown_)
        {
            return false;
        }

        CatalogTask task;
        task.Kind = CatalogTaskKind::Enumerate;
        task.Path = CurrentRootPath();
        if (!EnqueueTask(std::move(task)))
        {
            FailInvalid("browser.queue", "Browser refresh task could not be queued.", ErrorCode::Unknown);
            RefreshSnapshotFields();
            return false;
        }

        RefreshSnapshotFields();
        return true;
    }

    bool GeneratorPresenter::SelectEntry(const std::filesystem::path& path) noexcept
    {
        if (shutdown_ || !IsDotBinPath(path))
        {
            FailInvalid("path", "Select a .bin catalog entry.");
            RefreshSnapshotFields();
            return false;
        }
        selectedPath_ = path;
        fileName_ = path.filename().wstring();
        RefreshSnapshotFields();
        return true;
    }

    bool GeneratorPresenter::SetFileName(const std::wstring& fileName) noexcept
    {
        if (shutdown_)
        {
            return false;
        }
        try
        {
            fileName_ = fileName;
            const bool valid = IsSafeCatalogFileName(std::filesystem::path(fileName));
            RefreshSnapshotFields();
            return valid;
        }
        catch (...)
        {
            return false;
        }
    }

    bool GeneratorPresenter::LoadSelected() noexcept
    {
        if (shutdown_)
        {
            return false;
        }
        if (selectedPath_.empty())
        {
            FailInvalid("path", "Select a catalog to load.");
            RefreshSnapshotFields();
            return false;
        }
        return LoadCatalog(selectedPath_);
    }

    bool GeneratorPresenter::DeleteSelected(bool confirmed) noexcept
    {
        if (shutdown_)
        {
            return false;
        }
        if (selectedPath_.empty())
        {
            FailInvalid("path", "Select a catalog to delete.");
            RefreshSnapshotFields();
            return false;
        }
        return Delete(selectedPath_, confirmed);
    }

    bool GeneratorPresenter::Delete(
        const std::filesystem::path& path,
        bool confirmed) noexcept
    {
        if (shutdown_)
        {
            return false;
        }
        if (!confirmed)
        {
            FailInvalid("path", "Delete requires confirmation.");
            RefreshSnapshotFields();
            return false;
        }
        if (!IsDotBinPath(path))
        {
            FailInvalid("path", "Only .bin catalog files can be deleted.");
            RefreshSnapshotFields();
            return false;
        }
        if (!IsPathInsideRoot(path, userCatalogRoot_, false))
        {
            RecordError(
                MakeError(
                    ErrorCode::OutsideRoot,
                    "Only user catalogs can be deleted.",
                    path),
                "error.saveLocation");
            RefreshSnapshotFields();
            return false;
        }
        if (activeCatalog_.has_value() &&
            IsSamePathLexical(activeCatalog_->SourcePath, path) &&
            activeCatalog_->Metadata.ReadOnly)
        {
            RecordError(
                MakeError(
                    ErrorCode::PermissionDenied,
                    "Catalog is read-only and cannot be deleted.",
                    path,
                    std::string("header.flags")),
                "error.readOnly");
            RefreshSnapshotFields();
            return false;
        }

        CatalogTask task;
        task.Kind = CatalogTaskKind::Delete;
        task.Path = path;
        if (!EnqueueTask(std::move(task)))
        {
            FailInvalid("browser.queue", "Delete task could not be queued.", ErrorCode::Unknown);
            RefreshSnapshotFields();
            return false;
        }

        RefreshSnapshotFields();
        return true;
    }

    std::filesystem::path GeneratorPresenter::CurrentRootPath() const noexcept
    {
        return browserRoot_ == CatalogBrowserRoot::User
            ? userCatalogRoot_
            : gameCatalogRoot_;
    }

    bool GeneratorPresenter::IsSafeCatalogFileName(
        const std::filesystem::path& fileName) noexcept
    {
        try
        {
            if (!IsDotBinPath(fileName))
            {
                return false;
            }
            const std::wstring full = fileName.wstring();
            if (full.size() < 5 || full.size() > 255)
            {
                return false;
            }
            if (fileName.filename().wstring() != full)
            {
                return false;
            }
            if (full.front() == L' ' || full.back() == L' ')
            {
                return false;
            }

            for (const wchar_t ch : full)
            {
                if (ch < 32 || ch == 127)
                {
                    return false;
                }
                switch (ch)
                {
                case L'<':
                case L'>':
                case L':':
                case L'"':
                case L'/':
                case L'\\':
                case L'|':
                case L'?':
                case L'*':
                    return false;
                default:
                    break;
                }
            }

            const std::wstring stem = fileName.stem().wstring();
            if (stem.empty() || stem == L"." || stem == L".." ||
                stem.back() == L' ' || stem.back() == L'.')
            {
                return false;
            }

            std::wstring upperStem = stem;
            std::transform(
                upperStem.begin(),
                upperStem.end(),
                upperStem.begin(),
                [](wchar_t ch)
                {
                    return static_cast<wchar_t>(std::towupper(ch));
                });
            const std::wstring reserved[] = {
                L"CON", L"PRN", L"AUX", L"NUL", L"CONIN$", L"CONOUT$",
                L"COM1", L"COM2", L"COM3", L"COM4", L"COM5",
                L"COM6", L"COM7", L"COM8", L"COM9",
                L"LPT1", L"LPT2", L"LPT3", L"LPT4", L"LPT5",
                L"LPT6", L"LPT7", L"LPT8", L"LPT9",
            };
            for (const std::wstring& name : reserved)
            {
                if (upperStem == name)
                {
                    return false;
                }
            }
            return true;
        }
        catch (...)
        {
            return false;
        }
    }

    bool GeneratorPresenter::EnqueueTask(CatalogTask task) noexcept
    {
        try
        {
            {
                std::lock_guard<std::mutex> lock(workerMutex_);
                if (shutdown_ || workerStop_)
                {
                    return false;
                }
                pendingTasks_.push_back(std::move(task));
                ++outstandingTasks_;
            }
            workerCv_.notify_one();
            return true;
        }
        catch (...)
        {
            return false;
        }
    }

    void GeneratorPresenter::WorkerMain() noexcept
    {
        for (;;)
        {
            CatalogTask task;
            {
                std::unique_lock<std::mutex> lock(workerMutex_);
                workerCv_.wait(lock, [this]()
                {
                    return workerStop_ || !pendingTasks_.empty();
                });
                if (workerStop_)
                {
                    return;
                }
                task = std::move(pendingTasks_.front());
                pendingTasks_.pop_front();
            }

            CatalogTaskResult result;
            try
            {
                result = ExecuteTask(task);
            }
            catch (const std::exception& ex)
            {
                result.Kind = task.Kind;
                result.RequestedPath = task.Path;
                result.Success = false;
                result.ErrorInfo = MakeError(ErrorCode::Unknown, ex.what(), task.Path);
            }
            catch (...)
            {
                result.Kind = task.Kind;
                result.RequestedPath = task.Path;
                result.Success = false;
                result.ErrorInfo = MakeError(ErrorCode::Unknown, "Catalog task threw an unknown exception.", task.Path);
            }

            try
            {
                std::lock_guard<std::mutex> lock(workerMutex_);
                if (!workerStop_)
                {
                    completedTasks_.push_back(std::move(result));
                }
            }
            catch (...)
            {
            }
        }
    }

    GeneratorPresenter::CatalogTaskResult GeneratorPresenter::ExecuteTask(
        const CatalogTask& task) noexcept
    {
        CatalogTaskResult result;
        result.Kind = task.Kind;
        result.RequestedPath = task.Path;

        try
        {
            switch (task.Kind)
            {
            case CatalogTaskKind::Load:
            {
                CatalogLoadState loaded = catalogLoader_.Load(task.Path);
                if (loaded.Status != CatalogState::Ready || !loaded.ActiveCatalog.has_value())
                {
                    result.Success = false;
                    result.ErrorInfo = loaded.Error.value_or(
                        MakeError(ErrorCode::Unknown, "Catalog load failed.", task.Path));
                    return result;
                }

                result.Success = true;
                const std::filesystem::path catalogPath = loaded.ActiveCatalog->SourcePath.empty()
                    ? task.Path
                    : loaded.ActiveCatalog->SourcePath;
                result.LoadedCatalog = std::move(loaded.ActiveCatalog);

                const std::filesystem::path sidecarPath = SidecarPathFor(catalogPath);
                if (fileSystem_->Exists(sidecarPath))
                {
                    Result<GenerationRecipe> sidecar = recipeRepo_->Load(sidecarPath);
                    if (sidecar.HasValue())
                    {
                        result.RecipeResult = sidecar.Value();
                    }
                    else
                    {
                        result.SidecarError = sidecar.Error();
                    }
                }
                return result;
            }

            case CatalogTaskKind::SaveAs:
            case CatalogTaskKind::Save:
            {
                Result<Unit> dirs = fileSystem_->CreateDirectories(task.Path.parent_path());
                if (dirs.HasError())
                {
                    result.Success = false;
                    result.ErrorInfo = dirs.Error();
                    return result;
                }

                Result<SaveReceipt> saved = catalogSaver_->Save(
                    task.Path,
                    task.CatalogCopy,
                    task.Overwrite);
                if (saved.HasError())
                {
                    result.Success = false;
                    result.ErrorInfo = saved.Error();
                    return result;
                }

                result.Success = true;
                result.SavedPath = saved.Value().Path.empty() ? task.Path : saved.Value().Path;
                const std::filesystem::path sidecarPath = SidecarPathFor(result.SavedPath);
                Result<SaveReceipt> recipeSaved = recipeRepo_->Save(
                    sidecarPath,
                    task.RecipeCopy,
                    task.Overwrite);
                if (recipeSaved.HasError())
                {
                    result.SidecarError = recipeSaved.Error();
                }
                return result;
            }

            case CatalogTaskKind::Enumerate:
            {
                Result<CatalogSummaryList> entries = catalogRepo_->Enumerate(task.Path);
                if (entries.HasValue())
                {
                    result.Success = true;
                    result.RefreshedEntries = std::move(entries.Value());
                    result.HasRefreshedEntries = true;
                    return result;
                }
                if (entries.Error().Code == ErrorCode::NotFound)
                {
                    result.Success = true;
                    result.RefreshedEntries.clear();
                    result.HasRefreshedEntries = true;
                    return result;
                }
                result.Success = false;
                result.ErrorInfo = entries.Error();
                return result;
            }

            case CatalogTaskKind::Delete:
            {
                Result<FileLocation> location = fileSystem_->Canonical(task.Path);
                if (location.HasError())
                {
                    result.Success = false;
                    result.ErrorInfo = location.Error();
                    return result;
                }
                if (location.Value().Root != FileRootKind::UserCatalog)
                {
                    result.Success = false;
                    result.ErrorInfo = MakeError(
                        ErrorCode::OutsideRoot,
                        "Only user catalog files can be deleted.",
                        location.Value().Path);
                    return result;
                }
                if (fileSystem_->IsDirectory(location.Value().Path))
                {
                    result.Success = false;
                    result.ErrorInfo = MakeError(
                        ErrorCode::IsDirectory,
                        "Catalog delete target is a directory.",
                        location.Value().Path);
                    return result;
                }

                Result<Unit> deleted = catalogRepo_->Delete(location.Value().Path);
                if (deleted.HasError())
                {
                    result.Success = false;
                    result.ErrorInfo = deleted.Error();
                    return result;
                }

                result.Success = true;
                Result<CatalogSummaryList> entries = catalogRepo_->Enumerate(task.Path.parent_path());
                if (entries.HasValue())
                {
                    result.RefreshedEntries = std::move(entries.Value());
                    result.HasRefreshedEntries = true;
                }
                else if (entries.Error().Code == ErrorCode::NotFound)
                {
                    result.RefreshedEntries.clear();
                    result.HasRefreshedEntries = true;
                }
                return result;
            }

            case CatalogTaskKind::LoadRecipe:
            {
                Result<GenerationRecipe> loaded = recipeRepo_->Load(task.Path);
                if (loaded.HasError())
                {
                    result.Success = false;
                    result.ErrorInfo = loaded.Error();
                    return result;
                }
                result.Success = true;
                result.RecipeResult = loaded.Value();
                return result;
            }

            case CatalogTaskKind::SaveRecipe:
            {
                Result<Unit> dirs = fileSystem_->CreateDirectories(task.Path.parent_path());
                if (dirs.HasError())
                {
                    result.Success = false;
                    result.ErrorInfo = dirs.Error();
                    return result;
                }
                Result<SaveReceipt> saved = recipeRepo_->Save(
                    task.Path,
                    task.RecipeCopy,
                    task.Overwrite);
                if (saved.HasError())
                {
                    result.Success = false;
                    result.ErrorInfo = saved.Error();
                    return result;
                }
                result.Success = true;
                result.SavedPath = saved.Value().Path.empty() ? task.Path : saved.Value().Path;
                return result;
            }
            }
        }
        catch (const std::exception& ex)
        {
            result.Success = false;
            result.ErrorInfo = MakeError(ErrorCode::Unknown, ex.what(), task.Path);
        }
        catch (...)
        {
            result.Success = false;
            result.ErrorInfo = MakeError(ErrorCode::Unknown, "Catalog worker operation failed.", task.Path);
        }
        return result;
    }

    void GeneratorPresenter::ApplyCatalogResult(CatalogTaskResult& result) noexcept
    {
        try
        {
            switch (result.Kind)
            {
            case CatalogTaskKind::Load:
            {
                if (!result.Success || !result.LoadedCatalog.has_value())
                {
                    RecordError(
                        result.ErrorInfo.value_or(MakeError(ErrorCode::Unknown, "Catalog load failed.")),
                        "error.catalogLoad");
                    break;
                }

                Catalog loaded = std::move(*result.LoadedCatalog);
                if (activeCatalog_.has_value())
                {
                    previousCatalog_ = std::move(*activeCatalog_);
                }
                else
                {
                    previousCatalog_.reset();
                }
                activeCatalog_ = std::move(loaded);
                hasGeneratedPreview_ = false;
                protectionUnlocked_ = false;
                catalogDirty_ = false;
                snapshot_.ValidationErrors.clear();

                if (result.RecipeResult.has_value())
                {
                    draftRecipe_ = *result.RecipeResult;
                    ForceVersionOne(draftRecipe_);
                    draftDirty_ = false;
                    settings_->UpdateRecipe(draftRecipe_);
                }

                settings_->UpdateActiveCatalogPath(activeCatalog_->SourcePath);
                selectedPath_ = activeCatalog_->SourcePath;
                fileName_ = selectedPath_.filename().wstring();

                SetStatus(
                    "status.catalogLoaded",
                    "Loaded " + activeCatalog_->Metadata.DisplayName +
                        " (" + std::to_string(activeCatalog_->Stars.size()) + " stars).");

                if (result.SidecarError.has_value())
                {
                    snapshot_.LastError = *result.SidecarError;
                    SetStatus(
                        "status.catalogLoaded",
                        "Catalog loaded; recipe sidecar was invalid and current draft was kept.");
                }

                Result<Unit> shown = preview_->ShowPreview(*activeCatalog_);
                if (shown.HasError())
                {
                    RecordError(shown.Error(), "error.catalogLoad");
                }
                break;
            }

            case CatalogTaskKind::SaveAs:
            case CatalogTaskKind::Save:
            {
                if (!result.Success)
                {
                    RecordError(
                        result.ErrorInfo.value_or(MakeError(ErrorCode::Unknown, "Catalog save failed.")),
                        "error.catalogSave");
                    break;
                }

                const std::filesystem::path savedPath = result.SavedPath.empty()
                    ? result.RequestedPath
                    : result.SavedPath;
                if (activeCatalog_.has_value())
                {
                    activeCatalog_->SourcePath = savedPath;
                    activeCatalog_->Metadata.ReadOnly = false;
                }
                catalogDirty_ = false;
                protectionUnlocked_ = false;
                settings_->UpdateActiveCatalogPath(savedPath);
                selectedPath_ = savedPath;
                fileName_ = savedPath.filename().wstring();

                if (result.SidecarError.has_value())
                {
                    snapshot_.LastError = *result.SidecarError;
                    SetStatus(
                        "status.catalogSaved",
                        "Catalog saved, but recipe sidecar could not be written.");
                }
                else
                {
                    snapshot_.LastError.reset();
                    SetStatus("status.catalogSaved", "Catalog saved to " + PathText(savedPath) + ".");
                }
                break;
            }

            case CatalogTaskKind::Enumerate:
            {
                if (result.Success && result.HasRefreshedEntries)
                {
                    browserEntries_ = std::move(result.RefreshedEntries);
                }
                else if (result.ErrorInfo.has_value())
                {
                    RecordError(*result.ErrorInfo, "status.ready");
                }
                break;
            }

            case CatalogTaskKind::Delete:
            {
                if (!result.Success)
                {
                    RecordError(
                        result.ErrorInfo.value_or(MakeError(ErrorCode::Unknown, "Catalog delete failed.")),
                        "status.ready");
                    break;
                }

                if (IsSamePathLexical(selectedPath_, result.RequestedPath))
                {
                    selectedPath_.clear();
                }
                if (result.HasRefreshedEntries)
                {
                    browserEntries_ = std::move(result.RefreshedEntries);
                }
                snapshot_.LastError.reset();
                SetStatus("status.ready", "Catalog deleted.");
                break;
            }

            case CatalogTaskKind::LoadRecipe:
            {
                if (!result.Success || !result.RecipeResult.has_value())
                {
                    RecordError(
                        result.ErrorInfo.value_or(MakeError(ErrorCode::Unknown, "Recipe load failed.")),
                        "error.recipeLoad");
                    break;
                }

                draftRecipe_ = *result.RecipeResult;
                ForceVersionOne(draftRecipe_);
                draftDirty_ = true;
                settings_->UpdateRecipe(draftRecipe_);
                snapshot_.ValidationErrors.clear();
                snapshot_.LastError.reset();
                SetStatus("status.generationPending", "Recipe loaded. Generate to apply it.");
                break;
            }

            case CatalogTaskKind::SaveRecipe:
            {
                if (!result.Success)
                {
                    RecordError(
                        result.ErrorInfo.value_or(MakeError(ErrorCode::Unknown, "Recipe save failed.")),
                        "error.recipeSave");
                    break;
                }

                snapshot_.LastError.reset();
                SetStatus("status.recipeSaved", "Generation recipe saved.");
                break;
            }
            }
        }
        catch (...)
        {
        }
    }

    void GeneratorPresenter::RefreshSnapshotFields() noexcept
    {
        try
        {
            snapshot_.DraftRecipe = draftRecipe_;
            snapshot_.State = generationState_;
            snapshot_.Progress = progress_;
            snapshot_.Busy =
                generationState_ == GenerationState::Generating ||
                generationState_ == GenerationState::Cancelling ||
                outstandingTasks_ > 0;
            snapshot_.CanRevert = previousCatalog_.has_value();
            snapshot_.DraftDirty = draftDirty_;
            snapshot_.CatalogDirty = catalogDirty_;
            snapshot_.ProtectionUnlocked = protectionUnlocked_;
            snapshot_.ReadOnlyLocked = IsProtectedActive() && !protectionUnlocked_;
            snapshot_.HasActiveCatalog = activeCatalog_.has_value();
            if (activeCatalog_.has_value())
            {
                snapshot_.ActiveMetadata = activeCatalog_->Metadata;
                snapshot_.ActiveStarCount = activeCatalog_->Stars.size();
                snapshot_.ActiveSourcePath = activeCatalog_->SourcePath;
            }
            else
            {
                snapshot_.ActiveMetadata = CatalogMetadata{};
                snapshot_.ActiveStarCount = 0;
                snapshot_.ActiveSourcePath.clear();
            }
            snapshot_.BrowserRoot = browserRoot_;
            snapshot_.BrowserEntries = browserEntries_;
            snapshot_.SelectedPath = selectedPath_;
            snapshot_.FileName = fileName_;
            snapshot_.CurrentRootPath = CurrentRootPath();
            BumpRevision();
        }
        catch (...)
        {
        }
    }

    void GeneratorPresenter::BumpRevision() noexcept
    {
        ++snapshot_.Revision;
        if (snapshot_.Revision == 0)
        {
            snapshot_.Revision = 1;
        }
    }

    void GeneratorPresenter::SetStatus(
        std::string_view key,
        std::string_view message) noexcept
    {
        try
        {
            if (snapshot_.StatusKey != key || snapshot_.StatusMessage != message)
            {
                snapshot_.StatusKey.assign(key.data(), key.size());
                snapshot_.StatusMessage.assign(message.data(), message.size());
                ++snapshot_.StatusRevision;
                if (snapshot_.StatusRevision == 0)
                {
                    snapshot_.StatusRevision = 1;
                }
            }
        }
        catch (...)
        {
        }
    }

    void GeneratorPresenter::RecordError(
        const Error& error,
        std::string_view statusKey) noexcept
    {
        try
        {
            snapshot_.LastError = error;
            SetStatus(statusKey, error.Message);
            if (errorPresenter_ != nullptr)
            {
                errorPresenter_->Notify(error);
            }
        }
        catch (...)
        {
        }
    }

    bool GeneratorPresenter::FailInvalid(
        const char* field,
        const std::string& message,
        ErrorCode code) noexcept
    {
        RecordError(
            MakeError(code, message, std::nullopt, std::string(field)),
            code == ErrorCode::PermissionDenied ? "error.readOnly" : "error.invalidSettings");
        return false;
    }
}
