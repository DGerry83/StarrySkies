#include "Application/Persistence/IAtomicFileWriter.h"
#include "Application/Persistence/IFileSystem.h"
#include "Application/Persistence/Result.h"
#include "Application/Settings/ISettingsRepository.h"
#include "Core/Generation/GenerationRecipe.h"
#include "Core/Rendering/RenderSettings.h"
#include "Infrastructure/Persistence/AtomicFileWriter.h"
#include "Infrastructure/Persistence/JsonSettingsRepository.h"
#include "Infrastructure/Persistence/WindowsFileSystem.h"

#include <nlohmann/json.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
    using nlohmann::json;
    using namespace StarrySkies;

    static_assert(std::is_base_of_v<ISettingsRepository, JsonSettingsRepository>);

    int g_checks = 0;
    int g_failures = 0;
    int g_casesRun = 0;
    int g_casesPassed = 0;

    void Expect(bool condition, std::string_view detail)
    {
        ++g_checks;
        if (!condition)
        {
            ++g_failures;
            std::cout << "FAIL_DETAIL: " << detail << '\n';
        }
    }

    void RunCase(const char* name, const std::function<void()>& fn)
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

    struct TempTree
    {
        std::filesystem::path Path;

        TempTree()
        {
            static unsigned long long sequence = 0;
            const auto id = static_cast<unsigned long long>(::GetCurrentProcessId()) * 100000ULL
                + (++sequence % 100000ULL);
            Path = std::filesystem::temp_directory_path() / ("StarrySkiesC10_" + std::to_string(id));
            std::filesystem::create_directories(Path);
        }

        ~TempTree()
        {
            std::error_code ec;
            std::filesystem::remove_all(Path, ec);
        }

        TempTree(const TempTree&) = delete;
        TempTree& operator=(const TempTree&) = delete;
    };

    std::string ReadRaw(const std::filesystem::path& path)
    {
        std::ifstream stream(path, std::ios::binary);
        if (!stream)
        {
            return {};
        }
        return std::string(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
    }

    bool WriteRaw(const std::filesystem::path& path, const std::string& content)
    {
        std::ofstream stream(path, std::ios::binary | std::ios::trunc);
        if (!stream)
        {
            return false;
        }
        stream.write(content.data(), static_cast<std::streamsize>(content.size()));
        stream.flush();
        const bool ok = stream.good();
        stream.close();
        return ok;
    }

    std::size_t CountEntries(const std::filesystem::path& dir)
    {
        std::size_t count = 0;
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(dir, ec))
        {
            (void)entry;
            ++count;
        }
        return count;
    }

    std::size_t CountTempFiles(const std::filesystem::path& dir)
    {
        std::size_t count = 0;
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(dir, ec))
        {
            const std::wstring name = entry.path().filename().wstring();
            if (name.rfind(L".", 0) == 0 && name.size() >= 4
                && name.compare(name.size() - 4, 4, L".tmp") == 0)
            {
                ++count;
            }
        }
        return count;
    }

    std::filesystem::path BackupPathOf(const std::filesystem::path& path)
    {
        return std::filesystem::path(path.wstring() + L".bak");
    }

    struct Fixture
    {
        TempTree Tree;
        std::filesystem::path SettingsDir;
        std::filesystem::path BuiltInDir;
        std::vector<ApprovedRoot> Roots;
        WindowsFileSystem FileSystem;
        AtomicFileWriter Writer;
        JsonSettingsRepository Repository;

        Fixture()
            : SettingsDir(Tree.Path / "Settings")
            , BuiltInDir(Tree.Path / "BuiltIn")
            , Roots{
                  {SettingsDir, FileRootKind::Settings, false},
                  {BuiltInDir, FileRootKind::BuiltIn, true},
              }
            , FileSystem(Roots)
            , Writer(Roots)
            , Repository(FileSystem, Writer)
        {
            std::filesystem::create_directories(SettingsDir);
            std::filesystem::create_directories(BuiltInDir);
        }

        std::filesystem::path File(const std::string& name = "settings.json") const
        {
            return SettingsDir / std::filesystem::path(std::string(name.begin(), name.end()));
        }

        json ValidDocument()
        {
            const auto path = File("baseline_seed.json");
            const auto saved = Repository.Save(path, SettingsSnapshot{});
            Expect(saved.HasValue(), "Fixture baseline Save succeeds");
            const auto parsed = json::parse(ReadRaw(path));
            std::filesystem::remove(path);
            return parsed;
        }
    };

    struct FaultState
    {
        bool FailCreateNew = false;
        bool FailWrite = false;
        bool FailFlush = false;
        bool FailClose = false;
        bool FailMove = false;
        void Reset() { *this = FaultState{}; }
    };

    FaultState g_faults;

    HANDLE WINAPI FakeCreateFileW(
        LPCWSTR name,
        DWORD access,
        DWORD share,
        LPSECURITY_ATTRIBUTES security,
        DWORD disposition,
        DWORD flags,
        HANDLE templateFile)
    {
        if (g_faults.FailCreateNew && disposition == CREATE_NEW)
        {
            ::SetLastError(ERROR_ACCESS_DENIED);
            return INVALID_HANDLE_VALUE;
        }
        return ::CreateFileW(name, access, share, security, disposition, flags, templateFile);
    }

    BOOL WINAPI FakeWriteFile(
        HANDLE file,
        LPCVOID buffer,
        DWORD toWrite,
        LPDWORD written,
        LPOVERLAPPED overlapped)
    {
        if (g_faults.FailWrite)
        {
            ::SetLastError(ERROR_DISK_FULL);
            return FALSE;
        }
        return ::WriteFile(file, buffer, toWrite, written, overlapped);
    }

    BOOL WINAPI FakeFlushFileBuffers(HANDLE file)
    {
        if (g_faults.FailFlush)
        {
            ::SetLastError(ERROR_DISK_FULL);
            return FALSE;
        }
        return ::FlushFileBuffers(file);
    }

    BOOL WINAPI FakeCloseHandle(HANDLE file)
    {
        if (g_faults.FailClose)
        {
            ::CloseHandle(file);
            ::SetLastError(ERROR_INVALID_HANDLE);
            return FALSE;
        }
        return ::CloseHandle(file);
    }

    BOOL WINAPI FakeMoveFileExW(LPCWSTR from, LPCWSTR to, DWORD flags)
    {
        if (g_faults.FailMove)
        {
            ::SetLastError(ERROR_ACCESS_DENIED);
            return FALSE;
        }
        return ::MoveFileExW(from, to, flags);
    }

    BOOL WINAPI FakeDeleteFileW(LPCWSTR path)
    {
        return ::DeleteFileW(path);
    }

    AtomicFileOps FaultyOps()
    {
        AtomicFileOps ops;
        ops.CreateFileW = &FakeCreateFileW;
        ops.WriteFile = &FakeWriteFile;
        ops.FlushFileBuffers = &FakeFlushFileBuffers;
        ops.CloseHandle = &FakeCloseHandle;
        ops.MoveFileExW = &FakeMoveFileExW;
        ops.DeleteFileW = &FakeDeleteFileW;
        return ops;
    }

    bool ExpectInvalidField(
        const ISettingsRepository& repo,
        const std::filesystem::path& path,
        const std::string& expectedField)
    {
        const std::string before = ReadRaw(path);
        const auto result = repo.Load(path);
        const bool ok = result.HasError()
            && result.Error().Code == ErrorCode::InvalidArgument
            && result.Error().Path.has_value()
            && *result.Error().Path == path
            && result.Error().Field.has_value()
            && *result.Error().Field == expectedField
            && ReadRaw(path) == before
            && !std::filesystem::exists(BackupPathOf(path))
            && CountTempFiles(path.parent_path()) == 0;
        if (!ok)
        {
            std::cout << "DETAIL expectedField=" << expectedField
                      << " actualField="
                      << (result.HasError() && result.Error().Field.has_value() ? *result.Error().Field : std::string("<none>"))
                      << " code=" << (result.HasError() ? static_cast<int>(result.Error().Code) : -1) << '\n';
        }
        Expect(ok, std::string("Invalid input rejected with expected Field and unchanged source: ") + expectedField);
        return ok;
    }

    SettingsSnapshot MakeFullSnapshot()
    {
        SettingsSnapshot snapshot{};
        snapshot.Render.Exposure = -1.25F;
        snapshot.Render.SizeMode = StarSizeMode::Angular;
        snapshot.Render.AngularSigma = 1.75F;
        snapshot.Render.LegacyPixelSigma = 2.5F;
        snapshot.Render.BloomMode = BloomMode::Custom;
        snapshot.Render.BloomPipeline = CustomBloomPipeline::Classic;
        snapshot.Render.BloomThreshold = 0.05F;
        snapshot.Render.BloomIntensity = 1.25F;
        snapshot.Render.Extinction = 1.2F;
        snapshot.Render.Dimming = 0.75F;

        snapshot.ActiveCatalogPath = std::filesystem::path(std::u8string(u8"catalogs/\u00e4rren.bin"));
        snapshot.Ui.Scale = 200;
        snapshot.Ui.PreviewVisible = true;
        snapshot.Ui.PreviewPanelWidth = 512;
        snapshot.Ui.CurrentPage = "page.generator";
        snapshot.Ui.SelectedCatalog = std::filesystem::path(std::u8string(u8"sel/\u6a19\u672c.bin"));
        snapshot.DetailedGpuDiagnostics = true;
        snapshot.DiagnosticLogging = true;

        snapshot.Recipe.SchemaVersion = 1;
        snapshot.Recipe.AlgorithmVersion = 1;
        GenerationSettings& g = snapshot.Recipe.Settings;
        g.AlgorithmVersion = 1;
        g.Seed = 777;
        g.Count = 100000;
        g.HeroCount = 500;
        g.MinMagnitude = 0.5F;
        g.MaxMagnitude = 9.5F;
        g.MainSequenceStrength = 0.6F;
        g.RedGiantFrequency = 0.1F;
        g.ColorSaturation = 2.0F;
        g.MagnitudeBias = 0.3F;
        g.PopulationBias = 0.5F;
        g.Clustering = 0.8F;
        g.DiscFlatness = 0.7F;
        g.DiscFalloff = 4.5F;
        g.BandBoost = 2.0F;
        g.BandSharpness = 15.0F;
        g.BulgeIntensity = 7.5F;
        g.BulgeWidth = 0.6F;
        g.BulgeHeight = 0.4F;
        g.BulgeSoftness = 0.2F;
        g.BulgeNoiseScale = 30.0F;
        g.BulgeNoiseStrength = 0.1F;
        return snapshot;
    }

    void TestDefaultAndOmittedFields()
    {
        Fixture f;
        const ISettingsRepository& repo = f.Repository;
        const auto minimalPath = f.File();
        Expect(WriteRaw(minimalPath, "{\n  \"schemaVersion\": 1\n}\n"), "Write minimal v1 settings");

        const auto loaded = repo.Load(minimalPath);
        Expect(loaded.HasValue(), "Minimal schemaVersion-only file loads");
        if (loaded.HasValue())
        {
            const SettingsSnapshot defaults{};
            Expect(loaded.Value() == defaults, "Minimal load equals SettingsSnapshot defaults");
            Expect(loaded.Value().Ui.Scale == 100, "Default Ui.Scale 100");
            Expect(!loaded.Value().Ui.PreviewVisible, "Default Ui.PreviewVisible false");
            Expect(loaded.Value().Ui.PreviewPanelWidth == 420, "Default Ui.PreviewPanelWidth 420");
            Expect(loaded.Value().Ui.CurrentPage == "page.rendering", "Default Ui.CurrentPage page.rendering");
            Expect(!loaded.Value().Ui.SelectedCatalog.has_value(), "Default Ui.SelectedCatalog nullopt");
            Expect(loaded.Value().ActiveCatalogPath.empty(), "Default ActiveCatalogPath empty");
            Expect(!loaded.Value().DetailedGpuDiagnostics, "Default DetailedGpuDiagnostics false");
            Expect(!loaded.Value().DiagnosticLogging, "Default DiagnosticLogging false");
        }

        const json full = f.ValidDocument();
        std::size_t omittedTested = 0;
        for (auto it = full.begin(); it != full.end(); ++it)
        {
            if (it.key() == "schemaVersion")
            {
                continue;
            }
            json partial = full;
            partial.erase(it.key());
            const auto p = f.File("partial.json");
            WriteRaw(p, partial.dump(2) + "\n");
            const auto result = repo.Load(p);
            Expect(result.HasValue() && result.Value() == SettingsSnapshot{},
                "Omitted non-schema key defaults: " + it.key());
            ++omittedTested;
        }
        Expect(omittedTested == 19, "All 19 non-schema root keys tested for defaults");

        const auto badVersion = f.File("version_in_minimal.json");
        WriteRaw(badVersion, "{\"schemaVersion\":1,\"generator.recipe\":{\"schemaVersion\":1,\"algorithmVersion\":1}}");
        Expect(repo.Load(badVersion).HasError(), "Incomplete explicit generator.recipe is not defaulted");
    }

    void TestFullRoundTripAndEveryField()
    {
        Fixture f;
        ISettingsRepository& repo = f.Repository;
        const auto path = f.File();
        const SettingsSnapshot original = MakeFullSnapshot();

        const auto saved = repo.Save(path, original);
        Expect(saved.HasValue(), "Full snapshot Save succeeds");
        if (saved.HasValue())
        {
            Expect(saved.Value().BytesWritten == std::filesystem::file_size(path), "SaveReceipt BytesWritten matches file size");
            Expect(!saved.Value().Overwritten, "First Save Overwritten flag false");
        }
        const std::string firstBytes = ReadRaw(path);
        const json onDisk = json::parse(firstBytes);
        Expect(onDisk.is_object() && onDisk.size() == 20, "Saved JSON has exactly 20 root keys");
        Expect(onDisk.at("generator.recipe").size() == 3, "generator.recipe has 3 root keys");
        Expect(onDisk.at("generator.recipe").at("settings").size() == 22, "generator.recipe.settings has 22 keys");
        Expect(onDisk.at("render.sizeMode") == "Angular", "sizeMode serialized as Angular string");
        Expect(onDisk.at("render.bloomMode") == "Custom", "bloomMode serialized as Custom string");
        Expect(onDisk.at("render.customBloomPipeline") == "Classic", "customBloomPipeline serialized as Classic string");

        const auto loaded = repo.Load(path);
        Expect(loaded.HasValue() && loaded.Value() == original, "Full snapshot round-trip equals every persisted field");

        const auto savedAgain = repo.Save(path, original);
        Expect(savedAgain.HasValue() && savedAgain.Value().Overwritten, "Second Save reports Overwritten=true");
        Expect(ReadRaw(path) == firstBytes, "Repeat Save produces byte-identical JSON");

        SettingsSnapshot softHdr = original;
        softHdr.Render.SizeMode = StarSizeMode::Legacy;
        softHdr.Render.BloomMode = BloomMode::Off;
        softHdr.Render.BloomPipeline = CustomBloomPipeline::SoftHdr;
        softHdr.Render.Quality = BloomQuality::SmoothHalf;
        softHdr.Ui.SelectedCatalog = std::nullopt;
        softHdr.Ui.CurrentPage = "page.diagnostics";
        Expect(repo.Save(path, softHdr).HasValue(), "Save alternate enum/nullopt variant");
        const auto loadedAlt = repo.Load(path);
        Expect(loadedAlt.HasValue() && loadedAlt.Value().Render.Quality == BloomQuality::SmoothQuarter,
            "Legacy SmoothHalf migrates to SmoothQuarter on load");
        const json diskAlt = json::parse(ReadRaw(path));
        Expect(diskAlt.at("render.customBloomPipeline") == "SoftHdr", "SoftHdr string encoding used");
        Expect(diskAlt.at("render.bloomQuality") == "SmoothHalf", "SmoothHalf bloom quality string encoding used");
        Expect(diskAlt.at("ui.selectedCatalog") == "", "nullopt SelectedCatalog serialized as empty string");

        softHdr.Render.BloomMode = BloomMode::Game;
        softHdr.Ui.CurrentPage = "page.catalogs";
        Expect(repo.Save(path, softHdr).HasValue(), "Save Game bloom variant");
        Expect(repo.Load(path).Value().Render.BloomMode == BloomMode::Game, "Game bloom enum round-trips");
        Expect(repo.Load(path).Value().Ui.CurrentPage == "page.catalogs", "page.catalogs round-trips");
        Expect(repo.Load(path).Value().Ui.CurrentPage != original.Ui.CurrentPage, "Distinct page values persist distinctly");
    }

    void TestRenderBoundariesAndIntegerLiterals()
    {
        Fixture f;
        const auto path = f.File();

        SettingsSnapshot minSnap = SettingsSnapshot{};
        minSnap.Render.Exposure = -2.0F;
        minSnap.Render.AngularSigma = 1.0F;
        minSnap.Render.LegacyPixelSigma = 0.5F;
        minSnap.Render.BloomThreshold = 0.0F;
        minSnap.Render.BloomIntensity = 0.0F;
        minSnap.Render.Extinction = 0.0F;
        minSnap.Render.Dimming = 0.0F;
        Expect(f.Repository.Save(path, minSnap).HasValue(), "Lower-bound render values save");
        Expect(f.Repository.Load(path).HasValue() && f.Repository.Load(path).Value() == minSnap, "Lower-bound render values load");

        SettingsSnapshot maxSnap = SettingsSnapshot{};
        maxSnap.Render.Exposure = 8.0F;
        maxSnap.Render.AngularSigma = 2.0F;
        maxSnap.Render.LegacyPixelSigma = 4.0F;
        maxSnap.Render.BloomThreshold = 0.1F;
        maxSnap.Render.BloomIntensity = 2.0F;
        maxSnap.Render.Extinction = 2.0F;
        maxSnap.Render.Dimming = 2.0F;
        maxSnap.Ui.Scale = 125;
        maxSnap.Ui.PreviewPanelWidth = 320;
        Expect(f.Repository.Save(path, maxSnap).HasValue(), "Upper-bound render values save");
        Expect(f.Repository.Load(path).HasValue() && f.Repository.Load(path).Value() == maxSnap, "Upper-bound render values load");

        maxSnap.Ui.Scale = 150;
        maxSnap.Ui.PreviewPanelWidth = 520;
        Expect(f.Repository.Save(path, maxSnap).HasValue(), "Scale 150 and width 520 save");
        Expect(f.Repository.Load(path).Value() == maxSnap, "Scale 150 and width 520 load");
        maxSnap.Ui.Scale = 175;
        json j = f.ValidDocument();
        j["ui.scale"] = 150;
        j["render.exposure"] = 4;
        j.erase("generator.recipe");
        WriteRaw(path, j.dump(2));
        const auto intFloat = f.Repository.Load(path);
        Expect(intFloat.HasValue() && intFloat.Value().Render.Exposure == 4.0F && intFloat.Value().Ui.Scale == 150,
            "Integer JSON literal accepted for float field");

        json recipeIntFloat = f.ValidDocument();
        recipeIntFloat["generator.recipe"]["settings"]["generation.minMagnitude"] = 0;
        WriteRaw(path, recipeIntFloat.dump(2));
        const auto loadedR = f.Repository.Load(path);
        Expect(loadedR.HasValue() && loadedR.Value().Recipe.Settings.MinMagnitude == 0.0F,
            "Integer JSON literal accepted for recipe float field");
    }

    void ExpectDocInvalid(Fixture& f, const json& doc, const std::string& expectedField, const std::string& label)
    {
        const auto path = f.File("invalid_case.json");
        const std::string bytes = doc.dump(2) + "\n";
        WriteRaw(path, bytes);
        ExpectInvalidField(f.Repository, path, expectedField);
        Expect(CountTempFiles(f.SettingsDir) == 0, "No temp files left during invalid Load: " + label);
    }

    void TestSchemaVersionAndUnknownKeys()
    {
        Fixture f;
        const auto path = f.File("versions.json");

        const std::array<std::string, 10> badVersions = {
            "{\"render.exposure\":3.0}",
            "{\"schemaVersion\":0}",
            "{\"schemaVersion\":-1}",
            "{\"schemaVersion\":2}",
            "{\"schemaVersion\":18446744073709551615}",
            "{\"schemaVersion\":1.0}",
            "{\"schemaVersion\":\"1\"}",
            "{\"schemaVersion\":true}",
            "{\"schemaVersion\":null}",
            "{\n  \"render.exposure\": 3.0,\n  \"broken\": [\n}\n",
        };
        for (const auto& content : badVersions)
        {
            WriteRaw(path, content);
            const std::string before = ReadRaw(path);
            const auto loaded = f.Repository.Load(path);
            Expect(loaded.HasError() && loaded.Error().Code == ErrorCode::InvalidArgument,
                "schemaVersion/non-json rejection code InvalidArgument for: " + content);
            Expect(loaded.HasError() && loaded.Error().Field.has_value() && *loaded.Error().Field == "schemaVersion",
                "Field == schemaVersion for: " + content);
            Expect(loaded.HasError() && loaded.Error().Path.has_value() && *loaded.Error().Path == path,
                "Path preserved on schemaVersion failure");
            Expect(ReadRaw(path) == before, "Source bytes unchanged after schemaVersion failure");
            Expect(!std::filesystem::exists(BackupPathOf(path)), "Load never creates .bak on failure");
        }

        WriteRaw(path, badVersions.back());
        const auto parseFailure = f.Repository.Load(path);
        Expect(parseFailure.HasError() && parseFailure.Error().SourceLine.has_value()
            && *parseFailure.Error().SourceLine == 4,
            "Malformed JSON parse error reports SourceLine 4");

        for (const std::string nonObject : {std::string(""), std::string("   \n"), std::string("[]"), std::string("42"), std::string("\"text\""), std::string("null")})
        {
            WriteRaw(path, nonObject);
            const std::string before = ReadRaw(path);
            const auto loaded = f.Repository.Load(path);
            Expect(loaded.HasError() && loaded.Error().Code == ErrorCode::InvalidArgument, "Non-object/malformed root rejected");
            Expect(ReadRaw(path) == before, "Non-object source unchanged");
        }

        for (const std::string unknownKey : {std::string("render.extra"), std::string("future.setting"), std::string("ui.bogus"), std::string("generator.extra")})
        {
            json doc = f.ValidDocument();
            doc[unknownKey] = 123;
            ExpectDocInvalid(f, doc, unknownKey, "unknown root key");

            json futureWithExtra;
            futureWithExtra["schemaVersion"] = 2;
            futureWithExtra[unknownKey] = true;
            ExpectDocInvalid(f, futureWithExtra, "schemaVersion", "future version with unknown key");
        }

        const auto commentsPath = f.File("comments.json");
        WriteRaw(commentsPath, "// settings comment\n{\n  // inner comment\n  \"schemaVersion\": 1, \"ui.scale\": 125\n}\n");
        const auto commentsLoaded = f.Repository.Load(commentsPath);
        Expect(commentsLoaded.HasValue() && commentsLoaded.Value().Ui.Scale == 125, "JSON comments ignored per parse convention");
    }

    void TestRenderInvalidInputs()
    {
        Fixture f;
        json base = f.ValidDocument();

        const std::array<std::pair<const char*, std::pair<float, float>>, 7> ranges = {{
            {"render.exposure", {-2.0F, 8.0F}},
            {"render.angularSigma", {1.0F, 2.0F}},
            {"render.legacyPixelSigma", {0.5F, 4.0F}},
            {"render.bloomThreshold", {0.0F, 0.1F}},
            {"render.bloomIntensity", {0.0F, 2.0F}},
            {"render.extinction", {0.0F, 2.0F}},
            {"render.dimming", {0.0F, 2.0F}},
        }};
        for (const auto& r : ranges)
        {
            const std::string key = r.first;
            for (const json badVal : {
                     json(r.second.first - 0.05), json(r.second.second + 0.05),
                     json("not-a-number"), json(true), json(false), json(nullptr), json(std::vector<int>{1}),
                     json(1e300), json(1e308)})
            {
                json doc = base;
                doc[key] = badVal;
                ExpectDocInvalid(f, doc, key, "render type/range");
            }
            const auto p = f.File("overflow.json");
            const std::string hugeRaw = std::string("{\"schemaVersion\":1,\"") + key + "\":1e400}";
            WriteRaw(p, hugeRaw);
            Expect(f.Repository.Load(p).HasError() && f.Repository.Load(p).Error().Code == ErrorCode::InvalidArgument,
                "JSON number overflow 1e400 rejected as InvalidArgument");
        }

        for (const json badEnum : {json("angular"), json("bogus"), json(""), json(1), json(0), json(true), json(nullptr)})
        {
            for (const char* key : {"render.sizeMode", "render.bloomMode", "render.customBloomPipeline", "render.bloomQuality"})
            {
                json doc = base;
                doc[key] = badEnum;
                ExpectDocInvalid(f, doc, key, "enum string validation");
            }
        }
        for (const char* key : {"render.sizeMode", "render.bloomMode", "render.customBloomPipeline", "render.bloomQuality"})
        {
            json wrongSpace = base;
            wrongSpace[key] = "Soft HDR";
            ExpectDocInvalid(f, wrongSpace, key, "Soft HDR label rejected in favor of SoftHdr");
        }
        {
            json bad = base;
            bad["render.sizeMode"] = "angular";
            ExpectDocInvalid(f, bad, "render.sizeMode", "case-sensitive sizeMode");
            bad = base;
            bad["render.bloomMode"] = "Always";
            ExpectDocInvalid(f, bad, "render.bloomMode", "unknown bloomMode");
            bad = base;
            bad["render.customBloomPipeline"] = "Hdr";
            ExpectDocInvalid(f, bad, "render.customBloomPipeline", "unknown pipeline");
        }
    }

    void TestUiAndOtherInvalidInputs()
    {
        Fixture f;
        json base = f.ValidDocument();

        for (const json bad : {json(99), json(101), json(300), json(0), json(100.0), json("100"), json(true), json(3000000000ULL)})
        {
            json doc = base;
            doc["ui.scale"] = bad;
            ExpectDocInvalid(f, doc, "ui.scale", "ui.scale invalid");
        }

        {
            json doc = base;
            doc["ui.previewState"] = true;
            ExpectDocInvalid(f, doc, "ui.previewState", "previewState non-object");

            doc = base;
            doc["ui.previewState"].erase("visible");
            ExpectDocInvalid(f, doc, "visible", "previewState missing visible");

            doc = base;
            doc["ui.previewState"].erase("panelWidth");
            ExpectDocInvalid(f, doc, "panelWidth", "previewState missing panelWidth");

            doc = base;
            doc["ui.previewState"]["extra"] = 1;
            ExpectDocInvalid(f, doc, "extra", "previewState unknown subkey");

            doc = base;
            doc["ui.previewState"]["visible"] = "yes";
            ExpectDocInvalid(f, doc, "visible", "previewState visible wrong type");

            for (const json badW : {json(319), json(521), json(420.5), json("420"), json(0)})
            {
                doc = base;
                doc["ui.previewState"]["panelWidth"] = badW;
                ExpectDocInvalid(f, doc, "panelWidth", "previewState panelWidth invalid");
            }
        }

        for (const json bad : {json("page.unknown"), json(""), json(123), json(false)})
        {
            json doc = base;
            doc["ui.currentPage"] = bad;
            ExpectDocInvalid(f, doc, "ui.currentPage", "ui.currentPage invalid");
        }

        for (const char* pathKey : {"ui.selectedCatalog", "catalog.activePath"})
        {
            json doc = base;
            doc[pathKey] = 42;
            ExpectDocInvalid(f, doc, pathKey, "path key non-string");

            doc = base;
            doc[pathKey] = std::string("a\0b", 3);
            ExpectDocInvalid(f, doc, pathKey, "path key embedded NUL");

            const auto utf8Path = f.File("bad_utf8.json");
            const std::string rawInvalidUtf8 = std::string("{\"schemaVersion\":1,\"") + pathKey + "\":\"" + std::string("\xFF\xFE", 2) + "\"}";
            WriteRaw(utf8Path, rawInvalidUtf8);
            ExpectInvalidField(f.Repository, utf8Path, "schemaVersion");
        }

        for (const json bad : {json("true"), json(1), json(0), json(nullptr)})
        {
            json doc = base;
            doc["diagnostics.detailedGpu"] = bad;
            ExpectDocInvalid(f, doc, "diagnostics.detailedGpu", "detailedGpu non-bool");
            doc = base;
            doc["diagnostics.logging"] = bad;
            ExpectDocInvalid(f, doc, "diagnostics.logging", "diagnostic logging non-bool");
        }
    }

    void TestRecipeInvalidInputs()
    {
        Fixture f;
        json base = f.ValidDocument();

        {
            json doc = base;
            doc["generator.recipe"] = std::vector<int>{1, 2};
            ExpectDocInvalid(f, doc, "generator.recipe", "recipe non-object");

            doc = base;
            doc["generator.recipe"]["bogusRoot"] = 1;
            ExpectDocInvalid(f, doc, "bogusRoot", "recipe unknown root key");

            doc = base;
            doc["generator.recipe"].erase("settings");
            ExpectDocInvalid(f, doc, "settings", "recipe missing settings");

            for (const char* vkey : {"schemaVersion", "algorithmVersion"})
            {
                doc = base;
                doc["generator.recipe"][vkey] = 2;
                ExpectDocInvalid(f, doc, vkey, "recipe version 2 rejected");

                doc = base;
                doc["generator.recipe"][vkey] = "1";
                ExpectDocInvalid(f, doc, vkey, "recipe version string rejected");
            }

            doc = base;
            doc["generator.recipe"]["settings"]["generation.algorithmVersion"] = 2;
            ExpectDocInvalid(f, doc, "generation.algorithmVersion", "settings algorithmVersion 2 rejected");

            doc = base;
            doc["generator.recipe"]["settings"]["generation.unknown"] = 0.5;
            ExpectDocInvalid(f, doc, "generation.unknown", "recipe unknown settings key");
        }

        json recipeSettings = base.at("generator.recipe").at("settings");
        Expect(recipeSettings.size() == 22, "Baseline recipe settings has 22 keys");
        std::size_t missingChecked = 0;
        for (auto it = recipeSettings.begin(); it != recipeSettings.end(); ++it)
        {
            json doc = base;
            doc["generator.recipe"]["settings"].erase(it.key());
            ExpectDocInvalid(f, doc, it.key(), "recipe missing one of 22 keys");
            ++missingChecked;
        }
        Expect(missingChecked == 22, "All 22 missing recipe key cases verified");

        const std::array<const char*, 4> intKeys = {
            "generation.algorithmVersion", "generation.seed", "generation.count", "generation.heroCount"};
        for (const char* key : intKeys)
        {
            for (const json bad : {json(1.0), json(1.5), json("5"), json(true), json(3000000000ULL), json(-3000000000LL)})
            {
                json doc = base;
                doc["generator.recipe"]["settings"][key] = bad;
                ExpectDocInvalid(f, doc, key, "recipe int type/range check");
            }
        }

        const std::array<std::pair<const char*, double>, 18> floatBad = {{
            {"generation.minMagnitude", -5.0},
            {"generation.maxMagnitude", 99.0},
            {"generation.mainSequenceStrength", 1.5},
            {"generation.redGiantFrequency", -0.1},
            {"generation.colorSaturation", 10.0},
            {"generation.magnitudeBias", 0.0},
            {"generation.populationBias", -2.0},
            {"generation.clustering", 3.0},
            {"generation.discFlatness", -0.5},
            {"generation.discFalloff", 0.1},
            {"generation.bandBoost", 99.0},
            {"generation.bandSharpness", 0.5},
            {"generation.bulgeIntensity", 30.0},
            {"generation.bulgeWidth", 0.001},
            {"generation.bulgeHeight", 2.0},
            {"generation.bulgeSoftness", 1.5},
            {"generation.bulgeNoiseScale", 500.0},
            {"generation.bulgeNoiseStrength", 2.0},
        }};
        for (const auto& item : floatBad)
        {
            json doc = base;
            doc["generator.recipe"]["settings"][item.first] = item.second;
            ExpectDocInvalid(f, doc, item.first, "recipe float range check");
        }

        {
            json doc = base;
            doc["generator.recipe"]["settings"]["generation.minMagnitude"] = 1.0;
            doc["generator.recipe"]["settings"]["generation.maxMagnitude"] = 2.0;
            ExpectDocInvalid(f, doc, "generation.maxMagnitude", "recipe magnitude separation cross-field");

            doc = base;
            doc["generator.recipe"]["settings"]["generation.count"] = 100;
            doc["generator.recipe"]["settings"]["generation.heroCount"] = 50;
            ExpectDocInvalid(f, doc, "generation.heroCount", "recipe heroCount cross-field");

            doc = base;
            doc["generator.recipe"]["settings"]["generation.minMagnitude"] = 1e300;
            ExpectDocInvalid(f, doc, "generation.minMagnitude", "recipe float overflow to float");
        }
    }

    void TestFutureSchemaPreservation()
    {
        Fixture f;
        const auto path = f.File();
        const json futureDoc = {
            {"schemaVersion", 2},
            {"futureOnlyKey", {{"nested", true}}},
            {"render.exposure", 7.5},
        };
        const std::string futureBytes = futureDoc.dump(2) + "\n";
        WriteRaw(path, futureBytes);
        const std::string untouched = ReadRaw(path);

        const auto loaded = f.Repository.Load(path);
        Expect(loaded.HasError() && loaded.Error().Code == ErrorCode::InvalidArgument
            && loaded.Error().Field.has_value() && *loaded.Error().Field == "schemaVersion",
            "Future schema Load fails InvalidArgument schemaVersion");
        Expect(ReadRaw(path) == untouched && !std::filesystem::exists(BackupPathOf(path)),
            "Future schema Load leaves source and .bak untouched");

        const auto saveOver = f.Repository.Save(path, MakeFullSnapshot());
        Expect(saveOver.HasError() && saveOver.Error().Code == ErrorCode::InvalidArgument
            && saveOver.Error().Field.has_value() && *saveOver.Error().Field == "schemaVersion",
            "Save refuses to overwrite existing future-schema file");
        Expect(ReadRaw(path) == untouched, "Future-schema bytes preserved after refused Save");

        WriteRaw(path, "{\"schemaVersion\":18446744073709551615}");
        const std::string hugeBytes = ReadRaw(path);
        Expect(f.Repository.Save(path, SettingsSnapshot{}).HasError(), "Huge uint64 future schema not overwritten");
        Expect(ReadRaw(path) == hugeBytes, "Huge uint64 future schema bytes intact");

        WriteRaw(path, "{\"schemaVersion\":99999999999999}");
        Expect(f.Repository.Load(path).HasError(), "Large out-of-int schemaVersion Load rejected");

        const std::string corrupt = "{ not valid json \n";
        WriteRaw(path, corrupt);
        Expect(f.Repository.Load(path).HasError(), "Corrupt JSON Load rejected");
        Expect(ReadRaw(path) == corrupt, "Corrupt JSON source preserved by Load");
        Expect(f.Repository.Save(path, SettingsSnapshot{}).HasValue(), "Explicit Save may replace corrupt non-JSON target");
        Expect(f.Repository.Load(path).HasValue(), "Replaced corrupt target now loads cleanly");
    }

    void TestMigrationBackupFlow()
    {
        Fixture f;
        const auto path = f.File();
        const std::string legacyBytes = "{\n    \"schemaVersion\": 0,\n    \"render.exposure\": 1.5,\n    \"ui.scale\": 125\n}\n";
        WriteRaw(path, legacyBytes);

        const auto preLoad = f.Repository.Load(path);
        Expect(preLoad.HasError() && preLoad.Error().Code == ErrorCode::InvalidArgument
            && preLoad.Error().Field.has_value() && *preLoad.Error().Field == "schemaVersion",
            "Legacy schemaVersion 0 Load rejected without migration");
        Expect(ReadRaw(path) == legacyBytes && !std::filesystem::exists(BackupPathOf(path)),
            "Load of legacy file never creates backup or rewrites source");

        const auto backup = f.Repository.Backup(path);
        Expect(backup.HasValue(), "Explicit Backup of legacy file succeeds");
        const std::filesystem::path expectedBak = BackupPathOf(path);
        if (backup.HasValue())
        {
            Expect(backup.Value().SourcePath == path, "BackupReceipt SourcePath matches input path");
            Expect(backup.Value().BackupPath == expectedBak, "BackupReceipt BackupPath is path + .bak");
            Expect(backup.Value().BytesWritten == legacyBytes.size(), "BackupReceipt BytesWritten matches legacy byte count");
            Expect(!backup.Value().Overwritten, "First Backup Overwritten=false");
        }
        Expect(std::filesystem::exists(expectedBak) && ReadRaw(expectedBak) == legacyBytes, "Exact legacy bytes written to .bak");
        Expect(ReadRaw(path) == legacyBytes, "Source unchanged after Backup");
        Expect(CountTempFiles(f.SettingsDir) == 0, "No temp files left after Backup");

        SettingsSnapshot migrated = MakeFullSnapshot();
        migrated.Render.Exposure = 4.0F;
        const auto saveMigrated = f.Repository.Save(path, migrated);
        Expect(saveMigrated.HasValue(), "Save after Backup persists migrated v1 snapshot");
        const auto loadedMigrated = f.Repository.Load(path);
        Expect(loadedMigrated.HasValue() && loadedMigrated.Value() == migrated, "Migrated v1 snapshot loads cleanly");
        Expect(ReadRaw(expectedBak) == legacyBytes, ".bak still preserves original legacy bytes after Save");

        const std::string secondSource = ReadRaw(path);
        const auto backup2 = f.Repository.Backup(path);
        Expect(backup2.HasValue() && backup2.Value().Overwritten, "Repeat Backup replaces existing .bak with Overwritten=true");
        Expect(backup2.HasValue() && backup2.Value().BytesWritten == secondSource.size(), "Second Backup BytesWritten correct");
        Expect(ReadRaw(expectedBak) == secondSource && ReadRaw(path) == secondSource, "Updated .bak matches current source and source unchanged");
        Expect(CountTempFiles(f.SettingsDir) == 0 && CountEntries(f.SettingsDir) == 2, "Only settings.json and settings.json.bak exist");

        const auto missingBakPath = f.File("missing_version.json");
        WriteRaw(missingBakPath, "{\"render.exposure\":2.5}");
        Expect(f.Repository.Load(missingBakPath).HasError(), "Missing schemaVersion Load rejected");
        Expect(f.Repository.Backup(missingBakPath).HasValue(), "Backup works on missing-version legacy file");
        Expect(ReadRaw(BackupPathOf(missingBakPath)) == "{\"render.exposure\":2.5}", "Missing-version backup byte-exact");
        Expect(f.Repository.Save(missingBakPath, SettingsSnapshot{}).HasValue(), "Missing-version migration Save succeeds");
        Expect(f.Repository.Load(missingBakPath).HasValue(), "Migrated missing-version file loads as v1");
    }

    void TestBackupFailureAndMissingSource()
    {
        Fixture f;
        const auto missing = f.File("does_not_exist.json");
        const auto missingBackup = f.Repository.Backup(missing);
        Expect(missingBackup.HasError() && missingBackup.Error().Code == ErrorCode::NotFound, "Backup of missing source returns NotFound");
        Expect(!std::filesystem::exists(BackupPathOf(missing)), "No .bak created for missing source");

        Expect(f.Repository.Backup(std::filesystem::path{}).HasError(), "Backup of empty path fails");
        const auto dirPath = f.SettingsDir;
        Expect(f.Repository.Backup(dirPath).HasError(), "Backup of directory path fails");

        const auto outsideFile = f.Tree.Path / "outside.json";
        WriteRaw(outsideFile, "{\"schemaVersion\":1}");
        const auto outsideBak = f.Repository.Backup(outsideFile);
        Expect(outsideBak.HasError() && outsideBak.Error().Code == ErrorCode::OutsideRoot, "Backup outside approved root refused with OutsideRoot");
        Expect(!std::filesystem::exists(BackupPathOf(outsideFile)), "No .bak outside approved root");

        const auto readOnlyFile = f.BuiltInDir / "builtin_settings.json";
        const std::string readOnlyBytes = "{\"schemaVersion\":1}\n";
        WriteRaw(readOnlyFile, readOnlyBytes);
        const auto roBak = f.Repository.Backup(readOnlyFile);
        Expect(roBak.HasError() && roBak.Error().Code == ErrorCode::ReadOnlyRoot, "Backup into read-only root returns ReadOnlyRoot");
        Expect(ReadRaw(readOnlyFile) == readOnlyBytes && !std::filesystem::exists(BackupPathOf(readOnlyFile)),
            "Read-only Backup failure leaves source unchanged and no .bak");

        struct FaultCase
        {
            const char* Name;
            void (*Apply)();
            ErrorCode Expected;
        };
        const std::array<FaultCase, 5> cases = {{
            {"create", [] { g_faults.FailCreateNew = true; }, ErrorCode::TempCreateFailed},
            {"write", [] { g_faults.FailWrite = true; }, ErrorCode::WriteFailed},
            {"flush", [] { g_faults.FailFlush = true; }, ErrorCode::FlushFailed},
            {"close", [] { g_faults.FailClose = true; }, ErrorCode::CloseFailed},
            {"move", [] { g_faults.FailMove = true; }, ErrorCode::ReplaceFailed},
        }};

        const auto src = f.File();
        const std::string sourceText = "{\"schemaVersion\":1,\"render.exposure\":5.0}\n";
        WriteRaw(src, sourceText);

        for (const bool preExistingBak : {false, true})
        {
            std::filesystem::remove(BackupPathOf(src));
            if (preExistingBak)
            {
                const auto okBak = f.Repository.Backup(src);
                Expect(okBak.HasValue(), "Seed existing .bak succeeds");
            }
            const std::size_t entryCountBefore = CountEntries(f.SettingsDir);
            const std::string bakBefore = preExistingBak ? ReadRaw(BackupPathOf(src)) : std::string{};

            for (const FaultCase& fc : cases)
            {
                g_faults.Reset();
                fc.Apply();
                AtomicFileWriter faultyWriter(f.Roots, FaultyOps());
                JsonSettingsRepository faultyRepo(f.FileSystem, faultyWriter);

                const auto result = faultyRepo.Backup(src);
                g_faults.Reset();

                Expect(result.HasError() && result.Error().Code == fc.Expected,
                    std::string("Injected Backup ") + fc.Name + " failure returns expected ErrorCode");
                Expect(ReadRaw(src) == sourceText, "Source bytes unchanged after failed Backup");
                if (preExistingBak)
                {
                    Expect(std::filesystem::exists(BackupPathOf(src)) && ReadRaw(BackupPathOf(src)) == bakBefore,
                        "Existing .bak bytes preserved on failed Backup replacement");
                }
                else
                {
                    Expect(!std::filesystem::exists(BackupPathOf(src)), "No partial .bak left on failed first Backup");
                }
                Expect(CountEntries(f.SettingsDir) == entryCountBefore && CountTempFiles(f.SettingsDir) == 0,
                    "Temp files cleaned and entry count unchanged after failed Backup");
            }
            std::filesystem::remove(BackupPathOf(src));
        }
    }

    void TestFailedSavePreservesOriginalBytes()
    {
        Fixture f;
        const auto path = f.File();
        Expect(f.Repository.Save(path, SettingsSnapshot{}).HasValue(), "Seed original settings.json");
        const std::string originalBytes = ReadRaw(path);

        struct FaultCase
        {
            const char* Name;
            void (*Apply)();
            ErrorCode Expected;
        };
        const std::array<FaultCase, 5> cases = {{
            {"create", [] { g_faults.FailCreateNew = true; }, ErrorCode::TempCreateFailed},
            {"write", [] { g_faults.FailWrite = true; }, ErrorCode::WriteFailed},
            {"flush", [] { g_faults.FailFlush = true; }, ErrorCode::FlushFailed},
            {"close", [] { g_faults.FailClose = true; }, ErrorCode::CloseFailed},
            {"move", [] { g_faults.FailMove = true; }, ErrorCode::ReplaceFailed},
        }};

        for (const FaultCase& fc : cases)
        {
            g_faults.Reset();
            fc.Apply();
            AtomicFileWriter faultyWriter(f.Roots, FaultyOps());
            JsonSettingsRepository faultyRepo(f.FileSystem, faultyWriter);

            const auto result = faultyRepo.Save(path, MakeFullSnapshot());
            g_faults.Reset();

            Expect(result.HasError() && result.Error().Code == fc.Expected,
                std::string("Injected Save ") + fc.Name + " failure returns expected ErrorCode");
            Expect(ReadRaw(path) == originalBytes, "Original file bytes preserved after failed Save");
            Expect(CountEntries(f.SettingsDir) == 1 && CountTempFiles(f.SettingsDir) == 0,
                "No leftover temp files or extra files after failed Save");
        }

        const std::array<std::function<void(SettingsSnapshot&)>, 8> invalidMutators = {{
            [](SettingsSnapshot& s) { s.SchemaVersion = 2; },
            [](SettingsSnapshot& s) { s.Render.Exposure = 99.0F; },
            [](SettingsSnapshot& s) { s.Render.SizeMode = static_cast<StarSizeMode>(77); },
            [](SettingsSnapshot& s) { s.Render.BloomMode = static_cast<BloomMode>(9); },
            [](SettingsSnapshot& s) { s.Render.BloomPipeline = static_cast<CustomBloomPipeline>(9); },
            [](SettingsSnapshot& s) { s.Ui.Scale = 110; },
            [](SettingsSnapshot& s) { s.Ui.PreviewPanelWidth = 999; },
            [](SettingsSnapshot& s) { s.Ui.CurrentPage = "bogus.page"; },
        }};
        std::size_t invalidSaveCount = 0;
        for (const auto& mutate : invalidMutators)
        {
            SettingsSnapshot bad = MakeFullSnapshot();
            mutate(bad);
            const auto result = f.Repository.Save(path, bad);
            Expect(result.HasError() && result.Error().Code == ErrorCode::InvalidArgument && ReadRaw(path) == originalBytes,
                "Invalid in-memory Save rejected before writing and original bytes preserved");
            ++invalidSaveCount;
        }

        {
            SettingsSnapshot badRecipe = SettingsSnapshot{};
            badRecipe.Recipe.Settings.HeroCount = 6000;
            badRecipe.Recipe.Settings.Count = 20000;
            const auto r = f.Repository.Save(path, badRecipe);
            Expect(r.HasError() && r.Error().Code == ErrorCode::InvalidArgument && ReadRaw(path) == originalBytes,
                "Cross-field invalid Recipe rejected on Save without touching file");
            ++invalidSaveCount;
            badRecipe = SettingsSnapshot{};
            badRecipe.Recipe.Settings.MinMagnitude = 2.0F;
            badRecipe.Recipe.Settings.MaxMagnitude = 2.5F;
            Expect(f.Repository.Save(path, badRecipe).HasError() && ReadRaw(path) == originalBytes,
                "Magnitude separation invalid on Save without touching file");
            ++invalidSaveCount;
        }
        Expect(invalidSaveCount == 10, "Ten invalid snapshot Save cases verified");

        const auto outsidePath = f.Tree.Path / "not_approved" / "settings.json";
        const auto outsideSave = f.Repository.Save(outsidePath, SettingsSnapshot{});
        Expect(outsideSave.HasError() && outsideSave.Error().Code == ErrorCode::OutsideRoot, "Save outside approved root refused");
        Expect(!std::filesystem::exists(outsidePath), "No outside-root file created by refused Save");

        const auto nestedPath = f.SettingsDir / "nested" / "deeper" / "settings.json";
        Expect(f.Repository.Save(nestedPath, SettingsSnapshot{}).HasValue(), "Save creates missing nested directories inside settings root");
        Expect(f.Repository.Load(nestedPath).HasValue(), "Load from newly created nested path succeeds");
    }

    void TestConfinementMissingAndReadOnlyPaths()
    {
        Fixture f;
        const auto missing = f.File("missing.json");
        const auto loadMissing = f.Repository.Load(missing);
        Expect(loadMissing.HasError() && loadMissing.Error().Code == ErrorCode::NotFound
            && loadMissing.Error().Path.has_value(), "Missing file Load returns NotFound with Path");

        const auto outsideFile = f.Tree.Path / "outside_load.json";
        WriteRaw(outsideFile, "{\"schemaVersion\":1}");
        const auto outsideLoad = f.Repository.Load(outsideFile);
        Expect(outsideLoad.HasError(), "Load outside approved roots rejected");
        Expect(ReadRaw(outsideFile) == "{\"schemaVersion\":1}", "Outside file untouched by rejected Load");
        Expect(f.Repository.Load(std::filesystem::path{}).HasError(), "Empty path Load rejected");
        Expect(f.Repository.Load(f.SettingsDir).HasError(), "Directory path Load rejected");

        const auto builtinFile = f.BuiltInDir / "read_only_settings.json";
        WriteRaw(builtinFile, "{\"schemaVersion\":1,\"render.exposure\":6.0}");
        const std::string builtinBefore = ReadRaw(builtinFile);
        const auto builtinLoad = f.Repository.Load(builtinFile);
        Expect(builtinLoad.HasValue() && builtinLoad.Value().Render.Exposure == 6.0F, "Load from read-only BuiltIn root succeeds");
        const auto saveReadOnly = f.Repository.Save(builtinFile, SettingsSnapshot{});
        Expect(saveReadOnly.HasError() && saveReadOnly.Error().Code == ErrorCode::ReadOnlyRoot, "Save to read-only root returns ReadOnlyRoot");
        Expect(ReadRaw(builtinFile) == builtinBefore, "Read-only target bytes unchanged after failed Save");

        const auto oversized = f.File("oversized.json");
        WriteRaw(oversized, "{\"schemaVersion\":1,\"pad\":\"" + std::string(9ULL * 1024ULL * 1024ULL, 'a') + "\"}");
        const auto bigLoad = f.Repository.Load(oversized);
        Expect(bigLoad.HasError() && bigLoad.Error().Code == ErrorCode::InvalidArgument, "Oversized settings file rejected cleanly");
        Expect(std::filesystem::file_size(oversized) > 8ULL * 1024ULL * 1024ULL, "Oversized file not rewritten by Load");
    }

    std::filesystem::path LocateSchemaAsset()
    {
        const std::array<std::filesystem::path, 6> candidates = {
            std::filesystem::path("assets/config/settings.schema.json"),
            std::filesystem::path("../../../assets/config/settings.schema.json"),
            std::filesystem::path("../../../../assets/config/settings.schema.json"),
            std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() / "assets/config/settings.schema.json",
            std::filesystem::current_path() / "assets/config/settings.schema.json",
            std::filesystem::current_path() / "../../../assets/config/settings.schema.json",
        };
        for (const auto& candidate : candidates)
        {
            std::error_code ec;
            if (std::filesystem::is_regular_file(candidate, ec))
            {
                return std::filesystem::canonical(candidate, ec);
            }
        }
        return {};
    }

    bool ValidateSchemaSubset(const json& schema, const json& value)
    {
        if (schema.contains("type"))
        {
            const std::string type = schema.at("type").get<std::string>();
            bool typeOk = true;
            if (type == "object") typeOk = value.is_object();
            else if (type == "array") typeOk = value.is_array();
            else if (type == "string") typeOk = value.is_string();
            else if (type == "integer") typeOk = value.is_number_integer();
            else if (type == "number") typeOk = value.is_number() && !value.is_boolean();
            else if (type == "boolean") typeOk = value.is_boolean();
            if (!typeOk) return false;
        }
        if (schema.contains("const") && !(value == schema.at("const"))) return false;
        if (schema.contains("enum"))
        {
            bool found = false;
            for (const auto& item : schema.at("enum"))
            {
                if (value == item) { found = true; break; }
            }
            if (!found) return false;
        }
        if (value.is_number() && !value.is_boolean())
        {
            const double v = value.get<double>();
            if (schema.contains("minimum") && v < schema.at("minimum").get<double>()) return false;
            if (schema.contains("maximum") && v > schema.at("maximum").get<double>()) return false;
        }
        if (value.is_object())
        {
            if (schema.contains("required"))
            {
                for (const auto& req : schema.at("required"))
                {
                    if (!value.contains(req.get<std::string>())) return false;
                }
            }
            const bool noExtras = schema.contains("additionalProperties")
                && schema.at("additionalProperties").is_boolean()
                && !schema.at("additionalProperties").get<bool>();
            if (noExtras)
            {
                if (!schema.contains("properties") || !schema.at("properties").is_object()) return false;
                for (auto it = value.begin(); it != value.end(); ++it)
                {
                    if (!schema.at("properties").contains(it.key())) return false;
                }
            }
            if (schema.contains("properties") && schema.at("properties").is_object())
            {
                for (auto it = value.begin(); it != value.end(); ++it)
                {
                    if (schema.at("properties").contains(it.key())
                        && !ValidateSchemaSubset(schema.at("properties").at(it.key()), it.value()))
                    {
                        return false;
                    }
                }
            }
        }
        return true;
    }

    void TestSettingsSchemaAssetParity()
    {
        const auto schemaPath = LocateSchemaAsset();
        Expect(!schemaPath.empty(), "settings.schema.json located in workspace");
        if (schemaPath.empty())
        {
            return;
        }
        const json schema = json::parse(ReadRaw(schemaPath));
        Expect(schema.at("$schema") == "https://json-schema.org/draft/2020-12/schema", "Schema uses JSON Schema draft 2020-12");
        Expect(schema.at("additionalProperties") == false, "Root additionalProperties is false");
        Expect(schema.at("required").size() == 1 && schema.at("required").at(0) == "schemaVersion", "Only schemaVersion root-required");
        Expect(schema.at("properties").size() == 20, "Schema defines exactly 20 root properties");
        Expect(schema.at("properties").at("schemaVersion").at("const") == 1, "Schema schemaVersion const 1");
        Expect(schema.at("properties").at("ui.previewState").at("additionalProperties") == false, "previewState additionalProperties false");
        Expect(schema.at("properties").at("generator.recipe").at("additionalProperties") == false, "generator.recipe additionalProperties false");
        Expect(schema.at("properties").at("generator.recipe").at("properties").at("settings").at("required").size() == 22,
            "Schema recipe settings requires all 22 keys");

        Fixture f;
        const auto path = f.File();
        Expect(f.Repository.Save(path, SettingsSnapshot{}).HasValue(), "Save default snapshot for schema check");
        const json defaultDoc = json::parse(ReadRaw(path));
        Expect(ValidateSchemaSubset(schema, defaultDoc), "Saved default document passes settings.schema.json");
        Expect(ValidateSchemaSubset(schema, json{{"schemaVersion", 1}}), "Minimal schemaVersion-only document passes schema");

        Expect(f.Repository.Save(path, MakeFullSnapshot()).HasValue(), "Save full snapshot for schema check");
        const json fullDoc = json::parse(ReadRaw(path));
        Expect(ValidateSchemaSubset(schema, fullDoc), "Saved fully populated document passes settings.schema.json");

        std::vector<json> invalidAgainstBoth;
        {
            json j = fullDoc; j["unknown.key"] = 1; invalidAgainstBoth.push_back(j);
            j = fullDoc; j["schemaVersion"] = 2; invalidAgainstBoth.push_back(j);
            j = fullDoc; j.erase("schemaVersion"); invalidAgainstBoth.push_back(j);
            j = fullDoc; j["schemaVersion"] = 1.0; invalidAgainstBoth.push_back(j);
            j = fullDoc; j["render.exposure"] = 9.0; invalidAgainstBoth.push_back(j);
            j = fullDoc; j["render.exposure"] = -2.5; invalidAgainstBoth.push_back(j);
            j = fullDoc; j["render.exposure"] = "3.0"; invalidAgainstBoth.push_back(j);
            j = fullDoc; j["render.sizeMode"] = "angular"; invalidAgainstBoth.push_back(j);
            j = fullDoc; j["render.bloomMode"] = 1; invalidAgainstBoth.push_back(j);
            j = fullDoc; j["render.customBloomPipeline"] = "Soft HDR"; invalidAgainstBoth.push_back(j);
            j = fullDoc; j["ui.scale"] = 110; invalidAgainstBoth.push_back(j);
            j = fullDoc; j["ui.previewState"]["panelWidth"] = 100; invalidAgainstBoth.push_back(j);
            j = fullDoc; j["ui.previewState"]["bogus"] = 1; invalidAgainstBoth.push_back(j);
            j = fullDoc; j["ui.previewState"].erase("visible"); invalidAgainstBoth.push_back(j);
            j = fullDoc; j["ui.currentPage"] = "page.other"; invalidAgainstBoth.push_back(j);
            j = fullDoc; j["diagnostics.detailedGpu"] = 1; invalidAgainstBoth.push_back(j);
            j = fullDoc; j["diagnostics.logging"] = 1; invalidAgainstBoth.push_back(j);
            j = fullDoc; j["generator.recipe"]["extra"] = 1; invalidAgainstBoth.push_back(j);
            j = fullDoc; j["generator.recipe"]["settings"].erase("generation.seed"); invalidAgainstBoth.push_back(j);
            j = fullDoc; j["generator.recipe"]["settings"]["generation.count"] = 1.5; invalidAgainstBoth.push_back(j);
            j = fullDoc; j["generator.recipe"]["settings"]["generation.bulgeWidth"] = 0.001; invalidAgainstBoth.push_back(j);
        }

        for (std::size_t i = 0; i < invalidAgainstBoth.size(); ++i)
        {
            const bool schemaAccepts = ValidateSchemaSubset(schema, invalidAgainstBoth[i]);
            const auto invalidPath = f.File("schema_parity.json");
            WriteRaw(invalidPath, invalidAgainstBoth[i].dump(2));
            const bool cppAccepts = f.Repository.Load(invalidPath).HasValue();
            Expect(!schemaAccepts && !cppAccepts,
                "Schema and C++ both reject invalid case index " + std::to_string(i));
        }

        for (const char* sizeMode : {"Angular", "Legacy"})
        {
            for (const char* bloom : {"Game", "Custom", "Off"})
            {
                for (const char* pipeline : {"Classic", "SoftHdr"})
                {
                    json doc = defaultDoc;
                    doc["render.sizeMode"] = sizeMode;
                    doc["render.bloomMode"] = bloom;
                    doc["render.customBloomPipeline"] = pipeline;
                    Expect(ValidateSchemaSubset(schema, doc), "Enum string combination valid in schema");
                    WriteRaw(path, doc.dump(2));
                    Expect(f.Repository.Load(path).HasValue(), "Enum string combination accepted by C++ Load");
                }
            }
        }
    }
}

