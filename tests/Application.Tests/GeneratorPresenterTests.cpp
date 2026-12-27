#include "Application/Presentation/GeneratorPresenter.h"

#if defined(_WINDOWS_) || defined(_D3D11_H_) || defined(_F4SE_)
#error "GeneratorPresenter.h must not pull Windows, D3D, or F4SE headers"
#endif

#include "Application/Catalog/CatalogSaver.h"
#include "Application/Generation/GenerationJobQueue.h"
#include "Application/Generation/IGenerationExecutor.h"
#include "Application/Persistence/IAtomicFileWriter.h"
#include "Application/Settings/ISettingsRepository.h"
#include "Core/Catalog/CatalogValidator.h"
#include "Core/Generation/RecipeValidator.h"
#include "Infrastructure/Catalog/StrcCatalogRepository.h"
#include "Infrastructure/Persistence/AtomicFileWriter.h"
#include "Infrastructure/Persistence/JsonRecipeRepository.h"
#include "Infrastructure/Persistence/JsonSettingsRepository.h"
#include "Infrastructure/Persistence/WindowsFileSystem.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <memory>
#include <mutex>
#include <new>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
    std::size_t g_newCalls = 0;
    bool g_countNew = false;
}

void* operator new(std::size_t size)
{
    void* p = std::malloc(size == 0 ? 1 : size);
    if (p == nullptr) throw std::bad_alloc();
    if (g_countNew) ++g_newCalls;
    return p;
}

void* operator new[](std::size_t size)
{
    void* p = std::malloc(size == 0 ? 1 : size);
    if (p == nullptr) throw std::bad_alloc();
    if (g_countNew) ++g_newCalls;
    return p;
}

void* operator new(std::size_t size, std::align_val_t alignment)
{
    void* p = _aligned_malloc(size == 0 ? 1 : size, static_cast<std::size_t>(alignment));
    if (p == nullptr) throw std::bad_alloc();
    if (g_countNew) ++g_newCalls;
    return p;
}

void* operator new[](std::size_t size, std::align_val_t alignment)
{
    void* p = _aligned_malloc(size == 0 ? 1 : size, static_cast<std::size_t>(alignment));
    if (p == nullptr) throw std::bad_alloc();
    if (g_countNew) ++g_newCalls;
    return p;
}

void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }
void operator delete(void* p, std::align_val_t) noexcept { _aligned_free(p); }
void operator delete[](void* p, std::align_val_t) noexcept { _aligned_free(p); }
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept { _aligned_free(p); }

namespace
{
    using namespace StarrySkies;

    static_assert(!std::is_final_v<GeneratorPresenter>);
    static_assert(!std::is_copy_constructible_v<GeneratorPresenter>);
    static_assert(std::is_same_v<decltype(&IUiPreview::ShowPreview),
        Result<Unit> (IUiPreview::*)(const Catalog&)>);
    static_assert(std::is_same_v<decltype(&IUiPreview::RevertPreview),
        Result<Unit> (IUiPreview::*)(const Catalog&)>);
    static_assert(std::is_same_v<decltype(&IUiPreview::ShowProgress),
        Unit (IUiPreview::*)(std::optional<double>) noexcept>);
    static_assert(std::is_same_v<decltype(&GeneratorPresenter::GetSnapshot),
        const GeneratorViewSnapshot& (GeneratorPresenter::*)() const noexcept>);
    static_assert(std::is_same_v<decltype(&GeneratorPresenter::SetGenerationSettings),
        bool (GeneratorPresenter::*)(const GenerationSettings&) noexcept>);
    static_assert(std::is_same_v<decltype(&GeneratorPresenter::SetRotation),
        bool (GeneratorPresenter::*)(const EulerDegrees&) noexcept>);
    static_assert(std::is_same_v<decltype(&GeneratorPresenter::Pump),
        Result<Unit> (GeneratorPresenter::*)()>);
    static_assert(std::is_same_v<decltype(&GeneratorPresenter::Shutdown),
        void (GeneratorPresenter::*)() noexcept>);
    static_assert(std::is_same_v<decltype(&GeneratorPresenter::SaveAs),
        bool (GeneratorPresenter::*)(const std::filesystem::path&, bool) noexcept>);

    int g_failures = 0;
    int g_checks = 0;
    int g_casesPassed = 0;
    int g_casesRun = 0;

    void Expect(bool condition, std::string_view detail)
    {
        ++g_checks;
        if (!condition)
        {
            ++g_failures;
            std::cout << "FAIL_DETAIL: " << detail << '\n';
        }
    }

    void RunCase(const char* name, void (*fn)())
    {
        ++g_casesRun;
        const int failuresBefore = g_failures;
        fn();
        if (g_failures == failuresBefore)
        {
            ++g_casesPassed;
            std::cout << "PASS: " << name << '\n';
        }
        else
        {
            std::cout << "FAIL: " << name << '\n';
        }
    }

    Error MakeTestError(ErrorCode code, const char* message, const char* field = nullptr)
    {
        Error error;
        error.Code = code;
        error.Message = message;
        if (field != nullptr)
        {
            error.Field = std::string(field);
        }
        return error;
    }

    std::filesystem::path TestRoot()
    {
        return std::filesystem::current_path() / "build" / "chunks" / "c26" / "gp-test-output";
    }

    std::filesystem::path FreshCaseDir(const char* name)
    {
        const std::filesystem::path dir = TestRoot() / name;
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        std::filesystem::create_directories(dir, ec);
        return dir;
    }

    bool WriteTextFile(const std::filesystem::path& path, const std::string& text)
    {
        std::ofstream stream(path, std::ios::binary | std::ios::trunc);
        if (!stream)
        {
            return false;
        }
        stream.write(text.data(), static_cast<std::streamsize>(text.size()));
        return static_cast<bool>(stream);
    }

