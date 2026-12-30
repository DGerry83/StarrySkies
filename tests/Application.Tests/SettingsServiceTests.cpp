#include "Application/Settings/SettingsService.h"

#if defined(_WINDOWS_) || defined(_D3D11_H_) || defined(_F4SE_)
#error "SettingsService Application headers must not pull Windows, D3D, or F4SE headers"
#endif

#include "Application/Persistence/IAtomicFileWriter.h"
#include "Application/Persistence/IClock.h"
#include "Application/Persistence/IFileSystem.h"
#include "Application/Persistence/Result.h"
#include "Core/Rendering/RenderSettings.h"
#include "Core/Rendering/RenderSettingsValidator.h"
#include "Infrastructure/Persistence/AtomicFileWriter.h"
#include "Infrastructure/Persistence/JsonSettingsRepository.h"
#include "Infrastructure/Persistence/WindowsFileSystem.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#ifdef DeleteFile
#undef DeleteFile
#endif

#include <nlohmann/json.hpp>

#include <cmath>
#include <cstring>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <malloc.h>
#include <new>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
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
void operator delete(void* p, std::size_t, std::align_val_t) noexcept { _aligned_free(p); }
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept { _aligned_free(p); }

namespace
{
    using namespace StarrySkies;
    using nlohmann::json;

    static_assert(_MSVC_LANG >= 202302L, "SettingsServiceTests require C++23 or later");
    static_assert(!std::is_copy_constructible_v<SettingsService>);
    static_assert(!std::is_move_constructible_v<SettingsService>);
    static_assert(std::is_same_v<decltype(&SettingsService::Load),
        bool (SettingsService::*)(const std::filesystem::path&) noexcept>);
    static_assert(std::is_same_v<decltype(&SettingsService::GetSnapshot),
        const SettingsSnapshot& (SettingsService::*)() const noexcept>);
    static_assert(std::is_same_v<decltype(&SettingsService::UpdateRenderSettings),
        bool (SettingsService::*)(const RenderSettings&) noexcept>);
    static_assert(std::is_same_v<decltype(&SettingsService::UpdateUiState),
        bool (SettingsService::*)(const UiState&) noexcept>);
    static_assert(std::is_same_v<decltype(&SettingsService::UpdateRecipe),
        bool (SettingsService::*)(const GenerationRecipe&) noexcept>);
    static_assert(std::is_same_v<decltype(&SettingsService::UpdateActiveCatalogPath),
        bool (SettingsService::*)(const std::filesystem::path&) noexcept>);
    static_assert(std::is_same_v<decltype(&SettingsService::SetDetailedGpuDiagnostics),
        bool (SettingsService::*)(bool) noexcept>);
    static_assert(std::is_same_v<decltype(&SettingsService::SetDiagnosticLogging),
        bool (SettingsService::*)(bool) noexcept>);
    static_assert(std::is_same_v<decltype(&SettingsService::ResetDefaults),
        bool (SettingsService::*)() noexcept>);
    static_assert(std::is_same_v<decltype(&SettingsService::Flush),
        bool (SettingsService::*)(bool) noexcept>);
    static_assert(std::is_same_v<decltype(&SettingsService::LastWarning),
        const std::optional<Error>& (SettingsService::*)() const noexcept>);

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

    class FakeClock final : public IClock
    {
    public:
        double NowMilliseconds() const override
        {
            ++Calls;
            if (ThrowOnRead)
            {
                throw std::runtime_error("fake clock failure");
            }
            return Now;
        }

        mutable std::size_t Calls{0};
        double Now{0.0};
        bool ThrowOnRead{false};
    };

    class FakeSettingsRepository final : public ISettingsRepository
    {
    public:
        Result<SettingsSnapshot> Load(const std::filesystem::path& path) const override
        {
            ++LoadCalls;
            LastLoadPath = path;
            if (LoadThrows)
            {
                throw std::runtime_error("fake load failure");
            }
            if (LoadFails)
            {
                return Result<SettingsSnapshot>::Failure(LoadError);
            }
            return Result<SettingsSnapshot>::Success(LoadedSnapshot);
        }

        Result<SaveReceipt> Save(const std::filesystem::path& path, const SettingsSnapshot& snapshot) const override
        {
            ++SaveCalls;
            LastSavePath = path;
            SavedSnapshots.push_back(snapshot);
            if (SaveThrows)
            {
                throw std::runtime_error("fake save failure");
            }
            if (SaveFails)
            {
                return Result<SaveReceipt>::Failure(SaveError);
            }
            SaveReceipt receipt;
            receipt.Path = path;
            receipt.BytesWritten = 2048;
            receipt.Overwritten = true;
            return Result<SaveReceipt>::Success(receipt);
        }

        Result<BackupReceipt> Backup(const std::filesystem::path& path) const override
        {
            ++BackupCalls;
            return Result<BackupReceipt>::Failure(
                MakeTestError(ErrorCode::Unknown, "Unexpected Backup call", path.string().c_str()));
        }

        mutable std::size_t LoadCalls{0};
        mutable std::size_t SaveCalls{0};
        mutable std::size_t BackupCalls{0};
        mutable std::filesystem::path LastLoadPath{};
        mutable std::filesystem::path LastSavePath{};
        mutable std::vector<SettingsSnapshot> SavedSnapshots{};
        bool LoadFails{false};
        bool LoadThrows{false};
        bool SaveFails{false};
        bool SaveThrows{false};
        Error LoadError{MakeTestError(ErrorCode::InvalidArgument, "load failed", "schemaVersion")};
        Error SaveError{MakeTestError(ErrorCode::WriteFailed, "write failed")};
        SettingsSnapshot LoadedSnapshot{};
    };

    std::filesystem::path TestRoot()
    {
        return std::filesystem::current_path() / "build" / "chunks" / "c21" / "test-output";
    }

    std::filesystem::path FreshCaseDir(const char* name)
    {
        const std::filesystem::path dir = TestRoot() / name;
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        std::filesystem::create_directories(dir, ec);
        return dir;
    }