int main()
{
    std::cout.setf(std::ios::unitbuf);
    RunCase("default_minimal_load_and_omitted_field_defaults", &TestDefaultAndOmittedFields);
    RunCase("fully_populated_round_trip_every_persisted_field", &TestFullRoundTripAndEveryField);
    RunCase("render_boundaries_and_integer_literal_floats", &TestRenderBoundariesAndIntegerLiterals);
    RunCase("schema_version_and_unknown_key_rejection", &TestSchemaVersionAndUnknownKeys);
    RunCase("render_invalid_types_and_ranges", &TestRenderInvalidInputs);
    RunCase("ui_and_other_invalid_inputs", &TestUiAndOtherInvalidInputs);
    RunCase("recipe_keys_types_ranges_and_cross_field_rejection", &TestRecipeInvalidInputs);
    RunCase("unknown_future_schema_preserved_without_overwrite", &TestFutureSchemaPreservation);
    RunCase("explicit_migration_backup_then_save", &TestMigrationBackupFlow);
    RunCase("backup_missing_source_and_injected_failure_cleanup", &TestBackupFailureAndMissingSource);
    RunCase("failed_save_preserves_original_bytes_and_cleans_temp", &TestFailedSavePreservesOriginalBytes);
    RunCase("filesystem_confinement_missing_and_readonly_paths", &TestConfinementMissingAndReadOnlyPaths);
    RunCase("settings_schema_asset_matches_cpp_and_saved_json", &TestSettingsSchemaAssetParity);

    std::cout << "SUMMARY CASES: " << g_casesPassed << "/" << g_casesRun
              << " CHECKS: " << g_checks
              << " FAILURES: " << g_failures << '\n';
    return g_failures == 0 ? 0 : 1;
}
