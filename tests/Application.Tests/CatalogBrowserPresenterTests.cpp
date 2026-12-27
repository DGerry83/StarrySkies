#include "Application/Presentation/CatalogBrowserPresenter.h"

#if defined(_WINDOWS_) || defined(_D3D11_H_) || defined(_F4SE_)
#error "CatalogBrowserPresenter.h must not pull Windows, D3D, or F4SE headers"
#endif

#include "Application/Catalog/CatalogSaver.h"
#include "Application/Generation/GenerationJobQueue.h"
#include "Application/Generation/IGenerationExecutor.h"
#include "Infrastructure/Catalog/StrcCatalogRepository.h"
#include "Infrastructure/Persistence/AtomicFileWriter.h"
#include "Infrastructure/Persistence/JsonRecipeRepository.h"
#include "Infrastructure/Persistence/JsonSettingsRepository.h"
#include "Infrastructure/Persistence/WindowsFileSystem.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
    using namespace StarrySkies;

    static_assert(std::is_constructible_v<CatalogBrowserPresenter, GeneratorPresenter&>);
    static_assert(!std::is_constructible_v<CatalogBrowserPresenter, GeneratorPresenter&, int>);
    static_assert(sizeof(CatalogBrowserPresenter) <= 2 * sizeof(void*),
        "Browser facade stores only shared GeneratorPresenter pointer");

    static_assert(std::is_same_v<decltype(&CatalogBrowserPresenter::SelectRoot),
        bool (CatalogBrowserPresenter::*)(CatalogBrowserRoot) noexcept>);
    static_assert(std::is_same_v<decltype(static_cast<bool (CatalogBrowserPresenter::*)(bool) noexcept>(&CatalogBrowserPresenter::SaveAs)), bool (CatalogBrowserPresenter::*)(bool) noexcept>);
    static_assert(std::is_same_v<decltype(&CatalogBrowserPresenter::Delete),
        bool (CatalogBrowserPresenter::*)(const std::filesystem::path&, bool) noexcept>);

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

    Error MakeTestError(ErrorCode code, const char* message)
    {
        Error error;
        error.Code = code;
        error.Message = message;
        return error;
    }

    std::filesystem::path TestRoot()
    {
        return std::filesystem::current_path() / "build" / "chunks" / "c26" / "cbp-test-output";
    }

    std::filesystem::path FreshCaseDir(const char* name)
    {
        const std::filesystem::path dir = TestRoot() / name;
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        std::filesystem::create_directories(dir, ec);
        return dir;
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

    class NullClock final : public IClock
    {
    public:
        double NowMilliseconds() const override { return 0.0; }
    };

    class NoopExecutor final : public IGenerationExecutor
    {
    public:
        Result<Unit> Start(GenerationJobId, const GenerationRecipe&, GenerationCompletionCallback) override
        {
            return Result<Unit>::Success(Unit{});
        }
        void Cancel(GenerationJobId) noexcept override {}
        void Shutdown() noexcept override {}
    };

    class SpyPreview final : public IUiPreview
    {
    public:
        Result<Unit> ShowPreview(const Catalog& catalog) override
        {
            ShowCalls.push_back(catalog);
            Threads.push_back(std::this_thread::get_id());
            return Result<Unit>::Success(Unit{});
        }
        Result<Unit> RevertPreview(const Catalog& previousCatalog) override
        {
            RevertCalls.push_back(previousCatalog);
            Threads.push_back(std::this_thread::get_id());
            return Result<Unit>::Success(Unit{});
        }
        Unit ShowProgress(std::optional<double>) noexcept override { return Unit{}; }

        std::vector<Catalog> ShowCalls;
        std::vector<Catalog> RevertCalls;
        std::vector<std::thread::id> Threads;
    };

    class RecordingCatalogRepo final : public ICatalogRepository
    {
    public:
        explicit RecordingCatalogRepo(ICatalogRepository& inner) : inner_(&inner) {}
        Result<Catalog> Load(const std::filesystem::path& path) const override
        {
            RecordThread();
            return inner_->Load(path);
        }
        Result<SaveReceipt> Save(const std::filesystem::path& path, const Catalog& catalog, bool overwrite) const override
        {
            RecordThread();
            return inner_->Save(path, catalog, overwrite);
        }
        Result<CatalogSummaryList> Enumerate(const std::filesystem::path& directory) const override
        {
            RecordThread();
            return inner_->Enumerate(directory);
        }
        Result<Unit> Delete(const std::filesystem::path& path) override
        {
            RecordThread();
            return inner_->Delete(path);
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
        ICatalogRepository* inner_;
    };

    class RecordingFs final : public IFileSystem
    {
    public:
        explicit RecordingFs(IFileSystem& inner) : inner_(&inner) {}
        bool Exists(const std::filesystem::path& path) const override { RecordThread(); return inner_->Exists(path); }
        bool IsDirectory(const std::filesystem::path& path) const override { RecordThread(); return inner_->IsDirectory(path); }
        Result<Unit> CreateDirectories(const std::filesystem::path& path) override { RecordThread(); return inner_->CreateDirectories(path); }
        Result<FileLocation> Canonical(const std::filesystem::path& path) const override { RecordThread(); return inner_->Canonical(path); }
        Result<Unit> DeleteFile(const std::filesystem::path& path) override { RecordThread(); return inner_->DeleteFile(path); }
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

    Catalog MakeCatalog(const char* name, std::size_t starCount, bool readOnly = false, std::uint64_t idBase = 500)
    {
        Catalog catalog;
        catalog.Metadata.DisplayName = name;
        catalog.Metadata.Origin = CatalogOrigin::Procedural;
        catalog.Metadata.ReadOnly = readOnly;
        catalog.Metadata.HasCustomName = true;
        catalog.Metadata.HeroCount = 0;
        catalog.Metadata.GenerationSeed = 99;
        catalog.Metadata.CreatedUtc = "2026-12-26T00:00:00Z";
        for (std::size_t i = 0; i < starCount; ++i)
        {
            StarRecord star;
            star.Id = SourceRecordId{CatalogOrigin::Procedural, idBase + i};
            star.Direction = Vector3{0.0F, 1.0F, 0.0F};
            star.ApparentMagnitude = 3.0F;
            star.Color = Color3{0.8F, 0.9F, 1.0F};
            star.TemperatureK = 6000.0F;
            star.DistancePc = 10.0F;
            star.Spectral = 2;
            star.Hero = false;
            catalog.Stars.push_back(star);
        }
        return catalog;
    }

    struct BrowserFixture
    {
        explicit BrowserFixture(const char* caseName, bool createUserDir = true)
            : Dir(FreshCaseDir(caseName))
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
            , Saver(StrcRepo, RecordingFs, ApprovedRoots())
            , Settings(SettingsJsonRepo, Clock)
            , Queue(Executor)
        {
            if (createUserDir)
            {
                std::filesystem::create_directories(UserRoot);
            }
            std::filesystem::create_directories(GameRoot);
            std::filesystem::create_directories(SettingsDir);
            Settings.Load(SettingsPath);
            Presenter = std::make_unique<GeneratorPresenter>(
                Settings, Queue, RecordingCatalog, Saver, RecordingRecipes, RecordingFs, Preview,
                UserRoot, GameRoot);
            Browser = std::make_unique<CatalogBrowserPresenter>(*Presenter);
            ClearThreads();
        }

        ~BrowserFixture()
        {
            Presenter.reset();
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

        void ClearThreads()
        {
            RecordingFs.ClearThreads();
            RecordingCatalog.ClearThreads();
            RecordingRecipes.ClearThreads();
        }

        bool PumpUntil(const std::function<bool()>& predicate, int timeoutMs = 5000)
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

        bool WaitIdle(int timeoutMs = 5000)
        {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
            while (true)
            {
                Presenter->Pump();
                if (!Presenter->GetSnapshot().Busy && !Presenter->GetSnapshot().Progress.has_value())
                {
                    return true;
                }
                if (std::chrono::steady_clock::now() >= deadline)
                {
                    return !Presenter->GetSnapshot().Busy;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
        }

        std::filesystem::path Dir;
        std::filesystem::path UserRoot;
        std::filesystem::path GameRoot;
        std::filesystem::path SettingsDir;
        std::filesystem::path SettingsPath;
        NullClock Clock;
        WindowsFileSystem Fs;
        AtomicFileWriter Writer;
        WindowsFileSystem SeedFs;
        AtomicFileWriter SeedWriter;
        StrcCatalogRepository SeedRepo;
        StrcCatalogRepository StrcRepo;
        JsonRecipeRepository RecipeRepo;
        JsonSettingsRepository SettingsJsonRepo;
        RecordingFs RecordingFs;
        RecordingCatalogRepo RecordingCatalog;
        RecordingRecipeRepo RecordingRecipes{RecipeRepo};
        CatalogSaver Saver;
        SettingsService Settings;
        NoopExecutor Executor;
        GenerationJobQueue Queue;
        SpyPreview Preview;
        std::unique_ptr<GeneratorPresenter> Presenter;
        std::unique_ptr<CatalogBrowserPresenter> Browser;
    };

    bool AllOffOwnerThread(const std::vector<std::thread::id>& ids)
    {
        if (ids.empty())
        {
            return false;
        }
        for (const auto id : ids)
        {
            if (id == std::this_thread::get_id())
            {
                return false;
            }
        }
        return true;
    }

    void CaseFacadeSharedStateAndRoots()
    {
        BrowserFixture fx("facade_roots", false);
        Expect(fx.Browser->GetSnapshot().CurrentRootPath == fx.UserRoot &&
            fx.Browser->CurrentRootPath() == fx.UserRoot,
            "Default browser root is User root");
        Expect(&fx.Browser->GetSnapshot() == &fx.Presenter->GetSnapshot() &&
            &fx.Browser->LastError() == &fx.Presenter->LastError(),
            "Browser exposes identical cached snapshot and LastError reference (no second state)");

        Expect(fx.Browser->SelectUserRoot(), "SelectUserRoot on missing directory enqueues refresh");
        Expect(fx.PumpUntil([&fx]() { return !fx.Browser->GetSnapshot().Busy; }) &&
            fx.Browser->GetSnapshot().BrowserEntries.empty() && !fx.Browser->LastError().has_value(),
            "Missing user root Enumerate treated as empty list without error banner");
        fx.ClearThreads();

        std::filesystem::create_directories(fx.UserRoot / "Sub");
        Expect(fx.SeedRepo.Save(fx.UserRoot / "Top.bin", MakeCatalog("Top", 10), false).HasValue(),
            "Seed Top.bin in user root");
        Expect(fx.SeedRepo.Save(fx.UserRoot / "Sub" / "Nested.bin", MakeCatalog("Nested", 8), false).HasValue(),
            "Seed nested Sub/Nested.bin");
        Expect(std::filesystem::exists(fx.UserRoot / "Top.bin"), "Top file present");

        Expect(fx.SeedRepo.Save(fx.GameRoot / "GameSky.bin", MakeCatalog("GameSky", 11, true), false).HasValue(),
            "Seed protected GameSky.bin in game root");
        Expect(fx.SeedRepo.Save(fx.GameRoot / "GameTwo.bin", MakeCatalog("GameTwo", 9, false, 800), false).HasValue(),
            "Seed GameTwo.bin in game root");

        fx.ClearThreads();
        Expect(fx.Browser->Refresh(), "Refresh combined catalog list");
        Expect(fx.Browser->GetSnapshot().FileName == L"MyStarfield.bin", "Default filename is MyStarfield.bin");
        Expect(fx.PumpUntil([&fx]() {
            return fx.Browser->GetSnapshot().BrowserEntries.size() == 3 && !fx.Browser->GetSnapshot().Busy;
        }), "Combined refresh lists user and game top-level .bin entries together (3, not nested)");
        bool sawUserTop = false;
        bool sawGameOne = false;
        bool sawReadOnly = false;
        for (const auto& entry : fx.Browser->GetSnapshot().BrowserEntries)
        {
            if (entry.Path == fx.UserRoot / "Top.bin")
            {
                sawUserTop = true;
            }
            if (entry.Metadata.DisplayName == "GameTwo")
            {
                sawGameOne = true;
            }
            if (entry.Metadata.DisplayName == "GameSky")
            {
                sawReadOnly = entry.Metadata.ReadOnly;
            }
        }
        Expect(sawUserTop && sawGameOne, "Combined list contains both user Top and game entries");
        for (const auto id : fx.RecordingCatalog.Threads)
        {
            Expect(id != std::this_thread::get_id(), "Enumerate executed off caller thread");
        }

        Expect(fx.Browser->SelectGameRoot(), "SelectGameRoot forwards");
        Expect(fx.Browser->GetSnapshot().BrowserRoot == CatalogBrowserRoot::Game &&
            fx.Browser->CurrentRootPath() == fx.GameRoot && fx.Browser->GetSnapshot().SelectedPath.empty(),
            "Game root selection updates shared root field and clears selection");
        Expect(fx.PumpUntil([&fx]() { return fx.Browser->GetSnapshot().BrowserEntries.size() == 3 &&
            !fx.Browser->GetSnapshot().Busy; }),
            "Combined list stays merged after root selection");
        Expect(sawReadOnly, "Game root entry reports read-only metadata");

        const std::filesystem::path gameBinPath = fx.GameRoot / "GameSky.bin";
        Expect(fx.Browser->SelectEntry(gameBinPath) && !fx.Browser->GetSnapshot().CanDeleteSelected,
            "Built-in game catalog selected is not eligible for user delete");
        Expect(fx.Browser->SelectUserRoot(), "SelectUserRoot forwards");

        const std::filesystem::path topPath = fx.UserRoot / "Top.bin";
        Expect(fx.Browser->SelectEntry(topPath), "SelectEntry sets path and filename");
        Expect(fx.Browser->GetSnapshot().SelectedPath == topPath &&
            fx.Browser->GetSnapshot().FileName == L"Top.bin",
            "SelectedPath and FileName updated from entry");
        Expect(fx.Browser->SetFileName(L"typed name.bin") &&
            fx.Browser->GetSnapshot().FileName == L"typed name.bin",
            "SetFileName stores typed input and reports validity");
        Expect(!fx.Browser->SetFileName(L"..\\bad.bin") &&
            fx.Browser->GetSnapshot().FileName == L"..\\bad.bin",
            "SetFileName keeps partial/invalid text for input control but reports false");
    }

    void CaseBrowserLoadSaveOverwriteAndUnlock()
    {
        BrowserFixture fx("browser_load_save");
        const std::filesystem::path gameBin = fx.GameRoot / "GameSky.bin";
        Expect(fx.SeedRepo.Save(gameBin, MakeCatalog("GameSky", 14, true), false).HasValue(),
            "Seed protected game catalog");

        fx.ClearThreads();
        Expect(fx.Browser->Load(gameBin), "Browser Load(path) forwards to shared worker");
        Expect(fx.PumpUntil([&fx]() { return fx.Presenter->GetActiveCatalog() != nullptr; }),
            "Loaded game catalog shared in GeneratorPresenter");
        Expect(fx.Browser->GetSnapshot().HasActiveCatalog &&
            fx.Browser->GetSnapshot().ActiveMetadata.DisplayName == "GameSky" &&
            fx.Presenter->GetSnapshot().ReadOnlyLocked,
            "Shared active metadata and read-only lock visible on browser snapshot");
        Expect(fx.Preview.ShowCalls.size() == 1 &&
            fx.Preview.Threads.back() == std::this_thread::get_id(),
            "Shared preview called on owner Pump thread");

        fx.RecordingCatalog.ClearThreads();
        fx.RecordingFs.ClearThreads();
        fx.Browser->Refresh();
        Expect(fx.PumpUntil([&fx]() { return !fx.Browser->GetSnapshot().Busy; }) &&
            !fx.RecordingCatalog.Threads.empty() &&
            AllOffOwnerThread(fx.RecordingCatalog.Threads),
            "Browser refresh Enumerate calls all run on worker thread, zero on button callback thread");

        Expect(!fx.Browser->Save(false), "Browser in-place Save refused on protected game catalog");
        Expect(!fx.Browser->SaveAs(false), "Locked protected browser SaveAs refused until Unlock");
        Expect(fx.Browser->Unlock() && fx.Browser->GetSnapshot().ProtectionUnlocked,
            "Browser Unlock forwards to shared presenter");
        Expect(fx.Browser->SetFileName(L"GameCopy.bin"), "SetFileName valid user filename");
        Expect(fx.Browser->SaveAs(false), "Browser SaveAs(bool) uses stored filename");
        const std::filesystem::path copyBin = fx.UserRoot / "GameCopy.bin";
        Expect(fx.PumpUntil([&fx, &copyBin]() { return std::filesystem::exists(copyBin) && !fx.Presenter->GetSnapshot().CatalogDirty; }),
            "Browser SaveAs writes unprotected copy under user root");
        const auto reloadedCopy = fx.StrcRepo.Load(copyBin);
        Expect(reloadedCopy.HasValue() && !reloadedCopy.Value().Metadata.ReadOnly,
            "Browser unlocked copy saved unprotected");

        Expect(fx.Browser->Load(copyBin), "Load saved user copy");
        Expect(fx.PumpUntil([&fx]() {
            return fx.Presenter->GetActiveCatalog() != nullptr &&
                fx.Presenter->GetActiveCatalog()->SourcePath == fx.UserRoot / "GameCopy.bin";
        }), "User copy loaded from User root");

        Expect(fx.Browser->SetFileName(L"OtherCopy.bin") && fx.Browser->SaveAs(false),
            "SaveAs to second new user filename");
        const std::filesystem::path otherBin = fx.UserRoot / "OtherCopy.bin";
        Expect(fx.PumpUntil([&fx, &otherBin]() { return std::filesystem::exists(otherBin) && !fx.Presenter->GetSnapshot().CatalogDirty; }),
            "OtherCopy.bin written");

        const std::string otherOriginal = ReadBinaryFile(otherBin);
        Expect(fx.Browser->SetFileName(L"OtherCopy.bin"), "Re-select same filename");
        Expect(fx.Browser->SaveAs(false), "Unconfirmed overwrite enqueues");
        Expect(fx.PumpUntil([&fx]() {
            return fx.Browser->LastError().has_value() &&
                fx.Browser->LastError()->Code == ErrorCode::OverwriteRefused;
        }) && ReadBinaryFile(otherBin) == otherOriginal,
            "Unconfirmed overwrite refused and original bytes preserved");

        Expect(fx.Browser->SaveAs(L"OtherCopy.bin", true), "Confirmed overwrite overload forwards");
        Expect(fx.PumpUntil([&fx]() { return !fx.Browser->GetSnapshot().CatalogDirty && !fx.Browser->LastError().has_value(); }),
            "Confirmed overwrite succeeds and clears dirty state");

        Expect(fx.Browser->Load(fx.GameRoot / "GameSky.bin"), "Load game catalog again");
        Expect(fx.PumpUntil([&fx]() {
            return fx.Presenter->GetActiveCatalog() != nullptr &&
                fx.Presenter->GetActiveCatalog()->Metadata.DisplayName == "GameSky";
        }), "Game catalog active");
        Expect(!fx.Browser->SetFileName(L"..\\bad.bin") && !fx.Browser->SaveAs(false),
            "Unsafe browser filename refused by SaveAs");
    }

    void CaseBrowserDeleteMatrixAndActivePreserved()
    {
        BrowserFixture fx("browser_delete_matrix");
        const std::filesystem::path keepBin = fx.UserRoot / "Keep.bin";
        const std::filesystem::path delOne = fx.UserRoot / "DelOne.bin";
        const std::filesystem::path delTwo = fx.UserRoot / "DelTwo.bin";
        const std::filesystem::path protectedUser = fx.UserRoot / "ProtectedUser.bin";
        const std::filesystem::path gameBin = fx.GameRoot / "GameSky.bin";

        Expect(fx.SeedRepo.Save(keepBin, MakeCatalog("KeepActive", 12), false).HasValue(), "Seed Keep.bin");
        Expect(fx.SeedRepo.Save(delOne, MakeCatalog("DelOne", 9), false).HasValue(), "Seed DelOne.bin");
        Expect(fx.RecipeRepo.Save(SidecarOf(delOne), GenerationRecipe{}, false).HasValue(), "Seed DelOne sidecar");
        Expect(fx.SeedRepo.Save(delTwo, MakeCatalog("DelTwo", 7, false, 900), false).HasValue(), "Seed DelTwo.bin");
        Expect(fx.SeedRepo.Save(protectedUser, MakeCatalog("ProtectedUser", 6, true, 950), false).HasValue(),
            "Seed STRC ReadOnly user catalog");
        Expect(fx.SeedRepo.Save(gameBin, MakeCatalog("GameSky", 8, true), false).HasValue(), "Seed game bin");

        Expect(fx.Browser->Load(keepBin), "Load Keep.bin to make active");
        Expect(fx.PumpUntil([&fx, &keepBin]() {
            return fx.Presenter->GetActiveCatalog() != nullptr &&
                fx.Presenter->GetActiveCatalog()->SourcePath == fx.UserRoot / "Keep.bin";
        }), "Keep.bin is active catalog");
        const std::string keepBytesBefore = ReadBinaryFile(keepBin);

        Expect(!fx.Browser->Delete(gameBin, true), "Delete of game/built-in root file refused immediately");
        Expect(!fx.Browser->Delete(delOne, false), "Unconfirmed delete refused");
        Expect(std::filesystem::exists(gameBin) && std::filesystem::exists(delOne),
            "Protected and unconfirmed targets still on disk");

        Expect(fx.Browser->SelectEntry(delOne) && fx.Browser->DeleteSelected(true),
            "DeleteSelected confirmed accepted for user file");
        Expect(fx.PumpUntil([&fx, &delOne]() { return !std::filesystem::exists(delOne); }),
            "DelOne.bin deleted by worker");
        Expect(fx.PumpUntil([&fx]() { return !fx.Browser->GetSnapshot().Busy; }), "Delete refresh completed");
        Expect(std::filesystem::exists(SidecarOf(delOne)), "Recipe sidecar retained after catalog delete (D9)");
        Expect(fx.Browser->GetSnapshot().SelectedPath.empty(), "SelectedPath cleared when deleted file was selected");
        Expect(fx.Presenter->GetActiveCatalog() != nullptr &&
            fx.Presenter->GetActiveCatalog()->SourcePath == fx.UserRoot / "Keep.bin" &&
            ReadBinaryFile(keepBin) == keepBytesBefore &&
            fx.Preview.RevertCalls.empty(),
            "Deleting another catalog leaves active catalog and preview untouched");
        bool foundDeleted = false;
        for (const auto& e : fx.Browser->GetSnapshot().BrowserEntries)
        {
            if (e.Path.filename() == L"DelOne.bin")
            {
                foundDeleted = true;
            }
        }
        Expect(!foundDeleted, "Refreshed BrowserEntries exclude deleted catalog");

        Expect(fx.Browser->Delete(delTwo, true), "Path overload Delete forwards");
        Expect(fx.PumpUntil([&fx, &delTwo]() { return !std::filesystem::exists(delTwo); }),
            "DelTwo.bin deleted via path overload");

        Expect(fx.Browser->SelectEntry(protectedUser) && fx.Browser->DeleteSelected(true),
            "Protected user delete task accepted/enqueued");
        Expect(fx.PumpUntil([&fx]() {
            return fx.Browser->LastError().has_value() &&
                fx.Browser->LastError()->Code == ErrorCode::PermissionDenied &&
                !fx.Browser->GetSnapshot().Busy;
        }), "Protected user STRC ReadOnly file deletion refused with PermissionDenied");
        Expect(std::filesystem::exists(protectedUser), "Protected user catalog file unchanged on disk");
        Expect(fx.Presenter->GetActiveCatalog() != nullptr &&
            fx.Presenter->GetActiveCatalog()->Metadata.DisplayName == "KeepActive",
            "Failed delete preserves active catalog");
    }

    void CaseBrowserSharedRevertAndLock()
    {
        BrowserFixture fx("browser_shared_revert");
        const std::filesystem::path userBin = fx.UserRoot / "OriginalUser.bin";
        Expect(fx.SeedRepo.Save(userBin, MakeCatalog("OriginalUser", 10), false).HasValue(), "Seed original user catalog");
        Expect(fx.Browser->Load(userBin), "Browser loads original catalog");
        Expect(fx.PumpUntil([&fx]() { return fx.Presenter->GetActiveCatalog() != nullptr; }), "Original loaded");

        GenerationSettings settings = fx.Presenter->GetDraftRecipe().Settings;
        settings.Count = 2000;
        settings.HeroCount = 50;
        fx.Presenter->SetGenerationSettings(settings);

        Expect(fx.Browser->GetSnapshot().StatusKey == fx.Presenter->GetSnapshot().StatusKey &&
            fx.Browser->GetSnapshot().DraftDirty,
            "Shared status and dirty state visible through browser facade");
        Expect(fx.Browser->Lock() && !fx.Browser->GetSnapshot().ProtectionUnlocked,
            "Browser Lock forwards");
        Expect(fx.Browser->SetProtectionUnlocked(true) && fx.Browser->GetSnapshot().ProtectionUnlocked, "SetProtectionUnlocked(true) forwards");
        fx.Browser->Lock();
        Expect(fx.Browser->RevertPreview(true) == false, "Browser Revert with no previous snapshot returns false");
        Expect(fx.Presenter->GetActiveCatalog()->Metadata.DisplayName == "OriginalUser",
            "Active catalog remains original after empty Revert");
    }
}

int main()
{
    std::cout.setf(std::ios::unitbuf);
    std::error_code ec;
    std::filesystem::remove_all(TestRoot(), ec);

    RunCase("facade_shared_state_and_roots", &CaseFacadeSharedStateAndRoots);
    RunCase("browser_load_save_overwrite_and_unlock", &CaseBrowserLoadSaveOverwriteAndUnlock);
    RunCase("browser_delete_matrix_and_active_preserved", &CaseBrowserDeleteMatrixAndActivePreserved);
    RunCase("browser_shared_revert_and_lock", &CaseBrowserSharedRevertAndLock);

    std::filesystem::remove_all(TestRoot(), ec);
    std::cout << "SUMMARY: cases " << g_casesPassed << "/" << g_casesRun
        << " checks " << (g_checks - g_failures) << "/" << g_checks
        << " failures " << g_failures << '\n';
    return g_failures == 0 ? 0 : 1;
}