    std::string ReadWholeFile(const std::filesystem::path& path)
    {
        std::ifstream stream(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
    }

    void WriteWholeFile(const std::filesystem::path& path, const std::string& bytes)
    {
        std::ofstream stream(path, std::ios::binary | std::ios::trunc);
        stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    }

    std::size_t CountEntries(const std::filesystem::path& dir)
    {
        std::size_t count = 0;
        for (const auto& entry : std::filesystem::directory_iterator(dir))
        {
            (void)entry;
            ++count;
        }
        return count;
    }

    bool HasTempFiles(const std::filesystem::path& dir)
    {
        for (const auto& entry : std::filesystem::directory_iterator(dir))
        {
            if (entry.path().extension() == L".tmp")
            {
                return true;
            }
        }
        return false;
    }

    RenderSettings MakeNonDefaultRender()
    {
        RenderSettings render;
        render.Exposure = 5.25F;
        render.SizeMode = StarSizeMode::Angular;
        render.AngularSigma = 1.6F;
        render.LegacyPixelSigma = 1.75F;
        render.BloomMode = BloomMode::Game;
        render.BloomPipeline = CustomBloomPipeline::Classic;
        render.BloomThreshold = 0.04F;
        render.BloomIntensity = 1.2F;
        render.Extinction = 0.75F;
        render.Dimming = 0.4F;
        return render;
    }

    UiState MakeNonDefaultUi()
    {
        UiState ui;
        ui.Scale = 150;
        ui.PreviewVisible = true;
        ui.PreviewPanelWidth = 450;
        ui.CurrentPage = "page.generator";
        ui.SelectedCatalog = std::filesystem::path(L"C:\\StarrySkies\\Catalogs\\Selected Stars.bin");
        return ui;
    }

    SettingsSnapshot MakeFullNonDefaultSnapshot()
    {
        SettingsSnapshot snapshot;
        snapshot.Render = MakeNonDefaultRender();
        snapshot.Ui = MakeNonDefaultUi();
        snapshot.ActiveCatalogPath = std::filesystem::path(L"C:\\StarrySkies\\Catalogs\\Active.bin");
        snapshot.DetailedGpuDiagnostics = true;
        snapshot.DiagnosticLogging = true;
        snapshot.Recipe.Settings.Seed = 77777;
        snapshot.Recipe.Settings.Count = 80000;
        snapshot.Recipe.Settings.HeroCount = 256;
        snapshot.Recipe.Settings.MinMagnitude = -0.5F;
        snapshot.Recipe.Settings.MaxMagnitude = 9.0F;
        snapshot.Recipe.Settings.BandBoost = 2.5F;
        return snapshot;
    }

    struct RealRepoHarness
    {
        explicit RealRepoHarness(const char* caseName)
            : Root(FreshCaseDir(caseName))
            , Path(Root / "settings.json")
            , Roots{ApprovedRoot{Root, FileRootKind::Settings, false}}
            , FileSystem(Roots)
            , Writer(Roots)
            , Repository(FileSystem, Writer)
        {
        }

        std::filesystem::path Root;
        std::filesystem::path Path;
        std::vector<ApprovedRoot> Roots;
        WindowsFileSystem FileSystem;
        AtomicFileWriter Writer;
        JsonSettingsRepository Repository;
    };

    BOOL WINAPI FailWriteFileOp(HANDLE, LPCVOID, DWORD, LPDWORD, LPOVERLAPPED)
    {
        ::SetLastError(ERROR_DISK_FULL);
        return 0;
    }

    BOOL WINAPI FailFlushOp(HANDLE)
    {
        ::SetLastError(ERROR_IO_DEVICE);
        return 0;
    }

    BOOL WINAPI FailMoveOp(LPCWSTR, LPCWSTR, DWORD)
    {
        ::SetLastError(ERROR_ACCESS_DENIED);
        return 0;
    }

    void CaseMissingFileReturnsDefaultsNoWrite()
    {
        {
            FakeClock clock;
            FakeSettingsRepository repo;
            repo.LoadFails = true;
            repo.LoadError = MakeTestError(ErrorCode::NotFound, "missing file");
            SettingsService service(repo, clock);
            const std::filesystem::path path = L"C:\\Settings\\settings.json";

            Expect(!service.Load(path), "Missing file Load returns false");
            Expect(service.GetSnapshot() == SettingsSnapshot{}, "Missing file Load yields default snapshot");
            Expect(!service.LastWarning().has_value(), "Missing file Load produces no warning");
            Expect(repo.SaveCalls == 0, "Missing file Load performs no Save");
            Expect(!service.Flush(false) && !service.Flush(true), "Clean service after missing Load does not Flush");
            Expect(repo.SaveCalls == 0, "Flush after missing Load writes nothing");
            Expect(repo.BackupCalls == 0, "Load/Flush never call Backup");
        }

        RealRepoHarness real("missing_real");
        FakeClock clock;
        SettingsService service(real.Repository, clock);
        Expect(!service.Load(real.Path), "Real missing file Load returns false");
        Expect(service.GetSnapshot() == SettingsSnapshot{}, "Real missing file Load defaults");
        Expect(!service.LastWarning().has_value(), "Real missing file Load no warning");
        Expect(!std::filesystem::exists(real.Path), "Missing file not created on Load");

        Expect(service.UpdateRenderSettings(MakeNonDefaultRender()), "Valid edit after missing Load accepted");
        clock.Now = 500.0;
        Expect(service.Flush(false), "Dirty edit flushed at +500 ms to previously missing path");
        Expect(std::filesystem::exists(real.Path), "Flush created settings file");

        SettingsService reloaded(real.Repository, clock);
        Expect(reloaded.Load(real.Path), "Reload created file succeeds");
        Expect(reloaded.GetSnapshot().Render == MakeNonDefaultRender(), "Reload sees flushed render settings");
        Expect(reloaded.GetSnapshot().Ui == UiState{}, "Reload preserves default Ui");
    }

    void CaseInvalidAndFutureSchemaPreservation()
    {
        const std::string malformed = "{ \"schemaVersion\": 1, broken json\n";
        {
            RealRepoHarness real("invalid_json");
            WriteWholeFile(real.Path, malformed);
            FakeClock clock;
            SettingsService service(real.Repository, clock);

            Expect(!service.Load(real.Path), "Malformed JSON Load returns false");
            Expect(service.GetSnapshot() == SettingsSnapshot{}, "Malformed JSON Load yields defaults");
            Expect(service.LastWarning().has_value(), "Malformed JSON Load sets warning");
            Expect(service.LastWarning().has_value() && service.LastWarning()->Code == ErrorCode::InvalidArgument,
                "Malformed JSON warning is InvalidArgument");
            Expect(!service.Flush(true) && !service.Flush(false), "Clean failed Load never flushes");
            Expect(ReadWholeFile(real.Path) == malformed, "Malformed source bytes preserved after Load and Flush");
            Expect(!std::filesystem::exists(real.Path.wstring() + L".bak"), "No .bak created during Load");

            RenderSettings edited = MakeNonDefaultRender();
            Expect(service.UpdateRenderSettings(edited), "Edit after corrupt load accepted");
            Expect(service.Flush(true), "Explicit dirty Flush may replace corrupt non-future file");
            Expect(!service.LastWarning().has_value(), "Successful flush clears warning");
            Expect(!HasTempFiles(real.Root), "No temp files remain after replacing corrupt file");
            const json written = json::parse(ReadWholeFile(real.Path));
            Expect(written.size() == 20, "Replacement file has 20 root keys");

            SettingsService reloaded(real.Repository, clock);
            Expect(reloaded.Load(real.Path) && reloaded.GetSnapshot().Render == edited,
                "Replaced corrupt file reloads edited settings");
        }

        const std::string future = "{\n  \"schemaVersion\": 2,\n  \"render.exposure\": 7.0\n}\n";
        {
            RealRepoHarness real("future_schema");
            WriteWholeFile(real.Path, future);
            FakeClock clock;
            SettingsService service(real.Repository, clock);

            Expect(!service.Load(real.Path), "Future schema Load returns false");
            Expect(service.GetSnapshot() == SettingsSnapshot{}, "Future schema Load yields defaults");
            Expect(service.LastWarning().has_value()
                && service.LastWarning()->Field == std::optional<std::string>("schemaVersion"),
                "Future schema warning identifies schemaVersion");
            Expect(!service.Flush(true), "Clean future-schema Load does not flush");
            Expect(ReadWholeFile(real.Path) == future, "Future schema bytes preserved after Load");

            Expect(service.UpdateRenderSettings(MakeNonDefaultRender()), "Edit after future load marks dirty");
            Expect(!service.Flush(true), "Repository refuses overwriting future schema on Flush");
            Expect(service.GetSnapshot().Render == MakeNonDefaultRender(),
                "Failed future-overwrite Flush keeps edited in-memory RenderSettings");
            Expect(service.LastWarning().has_value(), "Refused future overwrite sets warning");
            Expect(!service.Flush(true), "Second dirty Flush retries and is refused by repository without losing state");
            Expect(ReadWholeFile(real.Path) == future, "Future schema source bytes still intact after refused saves");
        }

        const std::string zeroSchema = "{\"schemaVersion\":0}";
        {
            RealRepoHarness real("zero_schema");
            WriteWholeFile(real.Path, zeroSchema);
            FakeClock clock;
            SettingsService service(real.Repository, clock);
            Expect(!service.Load(real.Path), "schemaVersion 0 Load returns false");
            Expect(service.GetSnapshot() == SettingsSnapshot{}, "schemaVersion 0 yields defaults");
            Expect(service.LastWarning().has_value(), "schemaVersion 0 sets warning");
            Expect(ReadWholeFile(real.Path) == zeroSchema, "schemaVersion 0 bytes preserved");
        }
    }

    void CaseEveryFieldRoundtripAndFull18Keys()
    {
        RealRepoHarness real("roundtrip");
        const SettingsSnapshot expected = MakeFullNonDefaultSnapshot();
        {
            auto saved = real.Repository.Save(real.Path, expected);
            Expect(saved.HasValue(), "Repository saved full snapshot fixture");
        }

        FakeClock clock;
        SettingsService service(real.Repository, clock);
        Expect(service.Load(real.Path), "Service Load valid full snapshot returns true");
        Expect(service.GetSnapshot() == expected, "Loaded snapshot matches every persisted field");
        Expect(!service.LastWarning().has_value(), "Valid Load has no warning");
        Expect(!service.Flush(true), "Clean loaded snapshot Flush(true) does not write");

        const json doc = json::parse(ReadWholeFile(real.Path));
        const char* expectedKeys[] = {
            "schemaVersion", "render.exposure", "render.sizeMode", "render.angularSigma",
            "render.legacyPixelSigma", "render.bloomMode", "render.customBloomPipeline",
            "render.bloomQuality", "render.bloomThreshold", "render.bloomIntensity", "render.extinction", "render.dimming",
            "ui.scale", "ui.previewState", "ui.currentPage", "ui.selectedCatalog",
            "catalog.activePath", "diagnostics.detailedGpu", "diagnostics.logging", "generator.recipe",
        };
        Expect(doc.is_object() && doc.size() == 20, "Saved JSON has exactly 20 root keys");
        bool allKeysPresent = doc.is_object();
        for (const char* key : expectedKeys)
        {
            if (!doc.contains(key))
            {
                allKeysPresent = false;
            }
        }
        Expect(allKeysPresent, "All exact 19 root keys present");

        Expect(service.SetDetailedGpuDiagnostics(false), "SetDetailedGpuDiagnostics(false) accepted");
        Expect(service.Flush(true), "Flush writes diagnostics change");
        SettingsSnapshot expected2 = expected;
        expected2.DetailedGpuDiagnostics = false;
        SettingsService service2(real.Repository, clock);
        Expect(service2.Load(real.Path) && service2.GetSnapshot() == expected2,
            "Roundtrip after diagnostics toggle matches every field");

        Expect(service2.UpdateUiState(MakeNonDefaultUi()), "UiState valid baseline");
        UiState ui;
        ui.Scale = 200;
        ui.PreviewVisible = true;
        ui.PreviewPanelWidth = 520;
        ui.CurrentPage = "page.diagnostics";
        ui.SelectedCatalog = std::nullopt;
        Expect(service2.UpdateUiState(ui), "UiState boundary width 520 and max scale accepted");
        Expect(service2.Flush(true), "UiState flushed");
        SettingsService service3(real.Repository, clock);
        Expect(service3.Load(real.Path) && service3.GetSnapshot().Ui == ui,
            "UiState exact reload for boundary values and nullopt selection");

        ui.Scale = 125;
        ui.PreviewPanelWidth = 320;
        ui.CurrentPage = "page.catalogs";
        ui.SelectedCatalog = std::filesystem::path(L"C:\\Catalogs\\Unicode_\u00e4.bin");
        Expect(service3.UpdateUiState(ui) && service3.Flush(true), "Second UiState edit and flush");
        SettingsService service4(real.Repository, clock);
        Expect(service4.Load(real.Path) && service4.GetSnapshot().Ui == ui,
            "UiState exact reload for 320 width and UTF-8 selection");

        Expect(service4.UpdateUiState(UiState{}) && service4.Flush(true), "Default UiState edit and flush");
        SettingsService service5(real.Repository, clock);
        Expect(service5.Load(real.Path) && service5.GetSnapshot().Ui == UiState{},
            "Default UiState roundtrips (nullopt vs empty path stability)");
    }

    void CaseLegacyCustomAndOffLoadMigrateToGame()
    {
        for (BloomMode legacyMode : {BloomMode::Custom, BloomMode::Off})
        {
            FakeClock clock;
            clock.Now = 2000.0;
            FakeSettingsRepository repo;
            SettingsSnapshot seed = MakeFullNonDefaultSnapshot();
            seed.Render.BloomMode = legacyMode;
            repo.LoadedSnapshot = seed;

            SettingsService service(repo, clock);
            Expect(service.Load(L"C:\\Settings\\legacy.json"), "legacy Custom/Off Load returns true");
            SettingsSnapshot expected = seed;
            expected.Render.BloomMode = BloomMode::Game;
            Expect(service.GetSnapshot() == expected,
                "legacy Custom/Off Load changes only BloomMode to Game");
            Expect(service.LastWarning() == std::nullopt, "legacy bloom normalization emits no warning");
            Expect(!service.Flush(false), "migration dirty state debounced immediately after Load");
            clock.Now = 2499.0;
            Expect(!service.Flush(false), "migration not flushed before 500 ms");
            clock.Now = 2500.0;
            Expect(service.Flush(false), "migration flushed at 500 ms by debounce");
            Expect(repo.SaveCalls == 1u && repo.SavedSnapshots.back() == expected,
                "migration flush persists normalized Game snapshot once");
            Expect(!service.Flush(true), "clean after migration flush");

            SettingsService reloaded(repo, clock);
            repo.LoadedSnapshot = expected;
            Expect(reloaded.Load(L"C:\\Settings\\legacy.json"), "normalized snapshot reload succeeds");
            Expect(!reloaded.Flush(true) && !reloaded.Flush(false),
                "ordinary Game Load stays clean and does not dirty settings");
        }

        for (const char* modeText : {"Custom", "Off"})
        {
            const std::string caseName = std::string("legacy_json_") + modeText;
            RealRepoHarness real(caseName.c_str());
            SettingsSnapshot seed = MakeFullNonDefaultSnapshot();
            seed.Render.BloomMode = std::strcmp(modeText, "Custom") == 0 ? BloomMode::Custom : BloomMode::Off;
            Expect(real.Repository.Save(real.Path, seed).HasValue(), "seed legacy JSON via repository Save");
            const json legacyDoc = json::parse(ReadWholeFile(real.Path));
            Expect(legacyDoc.at("render.bloomMode") == modeText, "legacy JSON contains Custom/Off mode string");

            FakeClock clock;
            clock.Now = 1000.0;
            SettingsService service(real.Repository, clock);
            Expect(service.Load(real.Path), "real JSON legacy Load parses and returns true");
            SettingsSnapshot expected = seed;
            expected.Render.BloomMode = BloomMode::Game;
            Expect(service.GetSnapshot() == expected, "real JSON legacy Load preserves all other valid fields");
            Expect(!service.Flush(false), "real JSON migration debounced before 500 ms");
            clock.Now = 1500.0;
            Expect(service.Flush(false), "real JSON migration saved after 500 ms");
            const json migratedDoc = json::parse(ReadWholeFile(real.Path));
            Expect(migratedDoc.at("render.bloomMode") == "Game" && migratedDoc.size() == 20u,
                "migrated JSON has bloomMode Game and keeps all 20 keys");

            SettingsService cleanReload(real.Repository, clock);
            Expect(cleanReload.Load(real.Path), "re-read migrated JSON succeeds");
            Expect(cleanReload.GetSnapshot() == expected, "re-read migrated JSON returns Game with preserved fields");
            Expect(!cleanReload.Flush(true), "re-read migrated JSON is clean without further writes");
        }
    }

    void CaseRenderValidationAllBloomModesAndRejection()
    {
        FakeClock clock;
        FakeSettingsRepository repo;
        SettingsService service(repo, clock);

        RenderSettings base = RenderSettings{};
        for (BloomMode mode : {BloomMode::Game, BloomMode::Custom, BloomMode::Off})
        {
            RenderSettings candidate = base;
            candidate.BloomMode = mode;
            Expect(service.UpdateRenderSettings(candidate), "BloomMode accepted and validated");
            Expect(service.GetSnapshot().Render.BloomMode == mode, "BloomMode stored in snapshot");
        }

        RenderSettings minBounds;
        minBounds.Exposure = -2.0F;
        minBounds.SizeMode = StarSizeMode::Angular;
        minBounds.AngularSigma = 1.0F;
        minBounds.LegacyPixelSigma = 0.5F;
        minBounds.BloomMode = BloomMode::Off;
        minBounds.BloomPipeline = CustomBloomPipeline::Classic;
        minBounds.BloomThreshold = 0.0F;
        minBounds.BloomIntensity = 0.0F;
        minBounds.Extinction = 0.0F;
        minBounds.Dimming = 0.0F;
        Expect(service.UpdateRenderSettings(minBounds) && service.GetSnapshot().Render == minBounds,
            "Render minimum bounds all accepted");

        RenderSettings maxBounds;
        maxBounds.Exposure = 8.0F;
        maxBounds.SizeMode = StarSizeMode::Legacy;
        maxBounds.AngularSigma = 2.0F;
        maxBounds.LegacyPixelSigma = 4.0F;
        maxBounds.BloomMode = BloomMode::Game;
        maxBounds.BloomPipeline = CustomBloomPipeline::SoftHdr;
        maxBounds.BloomThreshold = 0.1F;
        maxBounds.BloomIntensity = 2.0F;
        maxBounds.Extinction = 2.0F;
        maxBounds.Dimming = 2.0F;
        Expect(service.UpdateRenderSettings(maxBounds) && service.GetSnapshot().Render == maxBounds,
            "Render maximum bounds all accepted");

        clock.Now = 500.0;
        Expect(service.Flush(false), "Initial valid batch flushed once at 500 ms");
        Expect(repo.SaveCalls == 1, "Exactly one Save after initial batch");
        const RenderSettings lastValid = service.GetSnapshot().Render;

        std::vector<RenderSettings> invalids;
        auto withMut = [&](auto fn) { RenderSettings r = lastValid; fn(r); invalids.push_back(r); };
        withMut([](RenderSettings& r) { r.Exposure = -2.01F; });
        withMut([](RenderSettings& r) { r.Exposure = 8.01F; });
        withMut([](RenderSettings& r) { r.Exposure = std::numeric_limits<float>::quiet_NaN(); });
        withMut([](RenderSettings& r) { r.Exposure = std::numeric_limits<float>::infinity(); });
        withMut([](RenderSettings& r) { r.AngularSigma = 0.99F; });
        withMut([](RenderSettings& r) { r.AngularSigma = 2.01F; });
        withMut([](RenderSettings& r) { r.LegacyPixelSigma = 0.49F; });
        withMut([](RenderSettings& r) { r.LegacyPixelSigma = 4.01F; });
        withMut([](RenderSettings& r) { r.SizeMode = static_cast<StarSizeMode>(77); });
        withMut([](RenderSettings& r) { r.BloomMode = static_cast<BloomMode>(9); });
        withMut([](RenderSettings& r) { r.BloomPipeline = static_cast<CustomBloomPipeline>(9); });
        withMut([](RenderSettings& r) { r.BloomThreshold = -0.001F; });
        withMut([](RenderSettings& r) { r.BloomThreshold = 0.101F; });
        withMut([](RenderSettings& r) { r.BloomIntensity = -0.01F; });
        withMut([](RenderSettings& r) { r.BloomIntensity = 2.01F; });
        withMut([](RenderSettings& r) { r.Extinction = -0.01F; });
        withMut([](RenderSettings& r) { r.Extinction = 2.01F; });
        withMut([](RenderSettings& r) { r.Dimming = -0.01F; });
        withMut([](RenderSettings& r) { r.Dimming = 2.01F; });

        for (const RenderSettings& bad : invalids)
        {
            Expect(!service.UpdateRenderSettings(bad), "Invalid render edit rejected");
            Expect(service.GetSnapshot().Render == lastValid, "Invalid render edit leaves last-valid RenderSettings");
        }
        Expect(!service.Flush(true), "Rejected render edits never mark clean service dirty");
        Expect(repo.SaveCalls == 1, "No extra Save after invalid render edits");

        clock.Now = 2000.0;
        RenderSettings nextValid = lastValid;
        nextValid.Exposure = 4.0F;
        Expect(service.UpdateRenderSettings(nextValid), "New valid edit marks dirty at t=2000");
        Expect(!service.UpdateRenderSettings(invalids.front()), "Invalid edit while dirty rejected");
        Expect(service.GetSnapshot().Render == nextValid, "Last valid preserved while dirty");
        clock.Now = 2499.0;
        Expect(!service.Flush(false), "Invalid edit did not advance debounce anchor");
        clock.Now = 2500.0;
        Expect(service.Flush(false), "Original edit anchor reaches 500 ms unaffected by invalid edit");
        Expect(repo.SavedSnapshots.back().Render == nextValid, "Flushed snapshot is last valid render");
    }

    void CaseUiValidationAndDiagnosticsFlag()
    {
        FakeClock clock;
        FakeSettingsRepository repo;
        SettingsService service(repo, clock);

        for (int scale : {100, 125, 150, 200})
        {
            UiState ui = service.GetSnapshot().Ui;
            ui.Scale = scale;
            Expect(service.UpdateUiState(ui) && service.GetSnapshot().Ui.Scale == scale,
                "Valid UI scale accepted");
        }

        const SettingsSnapshot cleanBeforeInvalid = service.GetSnapshot();
        for (int badScale : {-1, 0, 99, 101, 124, 126, 150 + 1, 199, 201, 300})
        {
            UiState ui = cleanBeforeInvalid.Ui;
            ui.Scale = badScale;
            Expect(!service.UpdateUiState(ui), "Invalid UI scale rejected");
        }

        for (int badWidth : {239, 240, 319, 521, 800, 801, 0, -5})
        {
            UiState ui = cleanBeforeInvalid.Ui;
            ui.PreviewPanelWidth = badWidth;
            Expect(!service.UpdateUiState(ui), "Out-of-C10-range preview panel width rejected");
        }

        UiState validWidth = cleanBeforeInvalid.Ui;
        validWidth.PreviewPanelWidth = 320;
        Expect(service.UpdateUiState(validWidth), "Width 320 accepted");
        validWidth.PreviewPanelWidth = 520;
        Expect(service.UpdateUiState(validWidth), "Width 520 accepted");

        for (const char* badPage : {"", "page.custom", "page.Rendering", "page.rendering ", "rendering"})
        {
            UiState ui = validWidth;
            ui.CurrentPage = badPage;
            Expect(!service.UpdateUiState(ui), "Page outside four-page allowlist rejected");
        }
        for (const char* goodPage : {"page.rendering", "page.catalogs", "page.generator", "page.diagnostics"})
        {
            UiState ui = validWidth;
            ui.CurrentPage = goodPage;
            Expect(service.UpdateUiState(ui) && service.GetSnapshot().Ui.CurrentPage == goodPage,
                "Allowlisted page accepted");
        }

        UiState nulPathUi = validWidth;
        const std::wstring nulWstring(L"C:\\a\0b", 6);
        nulPathUi.SelectedCatalog = std::filesystem::path(nulWstring);
        Expect(!service.UpdateUiState(nulPathUi), "SelectedCatalog with embedded NUL rejected");

        UiState emptyPathUi = validWidth;
        emptyPathUi.SelectedCatalog = std::filesystem::path{};
        Expect(!service.UpdateUiState(emptyPathUi), "SelectedCatalog present-but-empty path rejected");

        const SettingsSnapshot beforeFlag = service.GetSnapshot();
        Expect(service.SetDetailedGpuDiagnostics(true), "SetDetailedGpuDiagnostics(true) returns true");
        Expect(service.GetSnapshot().DetailedGpuDiagnostics, "DetailedGpuDiagnostics set true");
        Expect(service.GetSnapshot().Ui == beforeFlag.Ui, "SetDetailedGpuDiagnostics preserves UiState");

        FakeSettingsRepository repo2;
        SettingsService cleanSvc(repo2, clock);
        Expect(cleanSvc.SetDetailedGpuDiagnostics(true) && cleanSvc.Flush(true), "Diagnostics flag dirty and flushes");
        Expect(repo2.SavedSnapshots.size() == 1 && repo2.SavedSnapshots.front().DetailedGpuDiagnostics,
            "Persisted snapshot carries diagnostics flag");

        Expect(cleanSvc.SetDetailedGpuDiagnostics(false) && cleanSvc.Flush(true),
            "SetDetailedGpuDiagnostics(false) dirty and flushes");
        Expect(!repo2.SavedSnapshots.back().DetailedGpuDiagnostics, "Persisted snapshot flag false");
        Expect(!cleanSvc.GetSnapshot().DiagnosticLogging, "Diagnostic logging defaults false");
        Expect(cleanSvc.SetDiagnosticLogging(true) && cleanSvc.Flush(true),
            "Diagnostic logging flag dirty and flushes");
        Expect(repo2.SavedSnapshots.back().DiagnosticLogging, "Persisted snapshot enables diagnostic logging");
        Expect(cleanSvc.SetDiagnosticLogging(false) && cleanSvc.Flush(true),
            "Diagnostic logging disable dirty and flushes");
        Expect(!repo2.SavedSnapshots.back().DiagnosticLogging, "Persisted snapshot disables diagnostic logging");
    }

    void CaseResetDefaultsScopeAndDirty()
    {
        FakeClock clock;
        FakeSettingsRepository repo;
        SettingsSnapshot loaded = MakeFullNonDefaultSnapshot();
        loaded.SchemaVersion = 1;
        repo.LoadedSnapshot = loaded;
        SettingsService service(repo, clock);
        Expect(service.Load(L"C:\\Settings\\settings.json"), "Loaded non-default snapshot");

        clock.Now = 1000.0;
        Expect(service.ResetDefaults(), "ResetDefaults returns true");
        const SettingsSnapshot& after = service.GetSnapshot();
        Expect(after.Render == RenderSettings{}, "ResetDefaults restores RenderSettings defaults");
        Expect(after.Ui == loaded.Ui, "ResetDefaults preserves UiState");
        Expect(after.ActiveCatalogPath == loaded.ActiveCatalogPath, "ResetDefaults preserves ActiveCatalogPath");
        Expect(after.DetailedGpuDiagnostics == loaded.DetailedGpuDiagnostics,
            "ResetDefaults preserves DetailedGpuDiagnostics");
        Expect(after.DiagnosticLogging == loaded.DiagnosticLogging,
            "ResetDefaults preserves DiagnosticLogging");
        Expect(after.Recipe == loaded.Recipe && after.SchemaVersion == loaded.SchemaVersion,
            "ResetDefaults preserves Recipe and SchemaVersion");
        clock.Now = 1499.999;
        Expect(!service.Flush(false), "ResetDefaults debounced before 500 ms");
        clock.Now = 1500.0;
        Expect(service.Flush(false), "ResetDefaults marked dirty (t=1500 flushes) at 500 ms");
        Expect(repo.SavedSnapshots.size() == 1, "ResetDefaults persisted once");
    }

    void CaseExact500MsDebounceTrailingAndBackwards()
    {
        FakeClock clock;
        FakeSettingsRepository repo;
        SettingsService service(repo, clock);

        clock.Now = 1000.0;
        RenderSettings r1 = RenderSettings{};
        r1.Exposure = 4.0F;
        Expect(service.UpdateRenderSettings(r1), "Edit at t=1000 accepted");

        clock.Now = 1499.999;
        Expect(!service.Flush(false) && repo.SaveCalls == 0, "499.999 ms elapsed does not flush");
        clock.Now = 1500.0;
        Expect(service.Flush(false) && repo.SaveCalls == 1, "Exact 500 ms flushes");
        Expect(!service.Flush(false) && !service.Flush(true) && repo.SaveCalls == 1,
            "Clean Flush(false) and Flush(true) do not write");

        clock.Now = 10000.0;
        RenderSettings r2 = r1;
        r2.Exposure = 4.5F;
        service.UpdateRenderSettings(r2);
        clock.Now = 10300.0;
        RenderSettings r3 = r1;
        r3.Exposure = 5.0F;
        service.UpdateRenderSettings(r3);

        clock.Now = 10799.999;
        Expect(!service.Flush(false) && repo.SaveCalls == 1, "Trailing debounce anchored to latest edit (before 500 ms)");
        clock.Now = 10800.0;
        Expect(service.Flush(false) && repo.SaveCalls == 2, "Trailing debounce writes at latestEdit + 500 ms");
        Expect(repo.SavedSnapshots.back().Render == r3 && repo.SavedSnapshots.size() == 2,
            "Intermediate edits coalesced into one latest-snapshot write");

        clock.Now = 20000.0;
        service.UpdateRenderSettings(r1);
        clock.Now = 100.0;
        Expect(!service.Flush(false) && repo.SaveCalls == 2, "Backwards clock jump suppresses non-forced flush");
        clock.Now = 20499.0;
        Expect(!service.Flush(false) && repo.SaveCalls == 2, "Clock still before anchor + 500 ms");
        clock.Now = 20500.0;
        Expect(service.Flush(false) && repo.SaveCalls == 3, "Recovered clock at anchor + 500 ms flushes");
    }

    void CaseForcedAndShutdownFlushRealPersistence()
    {
        RealRepoHarness real("shutdown_flush");
        FakeClock clock;
        SettingsService service(real.Repository, clock);
        Expect(!service.Load(real.Path), "Start from missing settings file");

        RenderSettings r = MakeNonDefaultRender();
        clock.Now = 12345.0;
        service.UpdateRenderSettings(r);
        Expect(!service.Flush(false), "Unforced flush at 0 ms does not write");
        Expect(service.Flush(true), "Forced flush writes immediately regardless of elapsed time");
        Expect(!service.Flush(true), "Second forced flush with clean state does not write");

        UiState ui = MakeNonDefaultUi();
        ui.CurrentPage = "page.rendering";
        service.UpdateUiState(ui);
        service.SetDetailedGpuDiagnostics(true);
        Expect(service.Flush(true), "Shutdown-style forced flush writes latest unflushed edits");

        SettingsService afterRestart(real.Repository, clock);
        Expect(afterRestart.Load(real.Path), "Restart Load after shutdown flush succeeds");
        Expect(afterRestart.GetSnapshot().Render == r, "Restart snapshot has forced-flushed RenderSettings");
        Expect(afterRestart.GetSnapshot().Ui == ui, "Restart snapshot has forced-flushed UiState");
        Expect(afterRestart.GetSnapshot().DetailedGpuDiagnostics, "Restart snapshot has diagnostics flag");
    }

    void CaseFailedSaveRetentionAndImmediateRetry()
    {
        FakeClock clock;
        FakeSettingsRepository repo;
        SettingsService service(repo, clock);

        clock.Now = 1000.0;
        RenderSettings edited = MakeNonDefaultRender();
        service.UpdateRenderSettings(edited);
        service.UpdateUiState(MakeNonDefaultUi());
        const SettingsSnapshot expected = service.GetSnapshot();

        repo.SaveFails = true;
        clock.Now = 1500.0;
        Expect(!service.Flush(false), "Failed non-forced Flush returns false");
        Expect(service.GetSnapshot() == expected, "Failed save retains full valid in-memory snapshot");
        Expect(service.LastWarning().has_value() && service.LastWarning()->Code == ErrorCode::WriteFailed,
            "Failed save records repository warning");
        Expect(repo.SavedSnapshots.size() == 1, "One save attempt recorded");

        Expect(!service.Flush(true), "Forced Flush also fails while repository failing");
        Expect(service.GetSnapshot() == expected, "Repeated failed saves keep in-memory snapshot");

        repo.SaveFails = false;
        clock.Now = 1500.0;
        Expect(service.Flush(false), "Next non-forced Flush retries immediately without new 500 ms delay");
        Expect(service.GetSnapshot() == expected && !service.LastWarning().has_value(),
            "Successful retry clears warning and keeps snapshot");
        const std::size_t savesAfterSuccess = repo.SaveCalls;
        Expect(!service.Flush(false) && repo.SaveCalls == savesAfterSuccess,
            "Dirty flag cleared after successful save");

        clock.Now = 2000.0;
        service.UpdateRenderSettings(edited);
        clock.Now = 3000.0;
        repo.SaveThrows = true;
        Expect(!service.Flush(true), "Throwing Save is contained and returns false");
        Expect(service.GetSnapshot().Render == edited, "Throwing Save retains in-memory snapshot");
        Expect(service.LastWarning().has_value(), "Throwing Save sets warning");
        repo.SaveThrows = false;
        Expect(service.Flush(true), "Recovery after Save exception flushes cleanly");
    }

    void CaseResetDirtyWarningInteractionAndReloadLastValid()
    {
        FakeClock clock;
        FakeSettingsRepository repo;
        SettingsSnapshot initial = MakeFullNonDefaultSnapshot();
        repo.LoadedSnapshot = initial;
        SettingsService service(repo, clock);
        Expect(service.Load(L"C:\\a.json"), "Initial load succeeds");

        RenderSettings bad = initial.Render;
        bad.Exposure = 99.0F;
        Expect(!service.UpdateRenderSettings(bad) && service.GetSnapshot() == initial,
            "Invalid edit right after Load leaves loaded snapshot intact");

        repo.LoadFails = true;
        repo.LoadError = MakeTestError(ErrorCode::PermissionDenied, "access denied");
        Expect(!service.Load(L"C:\\b.json"), "Reload failure returns false");
        Expect(service.GetSnapshot() == SettingsSnapshot{}, "Reload failure replaces state with defaults per D5");
        Expect(service.LastWarning().has_value() && service.LastWarning()->Code == ErrorCode::PermissionDenied,
            "Reload failure warning carries repository error");
        Expect(service.Flush(true) == false && repo.SaveCalls == 0, "Dirty reset on Load failure prevents overwrite");

        repo.LoadFails = false;
        Expect(service.Load(L"C:\\a.json"), "Subsequent valid Load succeeds");
        Expect(!service.LastWarning().has_value(), "New Load clears prior warning");
        Expect(service.GetSnapshot() == initial, "Valid Load restores loaded snapshot");
    }

    void CaseExceptionContainmentLoad()
    {
        FakeClock clock;
        FakeSettingsRepository repo;
        repo.LoadThrows = true;
        SettingsService service(repo, clock);

        bool loadThrew = false;
        bool loadResult = true;
        try
        {
            loadResult = service.Load(L"C:\\throw\\settings.json");
        }
        catch (...)
        {
            loadThrew = true;
        }
        Expect(!loadThrew && !loadResult, "Load repository exception never crosses service boundary");
        Expect(service.GetSnapshot() == SettingsSnapshot{}, "Exceptional Load leaves defaults");
        Expect(service.LastWarning().has_value() && service.LastWarning()->Code == ErrorCode::Unknown,
            "Exceptional Load records Unknown warning");
        Expect(!service.Flush(true), "Exceptional Load leaves dirty=false");

        repo.LoadThrows = false;
        repo.LoadedSnapshot = MakeFullNonDefaultSnapshot();
        Expect(service.Load(L"C:\\ok.json"), "Load recovers and returns true after repository exception");
        Expect(!service.LastWarning().has_value(), "Recovered Load clears exception warning");
        Expect(service.GetSnapshot() == repo.LoadedSnapshot, "Recovered Load applies repository snapshot");
    }

    void CaseLoadReturnSemanticsAndClockFailures()
    {
        FakeClock clock;
        FakeSettingsRepository repo;
        repo.LoadedSnapshot = MakeFullNonDefaultSnapshot();
        SettingsService service(repo, clock);
        Expect(service.Load(L"C:\\ok.json"), "Valid fake Load returns true and clears dirty");

        clock.ThrowOnRead = true;
        RenderSettings r = MakeNonDefaultRender();
        Expect(service.UpdateRenderSettings(r), "Valid render edit succeeds even when clock throws");
        Expect(service.GetSnapshot().Render == r, "Edit applied despite clock exception");
        Expect(service.LastWarning().has_value(), "Clock exception during edit recorded as warning");
        Expect(!service.Flush(false), "Flush(false) returns false when clock throws");

        const std::size_t beforeForced = repo.SaveCalls;
        Expect(service.Flush(true), "Forced Flush succeeds without reading throwing clock");
        Expect(repo.SaveCalls == beforeForced + 1, "Forced Flush wrote once without clock dependency");
        Expect(!service.LastWarning().has_value(), "Successful forced Flush clears clock warning");

        clock.ThrowOnRead = false;
        service.SetDetailedGpuDiagnostics(true);
        clock.ThrowOnRead = true;
        const std::size_t beforeFailedForced = repo.SaveCalls;
        repo.SaveThrows = true;
        Expect(!service.Flush(true), "Forced Flush with throwing repo returns false without clock read");
        Expect(repo.SaveCalls == beforeFailedForced + 1, "Throwing Save attempted exactly once");
        Expect(service.GetSnapshot().DetailedGpuDiagnostics, "In-memory flag retained after exceptional save");
    }

    void CaseZeroSteadyStateAllocation()
    {
        FakeClock clock;
        FakeSettingsRepository repo;
        repo.LoadedSnapshot = MakeFullNonDefaultSnapshot();
        SettingsService service(repo, clock);
        service.Load(L"C:\\steady\\settings.json");

        RenderSettings valid = MakeNonDefaultRender();
        service.UpdateRenderSettings(valid);
        clock.Now = 100.0;
        service.UpdateRenderSettings(valid);

        g_newCalls = 0;
        g_countNew = true;
        for (int i = 0; i < 10000; ++i)
        {
            clock.Now = 100.0 + static_cast<double>(i % 50);
            const SettingsSnapshot& snap = service.GetSnapshot();
            const auto& warn = service.LastWarning();
            const bool wrote = service.Flush(false);
            if (snap.Render.Exposure < -1000.0F || warn.has_value() || wrote)
            {
                g_newCalls += 1000000;
            }
        }
        const std::size_t dirtyNonWritingAllocs = g_newCalls;

        g_countNew = false;
        clock.ThrowOnRead = false;
        clock.Now = 100000.0;
        const bool cleanFlushWritten = service.Flush(false);

        g_newCalls = 0;
        g_countNew = true;
        for (int i = 0; i < 10000; ++i)
        {
            const SettingsSnapshot& snap = service.GetSnapshot();
            const auto& warn = service.LastWarning();
            const bool wrote = service.Flush(true);
            if (snap.Render.Exposure < -1000.0F || warn.has_value() || wrote)
            {
                g_newCalls += 1000000;
            }
        }
        const std::size_t cleanAllocs = g_newCalls;
        g_countNew = false;

        std::cout << "ALLOC_LOOP steady_nonwriting newCalls=" << dirtyNonWritingAllocs
            << " clean_getters_and_flush newCalls=" << cleanAllocs << '\n';
        Expect(dirtyNonWritingAllocs == 0, "Zero heap allocations for 10000 getters + non-writing Flush(false)");
        Expect(cleanFlushWritten, "Non-writing loop left dirty state flushed once before clean loop");
        Expect(cleanAllocs == 0, "Zero heap allocations for 10000 clean getters + Flush(true) no-ops");
    }


    GenerationRecipe MakeNonDefaultRecipe()
    {
        GenerationRecipe recipe;
        recipe.Settings.Seed = 54321;
        recipe.Settings.Count = 88000;
        recipe.Settings.HeroCount = 300;
        recipe.Settings.MinMagnitude = -0.25F;
        recipe.Settings.MaxMagnitude = 10.5F;
        recipe.Settings.ColorSaturation = 1.8F;
        recipe.Settings.BulgeNoiseStrength = 0.4F;
        return recipe;
    }

    void CaseUpdateRecipeValidationAndDebounce()
    {
        RealRepoHarness real("update_recipe");
        FakeClock clock;
        SettingsService service(real.Repository, clock);
        Expect(!service.Load(real.Path) && !service.GetLastWarning().has_value(), "Missing file returns defaults with no warning before UpdateRecipe");
        service.Flush(true);

        const GenerationRecipe good = MakeNonDefaultRecipe();
        clock.Now = 2000.0;
        Expect(service.UpdateRecipe(good), "Valid UpdateRecipe accepted");
        Expect(service.GetSnapshot().Recipe == good, "Recipe snapshot updated");
        Expect(!service.Flush(false), "UpdateRecipe respects 500 ms debounce (not flushed immediately)");
        clock.Now = 2499.0;
        Expect(!service.Flush(false), "UpdateRecipe still debounced at 499 ms");
        clock.Now = 2500.0;
        Expect(service.Flush(false), "UpdateRecipe flushed at exact 500 ms");
        Expect(service.GetSnapshot().Recipe == good, "Valid snapshot retained after flush");

        SettingsService reloaded(real.Repository, clock);
        Expect(reloaded.Load(real.Path) && reloaded.GetSnapshot().Recipe == good,
            "Persisted recipe round-trips from settings.json through Load");

        GenerationRecipe invalid = good;
        invalid.Settings.Count = 0;
        Expect(!service.UpdateRecipe(invalid), "Invalid count rejected by UpdateRecipe");
        invalid = good;
        invalid.Settings.HeroCount = invalid.Settings.Count;  // > Count/4
        Expect(!service.UpdateRecipe(invalid), "Cross-field invalid recipe rejected");
        invalid = good;
        invalid.SchemaVersion = 2;
        Expect(!service.UpdateRecipe(invalid), "SchemaVersion != 1 rejected");
        invalid = good;
        invalid.AlgorithmVersion = 2;
        Expect(!service.UpdateRecipe(invalid), "AlgorithmVersion != 1 rejected");
        invalid = good;
        invalid.Settings.AlgorithmVersion = 3;
        Expect(!service.UpdateRecipe(invalid), "Settings.AlgorithmVersion != 1 rejected");

        service.Flush(true);
        const std::size_t savesBeforeInvalid = 0;
        (void)savesBeforeInvalid;
        Expect(service.GetSnapshot().Recipe == good, "Last-valid recipe preserved after invalid updates");
        Expect(!service.Flush(true), "Invalid UpdateRecipe did not mark dirty state");

        const std::filesystem::path unrelatedPath = real.Root / "other-active.bin";
        service.UpdateActiveCatalogPath(unrelatedPath);
        service.Flush(true);
        Expect(service.UpdateRecipe(good), "Re-apply recipe after path update");
        Expect(service.GetSnapshot().ActiveCatalogPath == unrelatedPath,
            "UpdateRecipe preserves ActiveCatalogPath");
        Expect(service.GetSnapshot().Render == RenderSettings{}, "UpdateRecipe preserves RenderSettings");
    }

    void CaseUpdateActiveCatalogPathValidationAndPersistence()
    {
        RealRepoHarness real("update_active_path");
        FakeClock clock;
        SettingsService service(real.Repository, clock);
        Expect(!service.Load(real.Path) && !service.GetLastWarning().has_value(), "Missing file returns defaults with no warning before UpdateActiveCatalogPath");

        clock.Now = 100.0;
        const std::filesystem::path active = real.Root / "Catalogs" / "Sky.bin";
        Expect(service.UpdateActiveCatalogPath(active), "Valid ActiveCatalogPath accepted");
        Expect(service.GetSnapshot().ActiveCatalogPath == active, "ActiveCatalogPath snapshot updated");
        Expect(!service.Flush(false), "ActiveCatalogPath edit respects debounce");
        clock.Now = 600.0;
        Expect(service.Flush(false), "ActiveCatalogPath flushes after 500 ms");

        const std::wstring rawNul(L"C:/bad\0path/file.bin", sizeof(L"C:/bad\0path/file.bin") / sizeof(wchar_t) - 1);
        const std::filesystem::path nulPath(rawNul);
        Expect(!service.UpdateActiveCatalogPath(nulPath), "Embedded NUL path rejected");
        Expect(service.GetSnapshot().ActiveCatalogPath == active, "Last-valid ActiveCatalogPath preserved on NUL rejection");

        Expect(service.UpdateActiveCatalogPath(std::filesystem::path{}), "Empty path accepted to clear selection");
        Expect(service.GetSnapshot().ActiveCatalogPath.empty(), "ActiveCatalogPath cleared");
        service.Flush(true);

        SettingsService reloaded(real.Repository, clock);
        Expect(reloaded.Load(real.Path) && reloaded.GetSnapshot().ActiveCatalogPath.empty(),
            "Cleared ActiveCatalogPath round-trips");

        Expect(service.UpdateActiveCatalogPath(active) && service.Flush(true), "Set non-empty path again");
        Expect(reloaded.Load(real.Path) && reloaded.GetSnapshot().ActiveCatalogPath == active,
            "Non-empty ActiveCatalogPath round-trips from JSON");
        Expect(reloaded.GetSnapshot().Ui == SettingsSnapshot{}.Ui, "UiState unchanged by ActiveCatalogPath update");
    }

    void CasePartialSaveFailuresCleanAndPreserveTarget()
    {
        struct FailureSpec
        {
            const char* Name;
            ErrorCode ExpectedCode;
            AtomicFileOps Ops;
        };

        AtomicFileOps writeFail;
        writeFail.WriteFile = &FailWriteFileOp;
        AtomicFileOps flushFail;
        flushFail.FlushFileBuffers = &FailFlushOp;
        AtomicFileOps moveFail;
        moveFail.MoveFileExW = &FailMoveOp;

        const FailureSpec specs[] = {
            {"write_failure", ErrorCode::WriteFailed, writeFail},
            {"flush_failure", ErrorCode::FlushFailed, flushFail},
            {"replace_failure", ErrorCode::ReplaceFailed, moveFail},
        };

        for (const FailureSpec& spec : specs)
        {
            RealRepoHarness real(spec.Name);
            const SettingsSnapshot original = MakeFullNonDefaultSnapshot();
            Expect(real.Repository.Save(real.Path, original).HasValue(), "Seeded original settings file");
            const std::string originalBytes = ReadWholeFile(real.Path);

            AtomicFileWriter failingWriter(real.Roots, spec.Ops);
            JsonSettingsRepository failingRepo(real.FileSystem, failingWriter);
            FakeClock clock;
            SettingsService service(failingRepo, clock);
            Expect(service.Load(real.Path) && service.GetSnapshot() == original, "Loaded original before failure");

            RenderSettings edited = original.Render;
            edited.Exposure = 6.5F;
            clock.Now = 1000.0;
            service.UpdateRenderSettings(edited);
            clock.Now = 1500.0;

            Expect(!service.Flush(false), "Injected partial save failure makes Flush(false) return false");
            Expect(ReadWholeFile(real.Path) == originalBytes, "Original on-disk bytes unchanged after failed save");
            Expect(!HasTempFiles(real.Root), "No leftover .tmp files after failed atomic save");
            Expect(CountEntries(real.Root) == 1, "Only settings.json remains in directory after failure cleanup");
            Expect(service.GetSnapshot().Render == edited, "In-memory edited snapshot retained after partial failure");
            Expect(service.LastWarning().has_value() && service.LastWarning()->Code == spec.ExpectedCode,
                "Partial failure reports expected structured ErrorCode");

            Expect(!service.Flush(true), "Forced retry still fails under same injected fault");
            Expect(ReadWholeFile(real.Path) == originalBytes, "Original bytes still unchanged after second failed save");
        }

        RealRepoHarness recoveryCase("partial_recovery");
        Expect(recoveryCase.Repository.Save(recoveryCase.Path, MakeFullNonDefaultSnapshot()).HasValue(),
            "Seeded recovery file");

        AtomicFileOps failingOps;
        failingOps.WriteFile = &FailWriteFileOp;
        AtomicFileWriter badWriter(recoveryCase.Roots, failingOps);
        JsonSettingsRepository badRepo(recoveryCase.FileSystem, badWriter);
        FakeClock clock;
        SettingsService service(badRepo, clock);
        service.Load(recoveryCase.Path);
        RenderSettings edited = MakeNonDefaultRender();
        service.UpdateRenderSettings(edited);
        const SettingsSnapshot expected = service.GetSnapshot();
        Expect(!service.Flush(true), "Pre-recovery flush failed");

        JsonSettingsRepository goodRepo(recoveryCase.FileSystem, recoveryCase.Writer);
        SettingsService service2(goodRepo, clock);
        service2.Load(recoveryCase.Path);
        service2.UpdateRenderSettings(edited);
        Expect(service2.Flush(true), "Healthy repository flushes same snapshot cleanly");
        Expect(service2.GetSnapshot() == expected, "Recovered snapshot matches retained snapshot");
        Expect(!HasTempFiles(recoveryCase.Root), "No temp files remain after recovery write");
    }
}

int main()
{
    std::error_code ec;
    std::filesystem::remove_all(TestRoot(), ec);

    RunCase("missing_file_defaults_no_write", &CaseMissingFileReturnsDefaultsNoWrite);
    RunCase("invalid_and_future_schema_preservation", &CaseInvalidAndFutureSchemaPreservation);
    RunCase("every_field_roundtrip_and_18_keys", &CaseEveryFieldRoundtripAndFull18Keys);
    RunCase("legacy_custom_and_off_load_migrate_to_game", &CaseLegacyCustomAndOffLoadMigrateToGame);
    RunCase("render_validation_all_bloom_modes_rejection", &CaseRenderValidationAllBloomModesAndRejection);
    RunCase("ui_validation_and_diagnostics_flag", &CaseUiValidationAndDiagnosticsFlag);
    RunCase("reset_defaults_scope_and_dirty", &CaseResetDefaultsScopeAndDirty);
    RunCase("exact_500ms_trailing_and_backwards_clock", &CaseExact500MsDebounceTrailingAndBackwards);
    RunCase("forced_and_shutdown_flush", &CaseForcedAndShutdownFlushRealPersistence);
    RunCase("failed_save_retention_and_immediate_retry", &CaseFailedSaveRetentionAndImmediateRetry);
    RunCase("load_warning_and_dirty_transitions", &CaseResetDirtyWarningInteractionAndReloadLastValid);
    RunCase("load_exception_containment", &CaseExceptionContainmentLoad);
    RunCase("clock_and_exception_containment", &CaseLoadReturnSemanticsAndClockFailures);
    RunCase("zero_steady_state_allocation", &CaseZeroSteadyStateAllocation);
    RunCase("partial_save_failure_cleanup_and_original_bytes", &CasePartialSaveFailuresCleanAndPreserveTarget);
    RunCase("update_recipe_validation_and_debounce", &CaseUpdateRecipeValidationAndDebounce);
    RunCase("update_active_catalog_path_validation_and_persistence", &CaseUpdateActiveCatalogPathValidationAndPersistence);

    std::error_code removeEc;
    std::filesystem::remove_all(TestRoot(), removeEc);

    std::cout << "SUMMARY: cases " << g_casesPassed << "/" << g_casesRun
        << " checks " << (g_checks - g_failures) << "/" << g_checks
        << " failures " << g_failures << '\n';
    return g_failures == 0 ? 0 : 1;
}