    std::string ReadBinaryFile(const std::filesystem::path& path)
    {
        std::ifstream stream(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
    }

    std::filesystem::path SidecarOf(const std::filesystem::path& binPath)
    {
        return binPath.parent_path() / (binPath.stem().wstring() + L".recipe.json");
    }

    bool WaitUntil(const std::function<bool()>& predicate, int timeoutMs = 5000)
    {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        while (!predicate())
        {
            if (std::chrono::steady_clock::now() >= deadline)
            {
                return false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return true;
    }

    class FakeClock final : public IClock
    {
    public:
        double NowMilliseconds() const override
        {
            std::lock_guard<std::mutex> lock(mutex_);
            ThreadIds.push_back(std::this_thread::get_id());
            return Now;
        }
        void ClearThreads() const
        {
            std::lock_guard<std::mutex> lock(mutex_);
            ThreadIds.clear();
        }
        mutable std::mutex mutex_;
        mutable std::vector<std::thread::id> ThreadIds;
        mutable double Now{1000.0};
    };

    class RecordingSettingsRepository final : public ISettingsRepository
    {
    public:
        explicit RecordingSettingsRepository(ISettingsRepository& inner) : inner_(&inner) {}

        Result<SettingsSnapshot> Load(const std::filesystem::path& path) const override
        {
            return inner_->Load(path);
        }

        Result<SaveReceipt> Save(const std::filesystem::path& path, const SettingsSnapshot& snapshot) const override
        {
            {
                std::lock_guard<std::mutex> lock(mutex_);
                SaveThreads.push_back(std::this_thread::get_id());
            }
            return inner_->Save(path, snapshot);
        }

        Result<BackupReceipt> Backup(const std::filesystem::path& path) const override
        {
            return inner_->Backup(path);
        }

        void ClearThreads() const
        {
            std::lock_guard<std::mutex> lock(mutex_);
            SaveThreads.clear();
        }

        mutable std::mutex mutex_;
        mutable std::vector<std::thread::id> SaveThreads;
        ISettingsRepository* inner_;
    };

    class ThreadRecordingCatalogRepo final : public ICatalogRepository
    {
    public:
        explicit ThreadRecordingCatalogRepo(ICatalogRepository& inner) : inner_(&inner) {}

        Result<Catalog> Load(const std::filesystem::path& path) const override
        {
            Record("Load");
            {
                std::unique_lock<std::mutex> lock(latchMutex_);
                if (BlockLoads)
                {
                    LoadEntered = true;
                    latchCv_.notify_all();
                    latchCv_.wait(lock, [this]() { return !BlockLoads; });
                }
            }
            return inner_->Load(path);
        }

        Result<SaveReceipt> Save(const std::filesystem::path& path, const Catalog& catalog, bool overwrite) const override
        {
            Record("Save");
            return inner_->Save(path, catalog, overwrite);
        }

        Result<CatalogSummaryList> Enumerate(const std::filesystem::path& directory) const override
        {
            Record("Enumerate");
            return inner_->Enumerate(directory);
        }

        Result<Unit> Delete(const std::filesystem::path& path) override
        {
            Record("Delete");
            return inner_->Delete(path);
        }

        void Record(const char* op) const
        {
            std::lock_guard<std::mutex> lock(mutex_);
            Threads.push_back(std::this_thread::get_id());
            Ops.emplace_back(op);
        }

        void ClearThreads() const
        {
            std::lock_guard<std::mutex> lock(mutex_);
            Threads.clear();
            Ops.clear();
        }

        void ReleaseLoads() const
        {
            std::lock_guard<std::mutex> lock(latchMutex_);
            BlockLoads = false;
            latchCv_.notify_all();
        }

        mutable std::mutex mutex_;
        mutable std::vector<std::thread::id> Threads;
        mutable std::vector<std::string> Ops;
        mutable std::mutex latchMutex_;
        mutable std::condition_variable latchCv_;
        mutable bool BlockLoads{false};
        mutable bool LoadEntered{false};
        ICatalogRepository* inner_;
    };

    class RecordingRecipeRepo final : public IRecipeRepository
    {
    public:
        explicit RecordingRecipeRepo(IRecipeRepository& inner) : inner_(&inner) {}

        Result<GenerationRecipe> Load(const std::filesystem::path& path) const override
        {
            RecordThread();
            return inner_->Load(path);
        }

        Result<SaveReceipt> Save(const std::filesystem::path& path, const GenerationRecipe& recipe, bool overwrite) const override
        {
            RecordThread();
            return inner_->Save(path, recipe, overwrite);
        }

        void RecordThread() const
        {
            std::lock_guard<std::mutex> lock(mutex_);
            Threads.push_back(std::this_thread::get_id());
        }

        void ClearThreads() const
        {
            std::lock_guard<std::mutex> lock(mutex_);
            Threads.clear();
        }

        mutable std::mutex mutex_;
        mutable std::vector<std::thread::id> Threads;
        IRecipeRepository* inner_;
    };

    class RecordingFileSystem final : public IFileSystem
    {
    public:
        explicit RecordingFileSystem(IFileSystem& inner) : inner_(&inner) {}

        bool Exists(const std::filesystem::path& path) const override
        {
            RecordThread();
            return inner_->Exists(path);
        }

        bool IsDirectory(const std::filesystem::path& path) const override
        {
            RecordThread();
            return inner_->IsDirectory(path);
        }

        Result<Unit> CreateDirectories(const std::filesystem::path& path) override
        {
            RecordThread();
            return inner_->CreateDirectories(path);
        }

        Result<FileLocation> Canonical(const std::filesystem::path& path) const override
        {
            RecordThread();
            return inner_->Canonical(path);
        }

        Result<Unit> DeleteFile(const std::filesystem::path& path) override
        {
            RecordThread();
            return inner_->DeleteFile(path);
        }

        void RecordThread() const
        {
            std::lock_guard<std::mutex> lock(mutex_);
            Threads.push_back(std::this_thread::get_id());
        }

        void ClearThreads() const
        {
            std::lock_guard<std::mutex> lock(mutex_);
            Threads.clear();
        }

        mutable std::mutex mutex_;
        mutable std::vector<std::thread::id> Threads;
        IFileSystem* inner_;
    };

    class ControlledExecutor final : public IGenerationExecutor
    {
    public:
        struct Job
        {
            GenerationJobId JobId{0};
            GenerationRecipe Recipe{};
            GenerationCompletionCallback Callback{};
        };

        Result<Unit> Start(
            GenerationJobId jobId,
            const GenerationRecipe& recipe,
            GenerationCompletionCallback completion) override
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (FailStarts)
            {
                return Result<Unit>::Failure(MakeTestError(ErrorCode::Unknown, "Executor start rejected", "jobId"));
            }
            Jobs.push_back(Job{jobId, recipe, std::move(completion)});
            return Result<Unit>::Success(Unit{});
        }

        void Cancel(GenerationJobId jobId) noexcept override
        {
            try
            {
                std::lock_guard<std::mutex> lock(mutex_);
                CancelledIds.push_back(jobId);
            }
            catch (...)
            {
            }
        }

        void Shutdown() noexcept override
        {
            std::lock_guard<std::mutex> lock(mutex_);
            ++ShutdownCalls;
        }

        std::optional<Job> FindJob(GenerationJobId jobId) const
        {
            std::lock_guard<std::mutex> lock(mutex_);
            for (const Job& job : Jobs)
            {
                if (job.JobId == jobId)
                {
                    return job;
                }
            }
            return std::nullopt;
        }

        std::size_t JobCount() const
        {
            std::lock_guard<std::mutex> lock(mutex_);
            return Jobs.size();
        }

        mutable std::mutex mutex_;
        std::vector<Job> Jobs;
        std::vector<GenerationJobId> CancelledIds;
        std::size_t ShutdownCalls{0};
        bool FailStarts{false};
    };

    class SpyPreview final : public IUiPreview
    {
    public:
        Result<Unit> ShowPreview(const Catalog& catalog) override
        {
            ShowCalls.push_back(catalog);
            ShowThreads.push_back(std::this_thread::get_id());
            if (FailShows)
            {
                return Result<Unit>::Failure(MakeTestError(ErrorCode::Unknown, "preview handoff failed"));
            }
            return Result<Unit>::Success(Unit{});
        }

        Result<Unit> RevertPreview(const Catalog& previousCatalog) override
        {
            RevertCalls.push_back(previousCatalog);
            RevertThreads.push_back(std::this_thread::get_id());
            return Result<Unit>::Success(Unit{});
        }

        Unit ShowProgress(std::optional<double> progress) noexcept override
        {
            ProgressCalls.push_back(progress);
            return Unit{};
        }

        std::size_t ShowCount() const { return ShowCalls.size(); }
        std::size_t RevertCount() const { return RevertCalls.size(); }

        std::vector<Catalog> ShowCalls;
        std::vector<Catalog> RevertCalls;
        std::vector<std::thread::id> ShowThreads;
        std::vector<std::thread::id> RevertThreads;
        std::vector<std::optional<double>> ProgressCalls;
        bool FailShows{false};
    };

    struct ErrorSink final : IErrorPresenter
    {
        Unit Notify(const Error& error) noexcept override
        {
            Errors.push_back(error);
            return Unit{};
        }
        std::vector<Error> Errors;
    };

    Catalog MakeCatalog(const char* name, std::size_t starCount, bool readOnly = false, std::uint64_t idBase = 1000)
    {
        Catalog catalog;
        catalog.Metadata.DisplayName = name;
        catalog.Metadata.Origin = CatalogOrigin::Procedural;
        catalog.Metadata.ReadOnly = readOnly;
        catalog.Metadata.HasCustomName = true;
        catalog.Metadata.HeroCount = 0;
        catalog.Metadata.GenerationSeed = 777;
        catalog.Metadata.GenerationParams = {1.0F, 2.0F, 3.0F, 4.0F, 5.0F, 6.0F, 7.0F, 8.0F};
        catalog.Metadata.Rotation = EulerDegrees{};
        catalog.Metadata.CreatedUtc = "2026-12-26T00:00:00Z";
        catalog.Metadata.SourceName = "C26 Tests";
        catalog.Metadata.SourceVersion = "1";
        catalog.Metadata.DataLicense = "Test";
        for (std::size_t i = 0; i < starCount; ++i)
        {
            StarRecord star;
            star.Id = SourceRecordId{CatalogOrigin::Procedural, idBase + i};
            star.Direction = Vector3{1.0F, 0.0F, 0.0F};
            star.ApparentMagnitude = 2.0F + static_cast<float>(i) * 0.01F;
            star.Color = Color3{1.0F, 0.9F, 0.8F};
            star.TemperatureK = 5500.0F;
            star.DistancePc = 25.0F;
            star.Spectral = 4;
            star.Hero = false;
            catalog.Stars.push_back(star);
        }
        return catalog;
    }

    GenerationRecipe MakeCustomRecipe()
    {
        GenerationRecipe recipe{};
        GenerationSettings& s = recipe.Settings;
        s.Seed = 4242;
        s.Count = 12000;
        s.HeroCount = 200;
        s.MinMagnitude = -0.5F;
        s.MaxMagnitude = 9.5F;
        s.MainSequenceStrength = 0.7F;
        s.RedGiantFrequency = 0.12F;
        s.ColorSaturation = 1.4F;
        s.MagnitudeBias = 0.3F;
        s.PopulationBias = -0.2F;
        s.Clustering = 0.5F;
        s.DiscFlatness = 0.75F;
        s.DiscFalloff = 4.0F;
        s.BandBoost = 1.5F;
        s.BandSharpness = 25.0F;
        s.BulgeIntensity = 7.0F;
        s.BulgeWidth = 0.6F;
        s.BulgeHeight = 0.45F;
        s.BulgeSoftness = 0.2F;
        s.BulgeNoiseScale = 30.0F;
        s.BulgeNoiseStrength = 0.25F;
        return recipe;
    }

    struct PresenterFixture
    {
        explicit PresenterFixture(
            const char* name,
            const GenerationRecipe& initialRecipe = GenerationRecipe{},
            const std::filesystem::path& activePathOverride = {})
            : Dir(FreshCaseDir(name))
            , UserRoot(Dir / "UserCatalogs")
            , GameRoot(Dir / "GameCatalogs")
            , SettingsDir(Dir / "Settings")
            , SettingsPath(SettingsDir / "settings.json")
            , Fs(ApprovedRoots())
            , Writer(ApprovedRoots())
            , SeedFs(SeedRoots())
            , SeedWriter(SeedRoots())
            , SeedRepo(SeedFs, SeedWriter)
            , StrcRepo(Fs, Writer)
            , RecipeRepo(Fs, Writer)
            , SettingsJsonRepo(Fs, Writer)
            , RecordingFs(Fs)
            , RecordingCatalog(StrcRepo)
            , RecordingRecipes(RecipeRepo)
            , Saver(StrcRepo, RecordingFs, ApprovedRoots())
            , RecordingSettings(SettingsJsonRepo)
            , Settings(RecordingSettings, Clock)
            , ExecutorHolder(std::make_unique<ControlledExecutor>())
            , Queue(*ExecutorHolder)
            , Executor(*ExecutorHolder)
        {
            std::filesystem::create_directories(UserRoot);
            std::filesystem::create_directories(GameRoot);
            std::filesystem::create_directories(SettingsDir);
            Settings.Load(SettingsPath);
            if (Settings.GetSnapshot().Recipe != initialRecipe)
            {
                Settings.UpdateRecipe(initialRecipe);
            }
            if (!activePathOverride.empty())
            {
                Settings.UpdateActiveCatalogPath(activePathOverride);
            }
            Settings.Flush(true);
            Settings.Load(SettingsPath);
            RecordingSettings.ClearThreads();
            RecordingCatalog.ClearThreads();
            RecordingRecipes.ClearThreads();
            RecordingFs.ClearThreads();
        }

        ~PresenterFixture()
        {
            std::error_code ec;
            std::filesystem::remove_all(Dir, ec);
        }

        std::vector<ApprovedRoot> ApprovedRoots() const
        {
            return {
                ApprovedRoot{UserRoot, FileRootKind::UserCatalog, false},
                ApprovedRoot{GameRoot, FileRootKind::BuiltIn, true},
                ApprovedRoot{SettingsDir, FileRootKind::Settings, false},
            };
        }

        std::vector<ApprovedRoot> SeedRoots() const
        {
            return {
                ApprovedRoot{UserRoot, FileRootKind::UserCatalog, false},
                ApprovedRoot{GameRoot, FileRootKind::Settings, false},
            };
        }

        std::unique_ptr<GeneratorPresenter> MakePresenter(const std::filesystem::path& activePath = {})
        {
            const std::filesystem::path userR = UserRoot;
            const std::filesystem::path gameR = GameRoot;
            (void)activePath;
            return std::make_unique<GeneratorPresenter>(
                Settings,
                Queue,
                RecordingCatalog,
                Saver,
                RecordingRecipes,
                RecordingFs,
                Preview,
                userR,
                gameR,
                &Sink);
        }

        bool PumpCatalogUntil(const std::function<bool()>& predicate, int timeoutMs = 5000)
        {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
            while (!predicate())
            {
                Presenter->Pump();
                if (std::chrono::steady_clock::now() >= deadline)
                {
                    return predicate();
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            Presenter->Pump();
            return true;
        }

        std::filesystem::path Dir;
        std::filesystem::path UserRoot;
        std::filesystem::path GameRoot;
        std::filesystem::path SettingsDir;
        std::filesystem::path SettingsPath;
        FakeClock Clock;
        WindowsFileSystem Fs;
        AtomicFileWriter Writer;
        WindowsFileSystem SeedFs;
        AtomicFileWriter SeedWriter;
        StrcCatalogRepository SeedRepo;
        StrcCatalogRepository StrcRepo;
        JsonRecipeRepository RecipeRepo;
        JsonSettingsRepository SettingsJsonRepo;
        RecordingFileSystem RecordingFs;
        ThreadRecordingCatalogRepo RecordingCatalog;
        RecordingRecipeRepo RecordingRecipes;
        CatalogSaver Saver;
        RecordingSettingsRepository RecordingSettings;
        SettingsService Settings;
        std::unique_ptr<ControlledExecutor> ExecutorHolder;
        GenerationJobQueue Queue;
        ControlledExecutor& Executor;
        SpyPreview Preview;
        ErrorSink Sink;
        std::unique_ptr<GeneratorPresenter> Presenter;
    };

    void CaseAll21FieldsAndInvalidPreservation()
    {
        PresenterFixture fx("all21_fields");
        fx.Presenter = fx.MakePresenter();

        struct IntSpec { int GenerationSettings::* Member; int Value; };
        const IntSpec ints[] = {
            {&GenerationSettings::Seed, 987654},
            {&GenerationSettings::Count, 75000},
            {&GenerationSettings::HeroCount, 400},
        };
        for (const IntSpec& spec : ints)
        {
            GenerationSettings input = fx.Presenter->GetDraftRecipe().Settings;
            input.*(spec.Member) = spec.Value;
            input.AlgorithmVersion = 77;
            const bool ok = fx.Presenter->SetGenerationSettings(input);
            Expect(ok, "Valid int field accepted");
            const GenerationSettings& got = fx.Presenter->GetSnapshot().DraftRecipe.Settings;
            Expect(got.*(spec.Member) == spec.Value, "Int field value updated in draft");
            Expect(got.AlgorithmVersion == 1 && fx.Presenter->GetSnapshot().DraftRecipe.AlgorithmVersion == 1,
                "AlgorithmVersion stays fixed at 1");
            Expect(fx.Presenter->GetSnapshot().DraftDirty, "Draft marked dirty after valid edit");
            Expect(fx.Presenter->GetSnapshot().StatusKey == "status.generationPending",
                "Status key generationPending after edit");
        }

        struct FloatSpec { float GenerationSettings::* Member; float Value; };
        const FloatSpec floats[] = {
            {&GenerationSettings::MinMagnitude, -1.5F},
            {&GenerationSettings::MaxMagnitude, 11.0F},
            {&GenerationSettings::MainSequenceStrength, 0.55F},
            {&GenerationSettings::RedGiantFrequency, 0.2F},
            {&GenerationSettings::ColorSaturation, 2.5F},
            {&GenerationSettings::MagnitudeBias, 0.35F},
            {&GenerationSettings::PopulationBias, 0.4F},
            {&GenerationSettings::Clustering, 0.3F},
            {&GenerationSettings::DiscFlatness, 0.9F},
            {&GenerationSettings::DiscFalloff, 6.0F},
            {&GenerationSettings::BandBoost, 3.0F},
            {&GenerationSettings::BandSharpness, 35.0F},
            {&GenerationSettings::BulgeIntensity, 10.0F},
            {&GenerationSettings::BulgeWidth, 0.8F},
            {&GenerationSettings::BulgeHeight, 0.7F},
            {&GenerationSettings::BulgeSoftness, 0.4F},
            {&GenerationSettings::BulgeNoiseScale, 50.0F},
            {&GenerationSettings::BulgeNoiseStrength, 0.5F},
        };
        static_assert(sizeof(floats) / sizeof(floats[0]) + sizeof(ints) / sizeof(ints[0]) == 21,
            "Exactly 21 editable fields");
        for (const FloatSpec& spec : floats)
        {
            GenerationSettings base = fx.Presenter->GetDraftRecipe().Settings;
            if (spec.Member == &GenerationSettings::MinMagnitude)
            {
                base.MaxMagnitude = 9.0F;
            }
            GenerationSettings input = base;
            input.*(spec.Member) = spec.Value;
            const bool ok = fx.Presenter->SetGenerationSettings(input);
            Expect(ok, "Valid float field accepted");
            Expect(fx.Presenter->GetDraftRecipe().Settings.*(spec.Member) == spec.Value,
                "Float field value updated in draft");
        }

        using MutateFn = void (*)(GenerationSettings&);
        const std::vector<std::pair<const char*, MutateFn>> invalidMutations = {
            {"Seed=-1", [](GenerationSettings& s) { s.Seed = -1; }},
            {"Count=0", [](GenerationSettings& s) { s.Count = 0; }},
            {"HeroCount=1", [](GenerationSettings& s) { s.HeroCount = 1; }},
            {"MinMagnitude=-5", [](GenerationSettings& s) { s.MinMagnitude = -5.0F; }},
            {"MaxMagnitude=1", [](GenerationSettings& s) { s.MaxMagnitude = 1.0F; }},
            {"MainSequence=2", [](GenerationSettings& s) { s.MainSequenceStrength = 2.0F; }},
            {"RedGiant=-0.1", [](GenerationSettings& s) { s.RedGiantFrequency = -0.1F; }},
            {"Saturation=0.1", [](GenerationSettings& s) { s.ColorSaturation = 0.1F; }},
            {"MagBias=0", [](GenerationSettings& s) { s.MagnitudeBias = 0.0F; }},
            {"PopBias=2", [](GenerationSettings& s) { s.PopulationBias = 2.0F; }},
            {"Clustering=-1", [](GenerationSettings& s) { s.Clustering = -1.0F; }},
            {"DiscFlatness=2", [](GenerationSettings& s) { s.DiscFlatness = 2.0F; }},
            {"DiscFalloff=0", [](GenerationSettings& s) { s.DiscFalloff = 0.0F; }},
            {"BandBoost=-1", [](GenerationSettings& s) { s.BandBoost = -1.0F; }},
            {"BandSharpness=0", [](GenerationSettings& s) { s.BandSharpness = 0.0F; }},
            {"BulgeIntensity=-1", [](GenerationSettings& s) { s.BulgeIntensity = -1.0F; }},
            {"BulgeWidth=0", [](GenerationSettings& s) { s.BulgeWidth = 0.0F; }},
            {"BulgeHeight=0", [](GenerationSettings& s) { s.BulgeHeight = 0.0F; }},
            {"BulgeSoftness=2", [](GenerationSettings& s) { s.BulgeSoftness = 2.0F; }},
            {"BulgeNoiseScale=-1", [](GenerationSettings& s) { s.BulgeNoiseScale = -1.0F; }},
            {"BulgeNoiseStrength=2", [](GenerationSettings& s) { s.BulgeNoiseStrength = 2.0F; }},
        };
        static_assert(std::is_same_v<std::vector<std::pair<const char*, MutateFn>>::size_type, std::vector<int>::size_type>);
        Expect(invalidMutations.size() == 21, "21 invalid mutations cover every editable field");

        for (const auto& entry : invalidMutations)
        {
            const GenerationSettings before = fx.Presenter->GetDraftRecipe().Settings;
            GenerationSettings bad = before;
            entry.second(bad);
            const bool ok = fx.Presenter->SetGenerationSettings(bad);
            Expect(!ok, std::string("Invalid edit rejected: ") + entry.first);
            Expect(fx.Presenter->GetDraftRecipe().Settings == before,
                std::string("Last-valid draft preserved: ") + entry.first);
            Expect(fx.Presenter->LastError().has_value() && !fx.Presenter->GetSnapshot().ValidationErrors.empty(),
                "Validation errors and LastError recorded");
        }

        GenerationSettings cross = fx.Presenter->GetDraftRecipe().Settings;
        cross.MinMagnitude = 2.0F;
        cross.MaxMagnitude = 3.0F;
        Expect(!fx.Presenter->SetGenerationSettings(cross), "Cross-field magnitude separation enforced");

        GenerationSettings crossCount = fx.Presenter->GetDraftRecipe().Settings;
        crossCount.Count = 40;
        crossCount.HeroCount = 20;
        Expect(!fx.Presenter->SetGenerationSettings(crossCount), "Cross-field HeroCount <= Count/4 enforced");

        GenerationSettings nanSettings = fx.Presenter->GetDraftRecipe().Settings;
        nanSettings.ColorSaturation = std::numeric_limits<float>::quiet_NaN();
        Expect(!fx.Presenter->SetGenerationSettings(nanSettings), "NaN rejected");
        nanSettings.ColorSaturation = std::numeric_limits<float>::infinity();
        Expect(!fx.Presenter->SetGenerationSettings(nanSettings), "Infinity rejected");
        Expect(fx.Executor.JobCount() == 0, "SetGenerationSettings never auto-generates");
    }

    void CaseSettingsSeedAndPreviewVisible()
    {
        GenerationRecipe custom = MakeCustomRecipe();
        PresenterFixture fx("seed_and_preview_visible", custom, std::filesystem::temp_directory_path() / "unused.bin");
        fx.Presenter = fx.MakePresenter();
        Expect(fx.Presenter->GetDraftRecipe().Settings == custom.Settings,
            "Constructor seeds draft recipe from SettingsService without I/O");
        Expect(!fx.Presenter->GetSnapshot().DraftDirty, "Seeded draft starts clean");
        Expect(fx.Presenter->GetActiveCatalog() == nullptr && !fx.Presenter->GetSnapshot().HasActiveCatalog,
            "Constructor performs no catalog load");

        Expect(!fx.Presenter->GetPreviewVisible(), "Default preview visibility false");
        Expect(fx.Presenter->SetPreviewVisible(true), "SetPreviewVisible(true) succeeds");
        Expect(fx.Presenter->GetPreviewVisible() && fx.Settings.GetSnapshot().Ui.PreviewVisible,
            "Preview visibility persisted through SettingsService");
        Expect(fx.Settings.GetSnapshot().Ui.Scale == 100, "Other UiState fields preserved");
        Expect(fx.Presenter->SetPreviewVisible(false), "SetPreviewVisible(false) succeeds");
    }

    void CaseNewCatalogAndBusyRevert()
    {
        PresenterFixture fx("new_catalog_busy_revert");
        const std::filesystem::path basePath = fx.UserRoot / "Baseline.bin";
        const Catalog baseline = MakeCatalog("Baseline", 12);
        Expect(fx.SeedRepo.Save(basePath, baseline, false).HasValue(), "Seed baseline for New test");
        fx.Presenter = fx.MakePresenter();
        Expect(fx.Presenter->LoadCatalog(basePath), "Load baseline before New");
        Expect(fx.PumpCatalogUntil([&fx]() { return fx.Presenter->GetActiveCatalog() != nullptr; }),
            "Baseline loaded before New");

        Expect(fx.Presenter->NewCatalog(), "New creates an empty procedural catalog");
        const Catalog* fresh = fx.Presenter->GetActiveCatalog();
        Expect(fresh != nullptr && fresh->Stars.empty() && fresh->Metadata.Origin == CatalogOrigin::Procedural
            && fresh->Metadata.DisplayName == "Procedural Sky" && !fresh->Metadata.ReadOnly
            && fresh->SourcePath.empty(), "New catalog is empty, unprotected, procedural, and unsaved");
        Expect(fx.Presenter->GetPreviousCatalog() != nullptr
            && fx.Presenter->GetPreviousCatalog()->Metadata.DisplayName == "Baseline",
            "New preserves baseline for Revert");
        Expect(fx.Presenter->GetSnapshot().DraftDirty && fx.Presenter->GetSnapshot().CatalogDirty
            && fx.Presenter->GetSnapshot().CanRevert && fx.Preview.ShowCount() == 2,
            "New marks draft/catalog dirty and previews immediately");

        Expect(fx.Presenter->LoadCatalog(basePath), "Queue catalog work for New busy rejection");
        Expect(!fx.Presenter->NewCatalog(), "New is rejected while catalog work is busy");
        Expect(fx.Presenter->GetActiveCatalog() != nullptr
            && fx.Presenter->GetActiveCatalog()->Metadata.DisplayName == "Procedural Sky"
            && fx.Presenter->GetActiveCatalog()->Stars.empty(),
            "Busy rejection preserves the new unsaved catalog");
        Expect(fx.PumpCatalogUntil([&fx]() {
            return fx.Presenter->GetActiveCatalog() != nullptr
                && fx.Presenter->GetActiveCatalog()->Metadata.DisplayName == "Baseline";
        }), "Queued baseline load completes");
        Expect(fx.Presenter->RevertPreview(true), "Revert restores the new procedural catalog");
        Expect(fx.Presenter->GetActiveCatalog() != nullptr
            && fx.Presenter->GetActiveCatalog()->Metadata.DisplayName == "Procedural Sky"
            && fx.Presenter->GetActiveCatalog()->Stars.empty()
            && fx.Preview.RevertCount() == 1,
            "Revert returns to the unsaved New catalog through IUiPreview");
    }

    void CaseGenerateAutoPreviewAndRevert()
    {
        PresenterFixture fx("gen_preview_revert");
        const std::filesystem::path basePath = fx.UserRoot / "Baseline.bin";
        Catalog baseline = MakeCatalog("Baseline", 12);
        baseline.Metadata.Rotation = EulerDegrees{5.0F, 10.0F, 15.0F};
        Expect(fx.SeedRepo.Save(basePath, baseline, false).HasValue(), "Seed baseline catalog");

        fx.Presenter = fx.MakePresenter();
        Expect(fx.Presenter->LoadCatalog(basePath), "LoadCatalog enqueues baseline load");
        Expect(fx.PumpCatalogUntil([&fx]() { return fx.Presenter->GetActiveCatalog() != nullptr; }),
            "Baseline load applied by Pump");
        Expect(fx.Presenter->GetSnapshot().CanRevert == false, "First load has no Revert target");
        if (fx.Presenter->GetActiveCatalog() == nullptr) { return; }
        const std::uint64_t baselineStarsId = fx.Presenter->GetActiveCatalog()->Stars.front().Id.Value;
        Expect(baselineStarsId == baseline.Stars.front().Id.Value, "Loaded baseline stars match");

        GenerationSettings edited = fx.Presenter->GetDraftRecipe().Settings;
        edited.Seed = 9001;
        Expect(fx.Presenter->SetGenerationSettings(edited), "Edit seed before Generate");
        Expect(fx.Presenter->Generate(), "Generate accepts valid draft");
        Expect(fx.Settings.GetSnapshot().Recipe.Settings.Seed == 9001, "Generate persists draft to SettingsService");
        Expect(fx.Preview.ShowCount() == 1, "No preview handoff before Pump completion (only baseline load)");
        Expect(fx.Preview.ProgressCalls.empty() == false &&
            fx.Preview.ProgressCalls.front().has_value() == false,
            "ShowProgress indeterminate (nullopt) sent on Generate");

        const GenerationJobId firstJobId = fx.Queue.ActiveJobId();
        const std::optional<ControlledExecutor::Job> job1 = fx.Executor.FindJob(firstJobId);
        Expect(job1.has_value(), "Executor received job 1");
        Catalog genOne = MakeCatalog("GenOne", 20, false, 5000);
        genOne.SourcePath = "should-be-cleared.bin";

        std::thread workerCallbackThread([&job = *job1, genOne]() mutable
        {
            job.Callback(GenerationCompletion{job.JobId, Result<Catalog>::Success(std::move(genOne))});
        });
        workerCallbackThread.join();
        Expect(fx.Preview.ShowCount() == 1, "Worker completion thread never calls preview directly");
        fx.Presenter->Pump();
        Expect(fx.Preview.ShowCount() == 2, "Pump applies latest generated completion to preview");
        Expect(fx.Preview.ShowThreads.back() == std::this_thread::get_id(),
            "Preview handoff invoked on Pump owner thread");
        Expect(fx.Presenter->GetActiveCatalog() != nullptr &&
            fx.Presenter->GetActiveCatalog()->Metadata.DisplayName == "GenOne" &&
            fx.Presenter->GetActiveCatalog()->SourcePath.empty(),
            "Generated preview active with empty SourcePath requiring Save As");
        Expect(!fx.Presenter->GetSnapshot().DraftDirty && fx.Presenter->GetSnapshot().CatalogDirty,
            "Draft clean after generation; catalog dirty/unsaved");
        Expect(fx.Presenter->GetSnapshot().Progress.has_value() &&
            *fx.Presenter->GetSnapshot().Progress == 1.0,
            "Progress is 1.0 after generation success");

        GenerationSettings editTwo = fx.Presenter->GetDraftRecipe().Settings;
        editTwo.Seed = 9002;
        fx.Presenter->SetGenerationSettings(editTwo);
        Expect(fx.Presenter->GetSnapshot().DraftDirty, "Draft dirty again after new edit");
        Expect(fx.Presenter->Generate(), "Second Generate accepted");
        const GenerationJobId secondJobId = fx.Queue.ActiveJobId();
        const std::optional<ControlledExecutor::Job> job2 = fx.Executor.FindJob(secondJobId);
        Catalog genTwo = MakeCatalog("GenTwo", 33, false, 7000);
        job2->Callback(GenerationCompletion{job2->JobId, Result<Catalog>::Success(genTwo)});
        fx.Presenter->Pump();
        if (fx.Presenter->GetActiveCatalog() == nullptr) { return; }
        Expect(fx.Presenter->GetActiveCatalog()->Metadata.DisplayName == "GenTwo", "Second generated preview shown");

        Expect(fx.Presenter->GetPreviousCatalog() != nullptr &&
            fx.Presenter->GetPreviousCatalog()->Metadata.DisplayName == "Baseline",
            "Previous snapshot still original baseline after successive generations");

        Expect(!fx.Presenter->RevertPreview(false), "Unconfirmed RevertPreview refused");
        Expect(fx.Preview.RevertCount() == 0 && fx.Presenter->GetActiveCatalog()->Metadata.DisplayName == "GenTwo",
            "Refused revert changes neither preview nor active catalog");
        Expect(fx.Presenter->RevertPreview(true), "Confirmed RevertPreview succeeds");
        Expect(fx.Preview.RevertCount() == 1 && fx.Preview.RevertThreads.back() == std::this_thread::get_id(),
            "IUiPreview::RevertPreview called once on owner thread");
        if (fx.Presenter->GetActiveCatalog() == nullptr) { return; }
        Expect(fx.Presenter->GetActiveCatalog()->Metadata.DisplayName == "Baseline" &&
            !fx.Presenter->GetSnapshot().CanRevert && fx.Presenter->GetPreviousCatalog() == nullptr,
            "Active catalog restored and previous snapshot consumed");
        Expect(fx.Presenter->GetSnapshot().StatusKey == "status.reverted", "Revert status key surfaced");
        Expect(!fx.Presenter->RevertPreview(true), "Second revert refused once previous cleared");
        Expect(std::filesystem::equivalent(fx.Settings.GetSnapshot().ActiveCatalogPath, basePath),
            "Revert does not clear persisted ActiveCatalogPath");
    }

    void CaseNewestWinsCancelAndFailure()
    {
        PresenterFixture fx("newest_wins_cancel_fail");
        fx.Presenter = fx.MakePresenter();

        GenerationSettings s1 = fx.Presenter->GetDraftRecipe().Settings;
        s1.Seed = 101;
        fx.Presenter->SetGenerationSettings(s1);
        Expect(fx.Presenter->Generate(), "Submit job A");
        const GenerationJobId jobAId = fx.Queue.ActiveJobId();

        GenerationSettings s2 = s1;
        s2.Seed = 202;
        fx.Presenter->SetGenerationSettings(s2);
        Expect(fx.Presenter->Generate(), "Supersede with job B");
        const GenerationJobId jobBId = fx.Queue.ActiveJobId();
        Expect(jobBId > jobAId, "Job IDs monotonically increase");

        const auto jobA = fx.Executor.FindJob(jobAId);
        const auto jobB = fx.Executor.FindJob(jobBId);
        jobA->Callback(GenerationCompletion{jobA->JobId, Result<Catalog>::Success(MakeCatalog("StaleA", 40, false, 100))});
        fx.Presenter->Pump();
        Expect(fx.Preview.ShowCount() == 0, "Stale superseded job never previews");
        Expect(fx.Presenter->GetSnapshot().State == GenerationState::Generating,
            "Queue remains Generating for newest job after stale completion");

        jobB->Callback(GenerationCompletion{jobB->JobId, Result<Catalog>::Success(MakeCatalog("LatestB", 55, false, 200))});
        fx.Presenter->Pump();
        Expect(fx.Preview.ShowCount() == 1 &&
            fx.Presenter->GetActiveCatalog()->Metadata.DisplayName == "LatestB",
            "Only newest completion previews");

        Expect(fx.Presenter->Generate(), "Start job to cancel");
        const GenerationJobId cancelJobId = fx.Queue.ActiveJobId();
        const auto cancelJob = fx.Executor.FindJob(cancelJobId);
        Expect(fx.Presenter->CancelGeneration(), "CancelCurrent accepted");
        Expect(std::find(fx.Executor.CancelledIds.begin(), fx.Executor.CancelledIds.end(), cancelJobId) !=
            fx.Executor.CancelledIds.end(), "Executor.Cancel called for active job");
        cancelJob->Callback(GenerationCompletion{cancelJob->JobId, Result<Catalog>::Success(MakeCatalog("CancelledSuccess", 99))});
        fx.Presenter->Pump();
        Expect(fx.Preview.ShowCount() == 1, "Cancelled job result never replaces preview");
        Expect(fx.Presenter->GetSnapshot().State == GenerationState::Idle &&
            fx.Presenter->GetSnapshot().StatusKey == "status.generationCancelled" &&
            !fx.Presenter->LastError().has_value(),
            "Cancellation surfaced with Idle and status.generationCancelled");

        Expect(fx.Presenter->Generate(), "Start job for failure test");
        const auto failJob = fx.Executor.FindJob(fx.Queue.ActiveJobId());
        failJob->Callback(GenerationCompletion{
            failJob->JobId,
            Result<Catalog>::Failure(MakeTestError(ErrorCode::InvalidArgument, "generator boom", "generation.count"))});
        fx.Presenter->Pump();
        Expect(fx.Presenter->GetSnapshot().State == GenerationState::Error &&
            fx.Presenter->LastError().has_value() &&
            fx.Presenter->LastError()->Message == "generator boom" &&
            fx.Presenter->GetSnapshot().StatusKey == "error.generation",
            "Failure enters Error and surfaces structured LastError");
        Expect(fx.Preview.ShowCount() == 1 &&
            fx.Presenter->GetActiveCatalog()->Metadata.DisplayName == "LatestB",
            "Failure preserves prior active preview catalog");

        fx.Executor.FailStarts = true;
        Expect(!fx.Presenter->Generate(), "Failed executor Start surfaces failure");
        fx.Executor.FailStarts = false;
    }

    void CaseRotationProtectionAndSavedMetadata()
    {
        PresenterFixture fx("rotation_protection");
        const std::filesystem::path gamePath = fx.GameRoot / "RealSky.bin";
        Catalog protectedCat = MakeCatalog("ProtectedRealSky", 15, true, 300);
        Expect(fx.SeedRepo.Save(gamePath, protectedCat, false).HasValue(), "Seed STRC ReadOnly game catalog");

        fx.Presenter = fx.MakePresenter();
        fx.Presenter->LoadCatalog(gamePath);
        Expect(fx.PumpCatalogUntil([&fx]() { return fx.Presenter->GetActiveCatalog() != nullptr; }),
            "Protected game catalog loaded");
        Expect(fx.Presenter->GetSnapshot().ReadOnlyLocked && !fx.Presenter->GetSnapshot().ProtectionUnlocked,
            "Protected catalog starts ReadOnlyLocked");
        if (fx.Presenter->GetActiveCatalog() == nullptr) { return; }

        const GenerationSettings beforeSettings = fx.Presenter->GetDraftRecipe().Settings;
        Expect(!fx.Presenter->SetGenerationSettings(MakeCustomRecipe().Settings),
            "SetGenerationSettings refused while protected and locked");
        Expect(fx.Presenter->GetDraftRecipe().Settings == beforeSettings, "Draft unchanged by locked refusal");
        Expect(!fx.Presenter->SetRotation(EulerDegrees{10.0F, 20.0F, 30.0F}),
            "SetRotation refused while protected and locked");
        Expect(fx.Presenter->LastError().has_value() &&
            fx.Presenter->LastError()->Code == ErrorCode::PermissionDenied &&
            fx.Presenter->GetSnapshot().StatusKey == "error.readOnly",
            "Locked edit surfaces error.readOnly");

        Expect(fx.Presenter->Unlock(), "Unlock protected catalog in memory");
        Expect(fx.Presenter->GetSnapshot().ProtectionUnlocked &&
            !fx.Presenter->GetSnapshot().ReadOnlyLocked,
            "Unlock sets in-memory flag");
        const auto reloadedBeforeSave = fx.StrcRepo.Load(gamePath);
        Expect(reloadedBeforeSave.HasValue() && reloadedBeforeSave.Value().Metadata.ReadOnly,
            "Unlock does not change STRC protection on disk");

        Expect(fx.Presenter->SetRotation(EulerDegrees{0.0F, 360.0F, 180.0F}),
            "SetRotation accepts inclusive bounds 0 and 360 after unlock");
        Expect(fx.Presenter->GetActiveCatalog()->Metadata.Rotation == EulerDegrees(0.0F, 360.0F, 180.0F) &&
            fx.Preview.ShowCount() == 2,
            "Rotation updates active metadata and calls preview handoff on owner thread");

        if (fx.Presenter->GetActiveCatalog() == nullptr) { return; }
        for (const EulerDegrees& bad : {EulerDegrees{-1.0F, 0.0F, 0.0F}, EulerDegrees{0.0F, 360.5F, 0.0F},
            EulerDegrees{0.0F, 0.0F, std::numeric_limits<float>::quiet_NaN()}})
        {
            Expect(!fx.Presenter->SetRotation(bad), "Invalid rotation refused");
            Expect(fx.Presenter->GetActiveCatalog()->Metadata.Rotation == EulerDegrees(0.0F, 360.0F, 180.0F),
                "Last-valid rotation preserved");
        }

        Expect(fx.Presenter->Save(true) == false,
            "In-place Save refused on protected catalog even after unlock");

        Expect(fx.Presenter->SaveAs(L"UnlockedCopy.bin", false), "SaveAs unlocked unprotected copy accepted");
        Expect(fx.PumpCatalogUntil([&fx]() { return !fx.Presenter->GetSnapshot().CatalogDirty; }),
            "SaveAs completion applied by Pump");
        const std::filesystem::path copyPath = fx.UserRoot / "UnlockedCopy.bin";
        Expect(std::filesystem::exists(copyPath) && std::filesystem::exists(SidecarOf(copyPath)),
            "Unlocked copy .bin and sidecar written under UserCatalog root");
        const auto reloadedCopy = fx.StrcRepo.Load(copyPath);
        Expect(reloadedCopy.HasValue() && !reloadedCopy.Value().Metadata.ReadOnly &&
            reloadedCopy.Value().Metadata.Rotation == EulerDegrees(0.0F, 360.0F, 180.0F),
            "Saved unlocked copy has ReadOnly cleared and rotation persisted in STRC");
        Expect(std::filesystem::equivalent(fx.Settings.GetSnapshot().ActiveCatalogPath, copyPath),
            "ActiveCatalogPath updated in SettingsService on save");
        Expect(fx.Presenter->GetSnapshot().StatusMessage.find("UnlockedCopy.bin") != std::string::npos
            && fx.Presenter->GetSnapshot().StatusMessage.find("{path}") == std::string::npos,
            "Save status contains the actual saved path without an unexpanded placeholder");

        const auto sidecarLoaded = fx.RecipeRepo.Load(SidecarOf(copyPath));
        Expect(sidecarLoaded.HasValue() && sidecarLoaded.Value() == fx.Presenter->GetDraftRecipe(), "Sidecar JSON matches draft");

        const std::filesystem::path userSaved = fx.UserRoot / "InPlaceUser.bin";
        Expect(fx.SeedRepo.Save(userSaved, MakeCatalog("InPlaceUser", 14), false).HasValue(),
            "Seed unprotected user catalog for in-place Save");
        Expect(fx.Presenter->LoadCatalog(userSaved), "Load unprotected user catalog");
        Expect(fx.PumpCatalogUntil([&fx, &userSaved]() {
            return fx.Presenter->GetActiveCatalog() != nullptr &&
                fx.Presenter->GetActiveCatalog()->SourcePath == userSaved;
        }), "Unprotected user catalog loaded");
        Expect(fx.Presenter->SetRotation(EulerDegrees{45.0F, 90.0F, 315.0F}),
            "SetRotation on unprotected user catalog succeeds");
        Expect(fx.Presenter->Save(true), "In-place Save(true) on unprotected user catalog accepted");
        Expect(fx.PumpCatalogUntil([&fx]() { return !fx.Presenter->GetSnapshot().CatalogDirty; }),
            "In-place Save completion clears dirty state on Pump");
        const auto inPlaceReloaded = fx.StrcRepo.Load(userSaved);
        Expect(inPlaceReloaded.HasValue() &&
            inPlaceReloaded.Value().Metadata.Rotation == EulerDegrees(45.0F, 90.0F, 315.0F),
            "In-place saved STRC preserves rotation metadata");
    }

    void CaseWorkerThreadConfinementAndNonblockingPump()
    {
        PresenterFixture fx("worker_thread_confinement");
        const std::filesystem::path userCat = fx.UserRoot / "FromDisk.bin";
        Catalog diskCat = MakeCatalog("DiskCat", 18);
        Expect(fx.SeedRepo.Save(userCat, diskCat, false).HasValue(), "Seed disk catalog");

        fx.RecordingCatalog.BlockLoads = true;
        fx.RecordingCatalog.LoadEntered = false;
        fx.Presenter = fx.MakePresenter();

        fx.RecordingFs.ClearThreads();
        fx.RecordingRecipes.ClearThreads();
        fx.RecordingCatalog.ClearThreads();
        fx.RecordingSettings.ClearThreads();

        const auto t0 = std::chrono::steady_clock::now();
        Expect(fx.Presenter->LoadCatalog(userCat), "LoadCatalog button call returns accepted");
        const double callMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - t0).count();
        Expect(callMs < 200.0, "LoadCatalog button callback does not block on disk load");

        Expect(WaitUntil([&fx]() { return fx.RecordingCatalog.LoadEntered; }),
            "Worker thread entered repository Load");
        {
            std::lock_guard<std::mutex> lock(fx.RecordingCatalog.mutex_);
            Expect(!fx.RecordingCatalog.Threads.empty() &&
                fx.RecordingCatalog.Threads.front() != std::this_thread::get_id(),
                "Repository Load executed on worker thread, not caller");
        }
        for (int i = 0; i < 5; ++i)
        {
            const auto pumpStart = std::chrono::steady_clock::now();
            fx.Presenter->Pump();
            const double pumpMs = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - pumpStart).count();
            Expect(pumpMs < 50.0, "Pump nonblocking while worker Load still running");
        }
        Expect(fx.Presenter->GetActiveCatalog() == nullptr && fx.Preview.ShowCount() == 0,
            "Pump does not apply incomplete catalog task; worker did not touch preview");
        fx.RecordingCatalog.ReleaseLoads();
        Expect(fx.PumpCatalogUntil([&fx]() { return fx.Presenter->GetActiveCatalog() != nullptr; }),
            "Completed load applied on owner Pump");
        Expect(fx.Preview.ShowThreads.back() == std::this_thread::get_id(),
            "Preview ShowPreview called only on owner Pump thread");

        fx.RecordingCatalog.ClearThreads();
        fx.RecordingFs.ClearThreads();
        fx.RecordingRecipes.ClearThreads();
        Expect(fx.Presenter->SaveAs(L"WorkerSave.bin", false), "SaveAs button enqueues");
        bool ownerDidFsOrRepo = false;
        for (const auto id : fx.RecordingFs.Threads) { if (id == std::this_thread::get_id()) ownerDidFsOrRepo = true; }
        for (const auto id : fx.RecordingCatalog.Threads) { if (id == std::this_thread::get_id()) ownerDidFsOrRepo = true; }
        Expect(!ownerDidFsOrRepo, "SaveAs button callback performs zero filesystem/repository calls");
        Expect(fx.PumpCatalogUntil([&fx]() {
            return std::filesystem::exists(fx.UserRoot / "WorkerSave.bin") &&
                !fx.Presenter->GetSnapshot().CatalogDirty;
        }), "SaveAs completed in background and applied on Pump");
        for (const auto id : fx.RecordingFs.Threads)
        {
            Expect(id != std::this_thread::get_id(), "Worker FS call off owner thread");
        }
        for (const auto id : fx.RecordingCatalog.Threads)
        {
            Expect(id != std::this_thread::get_id(), "Worker catalog repo call off owner thread");
        }
        for (const auto id : fx.RecordingRecipes.Threads)
        {
            Expect(id != std::this_thread::get_id(), "Worker sidecar recipe save off owner thread");
        }
        for (const auto id : fx.RecordingSettings.SaveThreads)
        {
            Expect(id != std::this_thread::get_id(), "SettingsService repository Save never called on worker");
        }
        bool settingsCalledOnWorker = false;
        {
            std::lock_guard<std::mutex> lock(fx.Clock.mutex_);
            for (const auto id : fx.Clock.ThreadIds)
            {
                if (id != std::this_thread::get_id())
                {
                    settingsCalledOnWorker = true;
                }
            }
        }
        Expect(!settingsCalledOnWorker,
            "SettingsService edits (MarkDirty clock calls) never executed on catalog worker thread");
    }

    void CaseRecipeRoundTripAndSidecars()
    {
        PresenterFixture fx("recipe_and_sidecars");
        const GenerationRecipe r1 = MakeCustomRecipe();
        fx.Presenter = fx.MakePresenter();

        Expect(fx.Presenter->SetGenerationSettings(r1.Settings), "Set custom recipe draft r1");
        const std::filesystem::path recipeFile = fx.UserRoot / "MyCustom.recipe.json";
        Expect(fx.Presenter->SaveRecipe(recipeFile, false), "SaveRecipe enqueues");
        Expect(fx.PumpCatalogUntil([&fx]() {
            return fx.Presenter->GetSnapshot().StatusKey == "status.recipeSaved";
        }), "Recipe saved status applied on Pump");
        Expect(std::filesystem::exists(recipeFile), "Recipe .recipe.json file written under user root");
        const auto loadedDiskRecipe = fx.RecipeRepo.Load(recipeFile);
        Expect(loadedDiskRecipe.HasValue() && loadedDiskRecipe.Value() == r1,
            "Recipe JSON round-trips all 22 keys");

        GenerationSettings different = fx.Presenter->GetDraftRecipe().Settings;
        different.Seed = 99999;
        fx.Presenter->SetGenerationSettings(different);

        fx.RecordingRecipes.ClearThreads();
        const std::size_t jobsBeforeRecipeLoad = fx.Executor.JobCount();
        Expect(fx.Presenter->LoadRecipe(recipeFile), "LoadRecipe enqueues");
        Expect(fx.PumpCatalogUntil([&fx, r1]() {
            return fx.Presenter->GetDraftRecipe() == r1;
        }), "LoadRecipe applies loaded draft on Pump");
        Expect(fx.Executor.JobCount() == jobsBeforeRecipeLoad && fx.Preview.ShowCount() == 0,
            "Loading recipe does not generate and does not call preview");
        Expect(fx.Presenter->GetSnapshot().DraftDirty &&
            fx.Presenter->GetSnapshot().StatusKey == "status.generationPending",
            "Loaded recipe marks draft pending generation");
        Expect(fx.Settings.GetSnapshot().Recipe == r1, "Loaded recipe persisted via SettingsService");
        for (const auto id : fx.RecordingRecipes.Threads)
        {
            Expect(id != std::this_thread::get_id(), "Recipe repository Load ran on worker thread");
        }

        Expect(!fx.Presenter->LoadRecipe(fx.UserRoot / "bad.bin"), "Recipe load rejects non-json extension");
        Expect(!fx.Presenter->SaveRecipe(fx.GameRoot / "outside.json", true),
            "Recipe save outside user root refused");
        const std::filesystem::path plainJson = fx.UserRoot / "plain.json";
        Expect(fx.Presenter->SaveRecipe(plainJson, false), "Plain .json recipe save accepted");
        Expect(fx.PumpCatalogUntil([&fx, plainJson]() { return std::filesystem::exists(plainJson); }),
            "Plain .json recipe file written");

        const std::filesystem::path badRecipeFile = fx.UserRoot / "bad.recipe.json";
        WriteTextFile(badRecipeFile, "{\"schemaVersion\":99}");
        const GenerationRecipe keepDraft = fx.Presenter->GetDraftRecipe();
        Expect(fx.Presenter->LoadRecipe(badRecipeFile), "Invalid recipe load enqueued");
        Expect(fx.PumpCatalogUntil([&fx]() {
            return fx.Presenter->GetSnapshot().StatusKey == "error.recipeLoad";
        }), "Invalid recipe load surfaces error.recipeLoad on Pump");
        Expect(fx.Presenter->GetDraftRecipe() == keepDraft, "Failed recipe load preserves current draft");

        const std::filesystem::path withSidecar = fx.UserRoot / "WithSidecar.bin";
        Catalog catA = MakeCatalog("WithSidecar", 22);
        Expect(fx.SeedRepo.Save(withSidecar, catA, false).HasValue(), "Seed catalog with sidecar .bin");
        Expect(fx.RecipeRepo.Save(SidecarOf(withSidecar), r1, false).HasValue(), "Seed valid sidecar r1");

        GenerationSettings draftR2Settings = r1.Settings;
        draftR2Settings.Seed = 55555;
        GenerationRecipe r2 = r1;
        r2.Settings = draftR2Settings;
        Expect(fx.Presenter->SetGenerationSettings(r2.Settings), "Set draft r2 before load with sidecar");
        Expect(fx.Presenter->LoadCatalog(withSidecar), "Load catalog with sidecar");
        Expect(fx.PumpCatalogUntil([&fx]() { return fx.Presenter->GetActiveCatalog() != nullptr; }),
            "Catalog load applied");
        Expect(fx.Presenter->GetDraftRecipe().Settings == r1.Settings &&
            !fx.Presenter->GetSnapshot().DraftDirty &&
            fx.Presenter->GetSnapshot().StatusKey == "status.catalogLoaded",
            "Same-stem recipe sidecar loaded into draft without generating");

        const std::filesystem::path noSidecar = fx.UserRoot / "NoSidecar.bin";
        Catalog catB = MakeCatalog("NoSidecar", 25);
        Expect(fx.SeedRepo.Save(noSidecar, catB, false).HasValue(), "Seed catalog without sidecar");
        GenerationSettings r2Again = r1.Settings;
        r2Again.Seed = 777777;
        GenerationRecipe r2b = r1;
        r2b.Settings = r2Again;
        Expect(fx.Presenter->SetGenerationSettings(r2Again), "Set draft r2b");
        Expect(fx.Presenter->LoadCatalog(noSidecar), "Load catalog without sidecar");
        Expect(fx.PumpCatalogUntil([&fx, catB]() {
            return fx.Presenter->GetActiveCatalog() != nullptr &&
                fx.Presenter->GetActiveCatalog()->Metadata.DisplayName == catB.Metadata.DisplayName;
        }), "Second catalog load applied");
        Expect(fx.Presenter->GetDraftRecipe() == r2b, "Absent sidecar preserves current draft");

        const std::filesystem::path badSidecar = fx.UserRoot / "BadSidecar.bin";
        Catalog catC = MakeCatalog("BadSidecarCat", 28);
        Expect(fx.SeedRepo.Save(badSidecar, catC, false).HasValue(), "Seed catalog with corrupt sidecar");
        WriteTextFile(SidecarOf(badSidecar), "not valid json{{{");
        Expect(fx.Presenter->LoadCatalog(badSidecar), "Load catalog with corrupt sidecar");
        Expect(fx.PumpCatalogUntil([&fx, catC]() {
            return fx.Presenter->GetActiveCatalog() != nullptr &&
                fx.Presenter->GetActiveCatalog()->Metadata.DisplayName == catC.Metadata.DisplayName;
        }), "Corrupt sidecar does not block catalog load");
        Expect(fx.Presenter->GetDraftRecipe() == r2b, "Corrupt sidecar preserves current draft");
        Expect(fx.Presenter->LastError().has_value() &&
            fx.Presenter->GetSnapshot().StatusKey == "status.catalogLoaded",
            "Sidecar warning recorded in LastError without failing catalog load status");

        Expect(fx.Presenter->LoadCatalog(fx.UserRoot / "MissingFile.bin"), "Missing catalog load enqueued");
        Expect(fx.PumpCatalogUntil([&fx]() {
            return fx.Presenter->LastError().has_value() &&
                fx.Presenter->LastError()->Code == ErrorCode::NotFound;
        }), "Failed load surfaces NotFound");
        Expect(fx.Presenter->GetActiveCatalog() != nullptr &&
            fx.Presenter->GetActiveCatalog()->Metadata.DisplayName == catC.Metadata.DisplayName,
            "Failed load retains previous ready active catalog");
    }

    void CaseOverwriteSidecarFailureAndShutdown()
    {
        PresenterFixture fx("overwrite_and_shutdown");
        fx.Presenter = fx.MakePresenter();
        GenerationRecipe draft = MakeCustomRecipe();
        fx.Presenter->SetGenerationSettings(draft.Settings);

        Expect(fx.Presenter->Generate(), "Generate before save");
        const auto job = fx.Executor.FindJob(fx.Queue.ActiveJobId());
        job->Callback(GenerationCompletion{job->JobId, Result<Catalog>::Success(MakeCatalog("Generated", 30))});
        fx.Presenter->Pump();
        Expect(fx.Presenter->GetActiveCatalog() != nullptr && fx.Presenter->GetActiveCatalog()->SourcePath.empty(),
            "Generated catalog has empty SourcePath");
        Expect(!fx.Presenter->Save(true), "Generated catalog refuses in-place Save (Save As required)");

        const std::wstring unsafeNames[] = {
            L"", L".bin", L"noext", L"bad.txt", L"..\\escape.bin", L"../escape.bin",
            L"sub/dir.bin", L"a\\b.bin", L"NUL.bin", L"CON.bin", L"COM1.bin", L"LPT9.bin",
            L"trailing. .bin", L"lead space .bin ", L"bad:name.bin", L"bad?.bin", L"con.bin"
        };
        for (const auto& bad : unsafeNames)
        {
            Expect(!fx.Presenter->SaveAs(bad, true), "Unsafe filename rejected synchronously");
            Expect(GeneratorPresenter::IsSafeCatalogFileName(bad) == false, "IsSafeCatalogFileName false for unsafe input");
        }
        bool anyBinInRoot = false;
        for (const auto& entry : std::filesystem::directory_iterator(fx.UserRoot))
        {
            if (entry.path().extension() == L".bin")
            {
                anyBinInRoot = true;
            }
        }
        Expect(!anyBinInRoot, "No .bin files written for rejected unsafe filenames");

        const std::filesystem::path alphaPath = fx.UserRoot / "Alpha.bin";
        Expect(fx.Presenter->SaveAs(L"Alpha.bin", false), "First SaveAs Alpha.bin");
        Expect(fx.PumpCatalogUntil([&fx, alphaPath]() {
            return fx.Presenter->GetActiveCatalog() != nullptr &&
                fx.Presenter->GetActiveCatalog()->SourcePath == alphaPath &&
                !fx.Presenter->GetSnapshot().CatalogDirty;
        }), "Alpha.bin save completion applied by Pump and SourcePath updated");
        Expect(fx.Settings.GetSnapshot().ActiveCatalogPath == alphaPath,
            "Saved path stored in SettingsService ActiveCatalogPath");

        const std::string originalBinBytes = ReadBinaryFile(alphaPath);
        const std::string originalSidecarBytes = ReadBinaryFile(SidecarOf(alphaPath));

        GenerationSettings edit = draft.Settings;
        edit.Seed = 31337;
        fx.Presenter->SetGenerationSettings(edit);
        Expect(fx.Presenter->SaveAs(L"Alpha.bin", false), "SaveAs existing Alpha.bin with overwrite=false enqueues");
        Expect(fx.PumpCatalogUntil([&fx]() {
            return fx.Presenter->LastError().has_value() &&
                fx.Presenter->LastError()->Code == ErrorCode::OverwriteRefused;
        }), "Unconfirmed overwrite refused with OverwriteRefused");
        Expect(ReadBinaryFile(alphaPath) == originalBinBytes &&
            ReadBinaryFile(SidecarOf(alphaPath)) == originalSidecarBytes,
            "Original .bin and sidecar bytes preserved after refused overwrite");

        Expect(fx.Presenter->SaveAs(L"Alpha.bin", true), "Confirmed overwrite SaveAs accepted");
        Expect(fx.PumpCatalogUntil([&fx, edit]() {
            const auto loaded = fx.RecipeRepo.Load(SidecarOf(fx.UserRoot / "Alpha.bin"));
            return loaded.HasValue() && loaded.Value().Settings.Seed == edit.Seed &&
                !fx.Presenter->GetSnapshot().CatalogDirty;
        }), "Confirmed overwrite updates .bin and recipe sidecar");

        const std::filesystem::path betaSidecar = SidecarOf(fx.UserRoot / "Beta.bin");
        Expect(fx.RecipeRepo.Save(betaSidecar, draft, false).HasValue(), "Pre-create Beta sidecar file");
        const std::string betaSidecarOriginal = ReadBinaryFile(betaSidecar);
        Expect(fx.Presenter->SaveAs(L"Beta.bin", false), "SaveAs Beta.bin where sidecar already exists");
        Expect(fx.PumpCatalogUntil([&fx]() {
            return fx.Presenter->GetActiveCatalog() != nullptr &&
                fx.Presenter->GetActiveCatalog()->SourcePath == (fx.UserRoot / "Beta.bin") &&
                fx.Presenter->LastError().has_value();
        }), "Beta.bin catalog save applied despite sidecar collision");
        Expect(std::filesystem::exists(fx.UserRoot / "Beta.bin") &&
            fx.Presenter->LastError().has_value() &&
            fx.Presenter->LastError()->Code == ErrorCode::OverwriteRefused &&
            ReadBinaryFile(betaSidecar) == betaSidecarOriginal,
            "Sidecar partial failure keeps catalog saved, reports error, preserves sidecar bytes");

        fx.Clock.Now += 600.0;
        Expect(fx.Settings.Flush(false), "500 ms debounced flush writes dirty draft/active path");
        SettingsService reloadedAfter{fx.SettingsJsonRepo, fx.Clock};
        Expect(reloadedAfter.Load(fx.SettingsPath) &&
            std::filesystem::equivalent(reloadedAfter.GetSnapshot().ActiveCatalogPath, fx.UserRoot / "Beta.bin") &&
            reloadedAfter.GetSnapshot().Recipe.Settings.Seed == edit.Seed,
            "Draft recipe and active path persist through SettingsService to settings.json");

        Expect(fx.Presenter->Generate(), "Start generation before Shutdown");
        fx.Presenter->Shutdown();
        Expect(fx.Presenter->IsShutdown() && fx.Presenter->GetSnapshot().State == GenerationState::Idle,
            "Shutdown stops generation and catalog intake idempotently");
        fx.Presenter->Shutdown();
        Expect(!fx.Presenter->Generate() && !fx.Presenter->LoadCatalog(fx.UserRoot / "Alpha.bin") &&
            !fx.Presenter->SaveAs(L"Z.bin", true),
            "Actions rejected after Shutdown");
        Expect(fx.Presenter->Pump().HasValue() && fx.Preview.ShowCount() >= 1, "Pump after Shutdown safe no-op");
        fx.Presenter.reset();

        {
            auto second = fx.MakePresenter();
            Expect(second->Refresh(), "Task enqueued before implicit destructor Shutdown");
            second.reset();
            Expect(true, "Destructor joins worker without hanging or callbacks after destroy");
        }
    }

    void CaseZeroAllocSteadyStateSnapshotAndIdlePump()
    {
        PresenterFixture fx("zero_alloc_idle");
        fx.Presenter = fx.MakePresenter();
        fx.Presenter->Pump();
        for (int i = 0; i < 50; ++i)
        {
            fx.Presenter->Pump();
        }

        const std::size_t startCount = g_newCalls;
        g_countNew = true;
        for (int i = 0; i < 10000; ++i)
        {
            const GeneratorViewSnapshot& snap = fx.Presenter->GetSnapshot();
            (void)snap.StatusKey;
            (void)snap.ActiveSourcePath;
            fx.Presenter->Pump();
        }
        g_countNew = false;
        Expect(g_newCalls - startCount == 0, "Zero heap allocations in 10000 idle Pump + GetSnapshot iterations");
    }
}

int main()
{
    std::cout.setf(std::ios::unitbuf);
    std::error_code ec;
    std::filesystem::remove_all(TestRoot(), ec);

    RunCase("all_21_fields_valid_invalid_and_cross_field", &CaseAll21FieldsAndInvalidPreservation);
    RunCase("settings_seed_and_preview_visible", &CaseSettingsSeedAndPreviewVisible);
    RunCase("new_catalog_busy_and_revert", &CaseNewCatalogAndBusyRevert);
    RunCase("generate_auto_preview_and_revert", &CaseGenerateAutoPreviewAndRevert);
    RunCase("newest_wins_cancel_and_failure", &CaseNewestWinsCancelAndFailure);
    RunCase("rotation_protection_and_saved_metadata", &CaseRotationProtectionAndSavedMetadata);
    RunCase("worker_thread_confinement_and_nonblocking_pump", &CaseWorkerThreadConfinementAndNonblockingPump);
    RunCase("recipe_roundtrip_and_sidecars", &CaseRecipeRoundTripAndSidecars);
    RunCase("overwrite_sidecar_failure_and_shutdown", &CaseOverwriteSidecarFailureAndShutdown);
    RunCase("zero_alloc_steady_state_snapshot_and_idle_pump", &CaseZeroAllocSteadyStateSnapshotAndIdlePump);

    std::filesystem::remove_all(TestRoot(), ec);
    std::cout << "SUMMARY: cases " << g_casesPassed << "/" << g_casesRun
        << " checks " << (g_checks - g_failures) << "/" << g_checks
        << " failures " << g_failures << '\n';
    return g_failures == 0 ? 0 : 1;
}
