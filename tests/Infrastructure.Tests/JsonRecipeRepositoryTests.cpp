#include "Application/Generation/IRecipeRepository.h"
#include "Application/Persistence/IAtomicFileWriter.h"
#include "Application/Persistence/IFileSystem.h"
#include "Application/Persistence/Result.h"
#include "Core/Generation/RecipeValidator.h"
#include "Infrastructure/Persistence/AtomicFileWriter.h"
#include "Infrastructure/Persistence/JsonRecipeRepository.h"
#include "Infrastructure/Persistence/WindowsFileSystem.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace
{
    static_assert(std::is_base_of_v<StarrySkies::IRecipeRepository, StarrySkies::JsonRecipeRepository>);
    static_assert(!std::is_abstract_v<StarrySkies::JsonRecipeRepository>);

    using StarrySkies::ApprovedRoot;
    using StarrySkies::AtomicFileOps;
    using StarrySkies::AtomicFileWriter;
    using StarrySkies::Error;
    using StarrySkies::ErrorCode;
    using StarrySkies::FileRootKind;
    using StarrySkies::GenerationRecipe;
    using StarrySkies::GenerationSettings;
    using StarrySkies::IAtomicFileWriter;
    using StarrySkies::IFileSystem;
    using StarrySkies::IRecipeRepository;
    using StarrySkies::JsonRecipeRepository;
    using StarrySkies::RecipeValidator;
    using StarrySkies::Result;
    using StarrySkies::SaveReceipt;
    using StarrySkies::WindowsFileSystem;
    using nlohmann::json;

    int g_failures = 0;
    int g_checks = 0;
    int g_casesPassed = 0;
    int g_casesRun = 0;
    std::filesystem::path g_repoRoot;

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

    struct TempTree
    {
        std::filesystem::path Path;

        TempTree()
        {
            static unsigned long long sequence = 0;
            const auto id = static_cast<unsigned long long>(::GetCurrentProcessId()) * 10000ULL +
                (++sequence % 10000ULL) + static_cast<unsigned long long>(
                    std::chrono::steady_clock::now().time_since_epoch().count() % 9973);
            Path = std::filesystem::temp_directory_path() /
                ("StarrySkiesC11_" + std::to_string(id));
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

    struct Fixture
    {
        TempTree Tree;
        std::filesystem::path BuiltinDir;
        std::filesystem::path UserDir;
        std::filesystem::path OutsideDir;
        WindowsFileSystem FileSystem;
        AtomicFileWriter Writer;
        JsonRecipeRepository Repo;

        Fixture()
            : BuiltinDir(Tree.Path / "builtin")
            , UserDir(Tree.Path / "user")
            , OutsideDir(Tree.Path / "outside")
            , FileSystem({
                {BuiltinDir, FileRootKind::BuiltIn, true},
                {UserDir, FileRootKind::Settings, false}})
            , Writer({
                {BuiltinDir, FileRootKind::BuiltIn, true},
                {UserDir, FileRootKind::Settings, false}})
            , Repo(FileSystem, Writer)
        {
            std::filesystem::create_directories(BuiltinDir);
            std::filesystem::create_directories(UserDir);
            std::filesystem::create_directories(OutsideDir);
        }
    };

    std::filesystem::path DefaultAssetPath()
    {
        return g_repoRoot / "assets" / "config" / "default.recipe.json";
    }

    std::filesystem::path SchemaAssetPath()
    {
        return g_repoRoot / "assets" / "config" / "recipe.schema.json";
    }

    bool WriteRawText(const std::filesystem::path& path, std::string_view text)
    {
        std::ofstream stream(path, std::ios::binary | std::ios::trunc);
        if (!stream.is_open())
        {
            return false;
        }
        stream.write(text.data(), static_cast<std::streamsize>(text.size()));
        stream.close();
        return stream.good();
    }

    std::string ReadRawText(const std::filesystem::path& path)
    {
        std::ifstream stream(path, std::ios::binary);
        return std::string(
            (std::istreambuf_iterator<char>(stream)),
            std::istreambuf_iterator<char>());
    }

    std::vector<std::wstring> DirNames(const std::filesystem::path& dir)
    {
        std::vector<std::wstring> names;
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(dir, ec))
        {
            names.push_back(entry.path().filename().wstring());
        }
        std::sort(names.begin(), names.end());
        return names;
    }

    bool ReplaceOnce(std::string& text, std::string_view needle, std::string_view replacement)
    {
        const std::size_t pos = text.find(needle);
        if (pos == std::string::npos)
        {
            return false;
        }
        text.replace(pos, needle.size(), replacement);
        return true;
    }

    struct FieldSpec
    {
        const char* Key;
        bool IsInteger;
        double SchemaMin;
        double SchemaMax;
        float AltFloat;
        int AltInt;
    };

    constexpr FieldSpec kFields[] = {
        {"generation.algorithmVersion", true, 1, 1, 1.0F, 1},
        {"generation.seed", true, 0, 2147483647, 1.0F, 777},
        {"generation.count", true, 1, 500000, 1.0F, 60000},
        {"generation.heroCount", true, 16, 1024, 1.0F, 256},
        {"generation.minMagnitude", false, -2.0, 3.0, 0.5F, 0},
        {"generation.maxMagnitude", false, 5.0, 12.0, 11.5F, 0},
        {"generation.mainSequenceStrength", false, 0.0, 1.0, 0.65F, 0},
        {"generation.redGiantFrequency", false, 0.0, 1.0, 0.2F, 0},
        {"generation.colorSaturation", false, 0.5, 4.0, 2.5F, 0},
        {"generation.magnitudeBias", false, 0.02, 0.5, 0.4F, 0},
        {"generation.populationBias", false, -1.0, 1.0, -0.75F, 0},
        {"generation.clustering", false, 0.0, 1.0, 0.35F, 0},
        {"generation.discFlatness", false, 0.0, 1.0, 0.7F, 0},
        {"generation.discFalloff", false, 0.5, 10.0, 4.5F, 0},
        {"generation.bandBoost", false, 0.0, 10.0, 2.25F, 0},
        {"generation.bandSharpness", false, 1.0, 50.0, 12.5F, 0},
        {"generation.bulgeIntensity", false, 0.0, 20.0, 8.5F, 0},
        {"generation.bulgeWidth", false, 0.01, 1.57, 0.75F, 0},
        {"generation.bulgeHeight", false, 0.01, 1.0, 0.25F, 0},
        {"generation.bulgeSoftness", false, 0.0, 1.0, 0.5F, 0},
        {"generation.bulgeNoiseScale", false, 0.0, 100.0, 42.0F, 0},
        {"generation.bulgeNoiseStrength", false, 0.0, 1.0, 0.35F, 0},
    };

    bool SetIntMember(GenerationSettings& s, std::string_view key, int value)
    {
        if (key == "generation.algorithmVersion") { s.AlgorithmVersion = value; return true; }
        if (key == "generation.seed") { s.Seed = value; return true; }
        if (key == "generation.count") { s.Count = value; return true; }
        if (key == "generation.heroCount") { s.HeroCount = value; return true; }
        return false;
    }

    bool SetFloatMember(GenerationSettings& s, std::string_view key, float value)
    {
        if (key == "generation.minMagnitude") { s.MinMagnitude = value; return true; }
        if (key == "generation.maxMagnitude") { s.MaxMagnitude = value; return true; }
        if (key == "generation.mainSequenceStrength") { s.MainSequenceStrength = value; return true; }
        if (key == "generation.redGiantFrequency") { s.RedGiantFrequency = value; return true; }
        if (key == "generation.colorSaturation") { s.ColorSaturation = value; return true; }
        if (key == "generation.magnitudeBias") { s.MagnitudeBias = value; return true; }
        if (key == "generation.populationBias") { s.PopulationBias = value; return true; }
        if (key == "generation.clustering") { s.Clustering = value; return true; }
        if (key == "generation.discFlatness") { s.DiscFlatness = value; return true; }
        if (key == "generation.discFalloff") { s.DiscFalloff = value; return true; }
        if (key == "generation.bandBoost") { s.BandBoost = value; return true; }
        if (key == "generation.bandSharpness") { s.BandSharpness = value; return true; }
        if (key == "generation.bulgeIntensity") { s.BulgeIntensity = value; return true; }
        if (key == "generation.bulgeWidth") { s.BulgeWidth = value; return true; }
        if (key == "generation.bulgeHeight") { s.BulgeHeight = value; return true; }
        if (key == "generation.bulgeSoftness") { s.BulgeSoftness = value; return true; }
        if (key == "generation.bulgeNoiseScale") { s.BulgeNoiseScale = value; return true; }
        if (key == "generation.bulgeNoiseStrength") { s.BulgeNoiseStrength = value; return true; }
        return false;
    }

    void ExpectLoadFailureKeepsBytes(
        const IRecipeRepository& repo,
        const std::filesystem::path& path,
        ErrorCode expectedCode,
        const std::string& expectedField,
        const std::string* expectedMessage,
        std::string_view label)
    {
        const std::string before = ReadRawText(path);
        const auto namesBefore = DirNames(path.parent_path());
        const auto result = repo.Load(path);
        Expect(result.HasError(), std::string(label) + ": expected Load error");
        if (result.HasError())
        {
            Expect(result.Error().Code == expectedCode,
                std::string(label) + ": unexpected ErrorCode " + std::to_string(static_cast<int>(result.Error().Code)));
            Expect(result.Error().Path.has_value(), std::string(label) + ": Error.Path missing");
            if (!expectedField.empty())
            {
                Expect(result.Error().Field.has_value() && result.Error().Field.value() == expectedField,
                    std::string(label) + ": Field mismatch");
            }
            if (expectedMessage != nullptr)
            {
                Expect(result.Error().Message == *expectedMessage, std::string(label) + ": Message mismatch");
            }
            else
            {
                Expect(!result.Error().Message.empty(), std::string(label) + ": Message empty");
            }
        }
        Expect(ReadRawText(path) == before, std::string(label) + ": source bytes changed");
        Expect(DirNames(path.parent_path()) == namesBefore, std::string(label) + ": directory changed on Load");
    }

    void TestDefaultAssetAndSchema()
    {
        Expect(std::filesystem::exists(DefaultAssetPath()), "default.recipe.json exists");
        Expect(std::filesystem::exists(SchemaAssetPath()), "recipe.schema.json exists");

        WindowsFileSystem fs({{g_repoRoot / "assets" / "config", FileRootKind::BuiltIn, true}});
        AtomicFileWriter writer({{g_repoRoot / "assets" / "config", FileRootKind::BuiltIn, true}});
        JsonRecipeRepository repo(fs, writer);

        const auto loaded = repo.Load(DefaultAssetPath());
        Expect(loaded.HasValue(), "default asset loads");
        if (loaded.HasValue())
        {
            Expect(loaded.Value() == GenerationRecipe{}, "default asset equals GenerationRecipe{}");
            Expect(loaded.Value().Settings.Seed == 12345 && loaded.Value().Settings.Count == 50000 &&
                loaded.Value().Settings.HeroCount == 128 && loaded.Value().Settings.AlgorithmVersion == 1,
                "integer defaults match TheStars");
            Expect(loaded.Value().Settings.MinMagnitude == -1.0F && loaded.Value().Settings.MaxMagnitude == 10.0F &&
                loaded.Value().Settings.MainSequenceStrength == 0.8F && loaded.Value().Settings.BulgeNoiseScale == 20.0F,
                "float defaults match TheStars");
        }

        const json defaultJson = json::parse(ReadRawText(DefaultAssetPath()));
        Expect(defaultJson.is_object() && defaultJson.size() == 3U, "root has exactly 3 keys");
        Expect(defaultJson.contains("schemaVersion") && defaultJson.contains("algorithmVersion") && defaultJson.contains("settings"),
            "root key names match");
        Expect(defaultJson.at("settings").is_object() && defaultJson.at("settings").size() == 22U,
            "settings has exactly 22 keys");

        const json schema = json::parse(ReadRawText(SchemaAssetPath()));
        Expect(schema.at("$id").get<std::string>() == "https://github.com/DGerry83/TheStars/assets/config/recipe.schema.json",
            "schema $id preserved");
        Expect(schema.at("title").get<std::string>() == "TheStars Generation Recipe", "schema title preserved");
        Expect(schema.at("type").get<std::string>() == "object" && schema.at("additionalProperties").get<bool>() == false,
            "schema root object additionalProperties=false");
        Expect(schema.at("required").size() == 3U && schema.at("properties").size() == 3U, "schema root required/properties size 3");

        const json& settingsSchema = schema.at("properties").at("settings");
        Expect(settingsSchema.at("additionalProperties").get<bool>() == false, "settings additionalProperties=false");
        Expect(settingsSchema.at("required").size() == 22U && settingsSchema.at("properties").size() == 22U,
            "settings schema required/properties size 22");
        Expect(settingsSchema.at("properties").contains("generation.algorithmVersion") &&
            settingsSchema.at("properties").at("generation.algorithmVersion").at("const").get<int>() == 1,
            "settings algorithmVersion const=1");
        Expect(schema.at("properties").at("schemaVersion").at("const").get<int>() == 1 &&
            schema.at("properties").at("algorithmVersion").at("const").get<int>() == 1,
            "root version const=1");

        for (const FieldSpec& spec : kFields)
        {
            const json& prop = settingsSchema.at("properties").at(spec.Key);
            bool inRequired = false;
            for (const auto& reqItem : settingsSchema.at("required"))
            {
                if (reqItem.is_string() && reqItem.get<std::string>() == spec.Key)
                {
                    inRequired = true;
                }
            }
            Expect(inRequired, std::string(spec.Key) + " in schema required");
            Expect(prop.at("type").get<std::string>() == (spec.IsInteger ? "integer" : "number"),
                std::string(spec.Key) + " schema type");
            Expect(prop.at("minimum").get<double>() == spec.SchemaMin, std::string(spec.Key) + " schema minimum");
            Expect(prop.at("maximum").get<double>() == spec.SchemaMax, std::string(spec.Key) + " schema maximum");
        }

        for (const char* rootReq : {"schemaVersion", "algorithmVersion", "settings"})
        {
            bool found = false;
            for (const auto& item : schema.at("required"))
            {
                if (item.get<std::string>() == rootReq) { found = true; }
            }
            Expect(found, std::string("root required contains ") + rootReq);
        }

        Fixture fix;
        const std::filesystem::path scratch = fix.UserDir / "schema_bound.recipe.json";
        for (const FieldSpec& spec : kFields)
        {
            if (std::string_view(spec.Key) == "generation.count")
            {
                continue;
            }
            for (double bound : {spec.SchemaMin, spec.SchemaMax})
            {
                json doc = defaultJson;
                if (spec.IsInteger)
                {
                    doc["settings"][spec.Key] = static_cast<std::int64_t>(bound);
                }
                else
                {
                    doc["settings"][spec.Key] = bound;
                }
                const std::string text = doc.dump(2) + '\n';
                Expect(WriteRawText(scratch, text), "write bound fixture");
                const auto res = fix.Repo.Load(scratch);
                Expect(res.HasValue(), std::string("schema bound loads for ") + spec.Key + " bound " + std::to_string(bound));
            }
        }
    }

    void TestPerFieldMappingAndJsonTypes()
    {
        Fixture fix;
        const json defaultJson = json::parse(ReadRawText(DefaultAssetPath()));
        const std::filesystem::path scratch = fix.UserDir / "field.recipe.json";
        const GenerationRecipe base{};

        for (const FieldSpec& spec : kFields)
        {
            if (std::string_view(spec.Key) == "generation.algorithmVersion")
            {
                continue;
            }
            GenerationRecipe expected = base;
            json doc = defaultJson;
            if (spec.IsInteger)
            {
                doc["settings"][spec.Key] = spec.AltInt;
                SetIntMember(expected.Settings, spec.Key, spec.AltInt);
            }
            else
            {
                doc["settings"][spec.Key] = spec.AltFloat;
                SetFloatMember(expected.Settings, spec.Key, spec.AltFloat);
            }
            Expect(expected != base, std::string("alternate differs for ") + spec.Key);
            Expect(WriteRawText(scratch, doc.dump(2) + '\n'), "write single-field fixture");
            const auto loaded = fix.Repo.Load(scratch);
            Expect(loaded.HasValue(), std::string("Load succeeded for ") + spec.Key);
            if (loaded.HasValue())
            {
                Expect(loaded.Value() == expected, std::string("member mapping exact for ") + spec.Key);
            }
        }

        GenerationRecipe full = base;
        full.Settings.Seed = 987654321;
        full.Settings.Count = 250000;
        full.Settings.HeroCount = 1024;
        full.Settings.MinMagnitude = -1.75F;
        full.Settings.MaxMagnitude = 9.25F;
        full.Settings.MainSequenceStrength = 0.15F;
        full.Settings.RedGiantFrequency = 0.33F;
        full.Settings.ColorSaturation = 3.25F;
        full.Settings.MagnitudeBias = 0.12F;
        full.Settings.PopulationBias = 0.85F;
        full.Settings.Clustering = 0.91F;
        full.Settings.DiscFlatness = 0.2F;
        full.Settings.DiscFalloff = 7.5F;
        full.Settings.BandBoost = 9.0F;
        full.Settings.BandSharpness = 45.0F;
        full.Settings.BulgeIntensity = 15.0F;
        full.Settings.BulgeWidth = 1.2F;
        full.Settings.BulgeHeight = 0.9F;
        full.Settings.BulgeSoftness = 0.75F;
        full.Settings.BulgeNoiseScale = 88.0F;
        full.Settings.BulgeNoiseStrength = 0.9F;

        const std::filesystem::path fullScratch = fix.UserDir / "full.recipe.json";
        const auto saved = fix.Repo.Save(fullScratch, full, false);
        Expect(saved.HasValue() && !saved.Value().Overwritten, "full Save overwrite=false new file");
        const json written = json::parse(ReadRawText(fullScratch));
        Expect(written.size() == 3U && written.at("settings").size() == 22U, "full Save has 3 root and 22 settings keys");
        const auto reloaded = fix.Repo.Load(fullScratch);
        Expect(reloaded.HasValue() && reloaded.Value() == full, "full 21-field non-default round-trip");

        const std::vector<json> badTypes = {json("0.5"), json(true), json(nullptr), json::array({1}), json::object()};
        for (const FieldSpec& spec : kFields)
        {
            for (const json& bad : badTypes)
            {
                json doc = defaultJson;
                doc["settings"][spec.Key] = bad;
                Expect(WriteRawText(scratch, doc.dump(2)), "write bad-type fixture");
                ExpectLoadFailureKeepsBytes(
                    fix.Repo, scratch, ErrorCode::InvalidArgument, spec.Key, nullptr, spec.Key);
            }
        }

        for (const FieldSpec& spec : kFields)
        {
            if (spec.IsInteger)
            {
                json doc = defaultJson;
                doc["settings"][spec.Key] = json(1.0);
                Expect(WriteRawText(scratch, doc.dump(2)), "write float-literal int fixture");
                ExpectLoadFailureKeepsBytes(
                    fix.Repo, scratch, ErrorCode::InvalidArgument, spec.Key, nullptr, "int rejects 1.0");
            }
        }

        const std::vector<std::pair<const char*, json>> intLiteralFloats = {
            {"generation.minMagnitude", json(2)},
            {"generation.maxMagnitude", json(8)},
            {"generation.mainSequenceStrength", json(1)},
            {"generation.colorSaturation", json(3)},
            {"generation.bulgeNoiseScale", json(15)},
        };
        for (const auto& item : intLiteralFloats)
        {
            json doc = defaultJson;
            doc["settings"][item.first] = item.second;
            Expect(WriteRawText(scratch, doc.dump(2)), "write int-literal float fixture");
            const auto loaded = fix.Repo.Load(scratch);
            Expect(loaded.HasValue(), std::string("float field accepts integer literal ") + item.first);
        }

        {
            json doc = defaultJson;
            doc["settings"]["generation.seed"] = std::uint64_t{2147483648ULL};
            WriteRawText(scratch, doc.dump(2));
            ExpectLoadFailureKeepsBytes(fix.Repo, scratch, ErrorCode::InvalidArgument, "generation.seed", nullptr, "seed > INT_MAX");

            doc["settings"]["generation.seed"] = std::uint64_t{4294967296ULL};
            WriteRawText(scratch, doc.dump(2));
            ExpectLoadFailureKeepsBytes(fix.Repo, scratch, ErrorCode::InvalidArgument, "generation.seed", nullptr, "seed uint32 overflow");

            doc["settings"]["generation.seed"] = -1;
            WriteRawText(scratch, doc.dump(2));
            ExpectLoadFailureKeepsBytes(fix.Repo, scratch, ErrorCode::InvalidArgument, "generation.seed", nullptr, "seed negative");

            doc["settings"]["generation.seed"] = 2147483647;
            WriteRawText(scratch, doc.dump(2));
            Expect(fix.Repo.Load(scratch).HasValue(), "seed INT_MAX accepted");
        }
    }

    void TestDeterministicRepeatAndDefaultByteIdentity()
    {
        Fixture fix;
        const std::string assetBytes = ReadRawText(DefaultAssetPath());
        const std::filesystem::path outA = fix.UserDir / "a.recipe.json";
        const std::filesystem::path outB = fix.UserDir / "b.recipe.json";

        const auto saveDefault = fix.Repo.Save(outA, GenerationRecipe{}, false);
        Expect(saveDefault.HasValue(), "Save default succeeded");
        if (saveDefault.HasValue())
        {
            Expect(saveDefault.Value().BytesWritten == assetBytes.size(), "SaveReceipt.BytesWritten matches default byte size");
            Expect(saveDefault.Value().Overwritten == false, "SaveReceipt.Overwritten false for new target");
        }
        Expect(ReadRawText(outA) == assetBytes, "Save(GenerationRecipe{}) byte-identical to pinned default.recipe.json");

        GenerationRecipe expectedDefault{};
        for (int i = 0; i < 12; ++i)
        {
            const auto l1 = fix.Repo.Load(outA);
            Expect(l1.HasValue() && l1.Value() == expectedDefault, "repeat Load default equal");
            const auto s1 = fix.Repo.Save(outB, l1.HasValue() ? l1.Value() : GenerationRecipe{}, true);
            Expect(s1.HasValue(), "repeat Save overwrite=true succeeded");
            const auto l2 = fix.Repo.Load(outB);
            Expect(l2.HasValue() && l2.Value() == expectedDefault, "round-trip Load equal");
            Expect(ReadRawText(outB) == assetBytes, "repeat Save deterministic byte-identical output");

            const std::filesystem::path freshPath = fix.UserDir / ("fresh_" + std::to_string(i) + ".json");
            const auto sNew = fix.Repo.Save(freshPath, l1.HasValue() ? l1.Value() : GenerationRecipe{}, false);
            Expect(sNew.HasValue() && !sNew.Value().Overwritten, "repeat Save overwrite=false to fresh target");
            Expect(ReadRawText(freshPath) == assetBytes, "fresh overwrite=false bytes identical to default");
        }

        GenerationRecipe custom = expectedDefault;
        custom.Settings.Seed = 424242;
        custom.Settings.Count = 120000;
        custom.Settings.HeroCount = 300;
        custom.Settings.MinMagnitude = -0.75F;
        custom.Settings.BulgeWidth = 0.33F;
        custom.Settings.PopulationBias = -0.4F;
        Expect(fix.Repo.Save(outB, custom, true).HasValue(), "Save custom overwrite=true");
        Expect(fix.Repo.Load(outB).HasValue() && fix.Repo.Load(outB).Value() == custom, "custom reload equal");
        const std::string customBytes = ReadRawText(outB);
        for (int i = 0; i < 5; ++i)
        {
            Expect(fix.Repo.Save(outA, custom, true).HasValue(), "repeat custom Save");
            Expect(ReadRawText(outA) == customBytes, "custom repeat Save bytes deterministic");
        }

        const auto names = DirNames(fix.UserDir);
        Expect(names.size() == 14U, "only expected .json files remain and no leftover temp files after deterministic saves");
    }

    void TestCommentsAndDuplicateKeysParity()
    {
        Fixture fix;
        const std::filesystem::path path = fix.UserDir / "comments.recipe.json";
        const std::string asset = ReadRawText(DefaultAssetPath());

        std::string commented = "// top-level comment\n/* block\ncomment */\n" + asset;
        Expect(ReplaceOnce(commented, "\"settings\": {", "\"settings\": { /* inner comment */"), "insert inner comment");
        Expect(WriteRawText(path, commented), "write commented recipe");
        const auto loadedComments = fix.Repo.Load(path);
        Expect(loadedComments.HasValue() && loadedComments.Value() == GenerationRecipe{},
            "TheStars ignore_comments=true parity");

        std::string dupSeed = asset;
        Expect(ReplaceOnce(dupSeed, "\"generation.seed\": 12345", "\"generation.seed\": 111, \"generation.seed\": 222"),
            "insert duplicate seed");
        Expect(WriteRawText(path, dupSeed), "write duplicate seed recipe");
        const auto loadedDup = fix.Repo.Load(path);
        Expect(loadedDup.HasValue() && loadedDup.Value().Settings.Seed == 222,
            "nlohmann default duplicate last-wins for settings key");

        std::string dupRoot = asset;
        Expect(ReplaceOnce(dupRoot, "\"schemaVersion\": 1,", "\"schemaVersion\": 2, \"schemaVersion\": 1,"),
            "insert duplicate root schemaVersion");
        Expect(WriteRawText(path, dupRoot), "write duplicate root recipe");
        const auto loadedRootDup = fix.Repo.Load(path);
        Expect(loadedRootDup.HasValue(), "duplicate root last valid value loads");
    }

    void TestMalformedJsonAndConfinement()
    {
        Fixture fix;
        const std::filesystem::path path = fix.UserDir / "malformed.recipe.json";
        const std::vector<std::string> badDocs = {
            "",
            "   \n\t ",
            "{",
            "{\"schemaVersion\": 1,}",
            "{\"schemaVersion\": 1, \"algorithmVersion\": 1, \"settings\": {}",
            "[1, 2, 3]",
            "[]",
            "123",
            "\"string\"",
            "null",
            "true",
            ReadRawText(DefaultAssetPath()) + " trailing-garbage",
            std::string("{\"schemaVersion\": 1, \"x\": \"") + static_cast<char>(0xFF) + static_cast<char>(0xFE) + "\"}"
        };
        for (std::size_t i = 0; i < badDocs.size(); ++i)
        {
            const std::string& doc = badDocs[i];
            Expect(WriteRawText(path, doc), "write malformed fixture");
            ExpectLoadFailureKeepsBytes(
                fix.Repo, path, ErrorCode::InvalidArgument, "", nullptr, "malformed[" + std::to_string(i) + "]");
        }

        const std::filesystem::path missing = fix.UserDir / "does_not_exist.recipe.json";
        const auto missingRes = fix.Repo.Load(missing);
        Expect(missingRes.HasError() && missingRes.Error().Code == ErrorCode::NotFound && missingRes.Error().Path.has_value(),
            "missing file returns NotFound with Path");

        const auto dirRes = fix.Repo.Load(fix.UserDir);
        Expect(dirRes.HasError() && dirRes.Error().Code == ErrorCode::IsDirectory, "directory Load returns IsDirectory");

        const std::filesystem::path outsideFile = fix.OutsideDir / "outside.recipe.json";
        Expect(WriteRawText(outsideFile, ReadRawText(DefaultAssetPath())), "write outside fixture");
        const std::string outsideBefore = ReadRawText(outsideFile);
        const auto outsideLoad = fix.Repo.Load(outsideFile);
        Expect(outsideLoad.HasError() && outsideLoad.Error().Code == ErrorCode::OutsideRoot,
            "Load outside approved roots returns OutsideRoot");
        Expect(ReadRawText(outsideFile) == outsideBefore, "outside source bytes unchanged");

        const auto dotdotLoad = fix.Repo.Load(fix.UserDir / ".." / "outside" / "outside.recipe.json");
        Expect(dotdotLoad.HasError() && dotdotLoad.Error().Code == ErrorCode::OutsideRoot,
            "Load dot-dot escape returns OutsideRoot");

        const auto outsideSave = fix.Repo.Save(outsideFile, GenerationRecipe{}, true);
        Expect(outsideSave.HasError() && outsideSave.Error().Code == ErrorCode::OutsideRoot,
            "Save outside approved roots returns OutsideRoot");
        Expect(ReadRawText(outsideFile) == outsideBefore, "outside file not overwritten by Save");

        const auto dotdotSave = fix.Repo.Save(fix.UserDir / ".." / "outside" / "new_outside.json", GenerationRecipe{}, true);
        Expect(dotdotSave.HasError() && dotdotSave.Error().Code == ErrorCode::OutsideRoot,
            "Save dot-dot escape returns OutsideRoot");
        Expect(!std::filesystem::exists(fix.OutsideDir / "new_outside.json"), "dot-dot target not created");
    }

    void TestVersionRejections()
    {
        Fixture fix;
        const std::filesystem::path path = fix.UserDir / "versions.recipe.json";
        const json defaultJson = json::parse(ReadRawText(DefaultAssetPath()));
        const std::string unsupported = "UnsupportedVersion";

        struct VersionCase
        {
            const char* RootOrSettings;
            const char* Key;
            json Value;
            const char* ExpectedField;
        };
        const std::vector<VersionCase> versionCases = {
            {"root", "schemaVersion", json(0), "recipe.schemaVersion"},
            {"root", "schemaVersion", json(2), "recipe.schemaVersion"},
            {"root", "schemaVersion", json(-1), "recipe.schemaVersion"},
            {"root", "schemaVersion", json(std::numeric_limits<std::uint64_t>::max()), "recipe.schemaVersion"},
            {"root", "algorithmVersion", json(0), "recipe.algorithmVersion"},
            {"root", "algorithmVersion", json(2), "recipe.algorithmVersion"},
            {"root", "algorithmVersion", json(-1), "recipe.algorithmVersion"},
            {"settings", "generation.algorithmVersion", json(0), "recipe.algorithmVersion"},
            {"settings", "generation.algorithmVersion", json(2), "recipe.algorithmVersion"},
            {"settings", "generation.algorithmVersion", json(-1), "recipe.algorithmVersion"},
        };
        for (const auto& vc : versionCases)
        {
            json doc = defaultJson;
            if (std::string_view(vc.RootOrSettings) == "root")
            {
                doc[vc.Key] = vc.Value;
            }
            else
            {
                doc["settings"][vc.Key] = vc.Value;
            }
            Expect(WriteRawText(path, doc.dump(2)), "write version fixture");
            ExpectLoadFailureKeepsBytes(
                fix.Repo, path, ErrorCode::InvalidArgument, vc.ExpectedField, &unsupported, vc.Key);
        }

        const std::vector<json> nonInts = {json("1"), json(1.5), json(true), json(nullptr), json(1.0)};
        for (const char* rootKey : {"schemaVersion", "algorithmVersion"})
        {
            for (const json& v : nonInts)
            {
                json doc = defaultJson;
                doc[rootKey] = v;
                Expect(WriteRawText(path, doc.dump(2)), "write non-int root version");
                ExpectLoadFailureKeepsBytes(
                    fix.Repo, path, ErrorCode::InvalidArgument, rootKey, nullptr, rootKey);
            }
        }
        for (const json& v : nonInts)
        {
            json doc = defaultJson;
            doc["settings"]["generation.algorithmVersion"] = v;
            Expect(WriteRawText(path, doc.dump(2)), "write non-int settings version");
            ExpectLoadFailureKeepsBytes(
                fix.Repo, path, ErrorCode::InvalidArgument, "generation.algorithmVersion", nullptr, "settings.algorithmVersion");
        }
    }

    void TestMissingAndExtraKeys()
    {
        Fixture fix;
        const std::filesystem::path path = fix.UserDir / "keys.recipe.json";
        const json defaultJson = json::parse(ReadRawText(DefaultAssetPath()));

        for (const FieldSpec& spec : kFields)
        {
            json doc = defaultJson;
            const bool erased = doc["settings"].erase(spec.Key) == 1U;
            Expect(erased, std::string("erased settings key ") + spec.Key);
            Expect(WriteRawText(path, doc.dump(2)), "write missing settings key fixture");
            ExpectLoadFailureKeepsBytes(
                fix.Repo, path, ErrorCode::InvalidArgument, spec.Key, nullptr, spec.Key);
        }

        for (const char* rootKey : {"schemaVersion", "algorithmVersion", "settings"})
        {
            json doc = defaultJson;
            Expect(doc.erase(rootKey) == 1U, "erased root key");
            Expect(WriteRawText(path, doc.dump(2)), "write missing root key fixture");
            ExpectLoadFailureKeepsBytes(
                fix.Repo, path, ErrorCode::InvalidArgument, rootKey, nullptr, rootKey);
        }

        struct ExtraCase
        {
            const char* Target;
            const char* Key;
        };
        const std::vector<ExtraCase> extras = {
            {"root", "extraRoot"},
            {"root", "generation"},
            {"settings", "generation.extra"},
            {"settings", "generation"},
            {"settings", "seed"},
        };
        for (const auto& ex : extras)
        {
            json doc = defaultJson;
            if (std::string_view(ex.Target) == "root")
            {
                doc[ex.Key] = (std::string_view(ex.Key) == "generation") ? json::object() : json(1);
            }
            else
            {
                doc["settings"][ex.Key] = json::object();
            }
            Expect(WriteRawText(path, doc.dump(2)), "write extra key fixture");
            ExpectLoadFailureKeepsBytes(
                fix.Repo, path, ErrorCode::InvalidArgument, ex.Key, nullptr, ex.Key);
        }

        json nonObjSettings = defaultJson;
        nonObjSettings["settings"] = json::array({1, 2});
        Expect(WriteRawText(path, nonObjSettings.dump(2)), "write non-object settings");
        ExpectLoadFailureKeepsBytes(fix.Repo, path, ErrorCode::InvalidArgument, "settings", nullptr, "settings array");
    }

    void TestMagnitudeHeroAndRangeRules()
    {
        Fixture fix;
        const std::filesystem::path path = fix.UserDir / "ranges.recipe.json";
        const json defaultJson = json::parse(ReadRawText(DefaultAssetPath()));

        for (const FieldSpec& spec : kFields)
        {
            if (std::string_view(spec.Key) == "generation.algorithmVersion")
            {
                continue;
            }
            if (!spec.IsInteger)
            {
                const double width = spec.SchemaMax - spec.SchemaMin;
                const float below = static_cast<float>(spec.SchemaMin - width * 0.1);
                const float above = static_cast<float>(spec.SchemaMax + width * 0.1);
                for (float badVal : {below, above})
                {
                    json doc = defaultJson;
                    doc["settings"][spec.Key] = static_cast<double>(badVal);
                    Expect(WriteRawText(path, doc.dump(2)), "write float range fixture");
                    ExpectLoadFailureKeepsBytes(
                        fix.Repo, path, ErrorCode::InvalidArgument, spec.Key, nullptr, spec.Key);
                }
            }
            else
            {
                for (std::int64_t badVal : {static_cast<std::int64_t>(spec.SchemaMin) - 1,
                                            static_cast<std::int64_t>(spec.SchemaMax) + 1})
                {
                    json doc = defaultJson;
                    doc["settings"][spec.Key] = badVal;
                    Expect(WriteRawText(path, doc.dump(2)), "write int range fixture");
                    ExpectLoadFailureKeepsBytes(
                        fix.Repo, path, ErrorCode::InvalidArgument, spec.Key, nullptr, spec.Key);
                }
            }
        }

        {
            json doc = defaultJson;
            doc["settings"]["generation.count"] = 1;
            Expect(WriteRawText(path, doc.dump(2)), "count=1 hero cross-field fixture");
            ExpectLoadFailureKeepsBytes(
                fix.Repo, path, ErrorCode::InvalidArgument, "generation.heroCount", nullptr, "count=1 hero rule");
        }

        struct PairCase
        {
            int Count;
            int HeroCount;
            bool Valid;
        };
        const std::vector<PairCase> pairs = {
            {100, 25, true},
            {100, 26, false},
            {102, 25, true},
            {102, 26, false},
            {64, 16, true},
            {63, 16, false},
            {500000, 1024, true},
        };
        for (const PairCase& pc : pairs)
        {
            json doc = defaultJson;
            doc["settings"]["generation.count"] = pc.Count;
            doc["settings"]["generation.heroCount"] = pc.HeroCount;
            Expect(WriteRawText(path, doc.dump(2)), "write hero pair fixture");
            const auto res = fix.Repo.Load(path);
            if (pc.Valid)
            {
                Expect(res.HasValue(), "valid hero/count pair accepted");
            }
            else
            {
                ExpectLoadFailureKeepsBytes(
                    fix.Repo, path, ErrorCode::InvalidArgument, "generation.heroCount", nullptr, "invalid hero/count pair");
            }
        }

        GenerationRecipe minMagEdge = GenerationRecipe{};
        minMagEdge.Settings.MinMagnitude = -2.0F;
        minMagEdge.Settings.MaxMagnitude = 5.0F;
        Expect(RecipeValidator::Validate(minMagEdge).IsValid(), "MinMagnitude=-2 and MaxMagnitude=5 valid");

        GenerationRecipe maxMinEdge = GenerationRecipe{};
        maxMinEdge.Settings.MinMagnitude = 3.0F;
        maxMinEdge.Settings.MaxMagnitude = 12.0F;
        Expect(RecipeValidator::Validate(maxMinEdge).IsValid(), "MinMagnitude=3 and MaxMagnitude=12 valid");

        GenerationRecipe closeMag = GenerationRecipe{};
        closeMag.Settings.MinMagnitude = 3.0F;
        closeMag.Settings.MaxMagnitude = 4.0F;
        const auto closeReport = RecipeValidator::Validate(closeMag);
        bool foundSepError = false;
        for (const auto& e : closeReport.Errors)
        {
            if (e.Field == "generation.maxMagnitude")
            {
                foundSepError = true;
            }
        }
        Expect(foundSepError, "magnitude separation rule reported on generation.maxMagnitude");
    }

    void TestSaveRefusalAndOverwritePolicy()
    {
        Fixture fix;
        const std::filesystem::path target = fix.UserDir / "existing.recipe.json";
        const auto initial = fix.Repo.Save(target, GenerationRecipe{}, false);
        Expect(initial.HasValue(), "seed existing target");
        const std::string originalBytes = ReadRawText(target);

        struct InvalidRecipeCase
        {
            const char* Label;
            std::function<void(GenerationRecipe&)> Mutate;
            const char* ExpectedField;
        };
        const std::vector<InvalidRecipeCase> invalidCases = {
            {"schemaVersion 2", [](GenerationRecipe& r) { r.SchemaVersion = 2; }, "recipe.schemaVersion"},
            {"schemaVersion 0", [](GenerationRecipe& r) { r.SchemaVersion = 0; }, "recipe.schemaVersion"},
            {"root algorithmVersion 2", [](GenerationRecipe& r) { r.AlgorithmVersion = 2; }, "recipe.algorithmVersion"},
            {"nested algorithmVersion 2", [](GenerationRecipe& r) { r.Settings.AlgorithmVersion = 2; }, "generation.algorithmVersion"},
            {"seed -1", [](GenerationRecipe& r) { r.Settings.Seed = -1; }, "generation.seed"},
            {"count 0", [](GenerationRecipe& r) { r.Settings.Count = 0; }, "generation.count"},
            {"count 500001", [](GenerationRecipe& r) { r.Settings.Count = 500001; }, "generation.count"},
            {"heroCount 15", [](GenerationRecipe& r) { r.Settings.HeroCount = 15; }, "generation.heroCount"},
            {"heroCount 1025", [](GenerationRecipe& r) { r.Settings.HeroCount = 1025; }, "generation.heroCount"},
            {"hero cross-field", [](GenerationRecipe& r) { r.Settings.Count = 100; r.Settings.HeroCount = 26; }, "generation.heroCount"},
            {"minMagnitude below", [](GenerationRecipe& r) { r.Settings.MinMagnitude = -2.5F; }, "generation.minMagnitude"},
            {"minMagnitude above", [](GenerationRecipe& r) { r.Settings.MinMagnitude = 3.5F; }, "generation.minMagnitude"},
            {"maxMagnitude below", [](GenerationRecipe& r) { r.Settings.MaxMagnitude = 4.5F; }, "generation.maxMagnitude"},
            {"maxMagnitude above", [](GenerationRecipe& r) { r.Settings.MaxMagnitude = 12.5F; }, "generation.maxMagnitude"},
            {"NaN minMagnitude", [](GenerationRecipe& r) { r.Settings.MinMagnitude = std::numeric_limits<float>::quiet_NaN(); }, "generation.minMagnitude"},
            {"Inf maxMagnitude", [](GenerationRecipe& r) { r.Settings.MaxMagnitude = std::numeric_limits<float>::infinity(); }, "generation.maxMagnitude"},
            {"bulgeWidth out of range", [](GenerationRecipe& r) { r.Settings.BulgeWidth = 1.6F; }, "generation.bulgeWidth"},
            {"magnitudeBias out of range", [](GenerationRecipe& r) { r.Settings.MagnitudeBias = 0.6F; }, "generation.magnitudeBias"},
        };

        for (const auto& ic : invalidCases)
        {
            GenerationRecipe recipe = GenerationRecipe{};
            ic.Mutate(recipe);
            const auto namesBefore = DirNames(fix.UserDir);
            const auto res = fix.Repo.Save(target, recipe, true);
            Expect(res.HasError(), std::string("Save refused for ") + ic.Label);
            if (res.HasError())
            {
                Expect(res.Error().Code == ErrorCode::InvalidArgument, std::string("Save refusal InvalidArgument for ") + ic.Label);
                Expect(res.Error().Path.has_value(), "Save refusal has Path");
                Expect(res.Error().Field.has_value() && res.Error().Field.value() == ic.ExpectedField,
                    std::string("Save refusal Field for ") + ic.Label);
            }
            Expect(ReadRawText(target) == originalBytes, std::string("original bytes preserved for ") + ic.Label);
            Expect(DirNames(fix.UserDir) == namesBefore, std::string("no temp files for ") + ic.Label);
        }

        const auto refusedOverwrite = fix.Repo.Save(target, GenerationRecipe{}, false);
        Expect(refusedOverwrite.HasError() && refusedOverwrite.Error().Code == ErrorCode::OverwriteRefused,
            "overwrite=false refused on existing target with OverwriteRefused");
        Expect(ReadRawText(target) == originalBytes, "original bytes preserved on overwrite=false refusal");

        GenerationRecipe changed = GenerationRecipe{};
        changed.Settings.Seed = 5555;
        const auto allowedOverwrite = fix.Repo.Save(target, changed, true);
        Expect(allowedOverwrite.HasValue() && allowedOverwrite.Value().Overwritten &&
            allowedOverwrite.Value().BytesWritten == ReadRawText(target).size(),
            "overwrite=true succeeds with SaveReceipt metadata");
        Expect(fix.Repo.Load(target).HasValue() && fix.Repo.Load(target).Value() == changed, "overwritten content reloads");
    }

    void TestReadOnlyRootAndBuiltInProtection()
    {
        Fixture fix;
        const std::filesystem::path builtinAssetCopy = fix.BuiltinDir / "default.recipe.json";
        Expect(WriteRawText(builtinAssetCopy, ReadRawText(DefaultAssetPath())), "seed builtin copy");
        const std::string before = ReadRawText(builtinAssetCopy);

        const auto overwriteBuiltin = fix.Repo.Save(builtinAssetCopy, GenerationRecipe{}, true);
        Expect(overwriteBuiltin.HasError() && overwriteBuiltin.Error().Code == ErrorCode::ReadOnlyRoot,
            "Save over BuiltIn root refused with ReadOnlyRoot");
        Expect(ReadRawText(builtinAssetCopy) == before, "BuiltIn copy bytes unchanged");

        const std::filesystem::path newBuiltin = fix.BuiltinDir / "new_builtin.recipe.json";
        const auto saveNewBuiltin = fix.Repo.Save(newBuiltin, GenerationRecipe{}, true);
        Expect(saveNewBuiltin.HasError() && saveNewBuiltin.Error().Code == ErrorCode::ReadOnlyRoot,
            "Save new file in BuiltIn root refused");
        Expect(!std::filesystem::exists(newBuiltin), "new BuiltIn target not created");

        WindowsFileSystem realFs({{g_repoRoot / "assets" / "config", FileRootKind::BuiltIn, true}});
        AtomicFileWriter realWriter({{g_repoRoot / "assets" / "config", FileRootKind::BuiltIn, true}});
        JsonRecipeRepository realRepo(realFs, realWriter);
        const std::string realDefaultBefore = ReadRawText(DefaultAssetPath());
        const auto realSave = realRepo.Save(g_repoRoot / "assets" / "config" / "default.recipe.json", GenerationRecipe{}, true);
        Expect(realSave.HasError() && realSave.Error().Code == ErrorCode::ReadOnlyRoot,
            "real default.recipe.json protected by BuiltIn read-only root");
        Expect(ReadRawText(DefaultAssetPath()) == realDefaultBefore, "real default.recipe.json bytes unchanged");
        const std::filesystem::path realNew = g_repoRoot / "assets" / "config" / "c11_must_not_exist.json";
        const auto realNewSave = realRepo.Save(realNew, GenerationRecipe{}, true);
        Expect(realNewSave.HasError() && !std::filesystem::exists(realNew), "no file written into real BuiltIn assets dir");
    }

    struct FaultFlags
    {
        bool FailCreateNew = false;
        bool FailWrite = false;
        bool FailFlush = false;
        bool FailClose = false;
        bool FailMove = false;
    };

    FaultFlags g_faults;

    HANDLE WINAPI TestCreateFileW(
        LPCWSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security,
        DWORD disposition, DWORD flags, HANDLE templateFile)
    {
        if (g_faults.FailCreateNew && disposition == CREATE_NEW)
        {
            ::SetLastError(ERROR_ACCESS_DENIED);
            return INVALID_HANDLE_VALUE;
        }
        return ::CreateFileW(name, access, share, security, disposition, flags, templateFile);
    }

    BOOL WINAPI TestWriteFile(HANDLE file, LPCVOID buffer, DWORD toWrite, LPDWORD written, LPOVERLAPPED overlapped)
    {
        if (g_faults.FailWrite)
        {
            ::SetLastError(ERROR_DISK_FULL);
            return FALSE;
        }
        return ::WriteFile(file, buffer, toWrite, written, overlapped);
    }

    BOOL WINAPI TestFlushFileBuffers(HANDLE file)
    {
        if (g_faults.FailFlush)
        {
            ::SetLastError(ERROR_DISK_FULL);
            return FALSE;
        }
        return ::FlushFileBuffers(file);
    }

    BOOL WINAPI TestCloseHandle(HANDLE file)
    {
        if (g_faults.FailClose)
        {
            ::CloseHandle(file);
            ::SetLastError(ERROR_INVALID_HANDLE);
            return FALSE;
        }
        return ::CloseHandle(file);
    }

    BOOL WINAPI TestMoveFileExW(LPCWSTR from, LPCWSTR to, DWORD flags)
    {
        if (g_faults.FailMove)
        {
            ::SetLastError(ERROR_ACCESS_DENIED);
            return FALSE;
        }
        return ::MoveFileExW(from, to, flags);
    }

    AtomicFileOps FaultyOps()
    {
        AtomicFileOps ops;
        ops.CreateFileW = &TestCreateFileW;
        ops.WriteFile = &TestWriteFile;
        ops.FlushFileBuffers = &TestFlushFileBuffers;
        ops.CloseHandle = &TestCloseHandle;
        ops.MoveFileExW = &TestMoveFileExW;
        return ops;
    }

    void TestAtomicFaultInjectionAndTempCleanup()
    {
        Fixture fix;
        const std::filesystem::path target = fix.UserDir / "atomic_target.recipe.json";
        const auto seed = fix.Repo.Save(target, GenerationRecipe{}, false);
        Expect(seed.HasValue(), "seed atomic target");

        GenerationRecipe modified = GenerationRecipe{};
        modified.Settings.Seed = 777777;

        struct FaultCase
        {
            const char* Name;
            bool FaultFlags::* Flag;
            ErrorCode Expected;
        };
        const std::vector<FaultCase> cases = {
            {"temp-create", &FaultFlags::FailCreateNew, ErrorCode::TempCreateFailed},
            {"write", &FaultFlags::FailWrite, ErrorCode::WriteFailed},
            {"flush", &FaultFlags::FailFlush, ErrorCode::FlushFailed},
            {"close", &FaultFlags::FailClose, ErrorCode::CloseFailed},
            {"replace", &FaultFlags::FailMove, ErrorCode::ReplaceFailed},
        };

        const AtomicFileOps ops = FaultyOps();
        const std::vector<ApprovedRoot> roots = {{fix.UserDir, FileRootKind::Settings, false}};
        AtomicFileWriter faultyWriter(roots, ops);
        WindowsFileSystem fs(roots);
        JsonRecipeRepository faultyRepo(fs, faultyWriter);

        for (const auto& fc : cases)
        {
            const std::string beforeBytes = ReadRawText(target);
            const auto namesBefore = DirNames(fix.UserDir);
            g_faults = FaultFlags{};
            g_faults.*(fc.Flag) = true;

            const auto overRes = faultyRepo.Save(target, modified, true);
            Expect(overRes.HasError(), std::string("fault Save over existing fails: ") + fc.Name);
            if (overRes.HasError())
            {
                Expect(overRes.Error().Code == fc.Expected, std::string("fault code match: ") + fc.Name);
                Expect(overRes.Error().Path.has_value(), "fault Error.Path set");
            }
            Expect(ReadRawText(target) == beforeBytes, std::string("original bytes intact on fault: ") + fc.Name);

            const std::filesystem::path newTarget = fix.UserDir / ("new_" + std::string(fc.Name) + ".json");
            const auto newRes = faultyRepo.Save(newTarget, modified, false);
            Expect(newRes.HasError(), std::string("fault Save to new path fails: ") + fc.Name);
            Expect(!std::filesystem::exists(newTarget), std::string("new target absent after fault: ") + fc.Name);
            Expect(DirNames(fix.UserDir) == namesBefore, std::string("no temp leftovers after fault: ") + fc.Name);
            g_faults = FaultFlags{};
        }

        const std::string beforeShareLock = ReadRawText(target);
        const auto namesBeforeLock = DirNames(fix.UserDir);
        HANDLE locked = ::CreateFileW(
            target.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        Expect(locked != INVALID_HANDLE_VALUE, "open sharing-locked handle without FILE_SHARE_DELETE");
        const auto lockedRes = fix.Repo.Save(target, modified, true);
        if (locked != INVALID_HANDLE_VALUE)
        {
            ::CloseHandle(locked);
        }
        Expect(lockedRes.HasError() && lockedRes.Error().Code == ErrorCode::ReplaceFailed,
            "real MoveFileExW sharing failure returns ReplaceFailed");
        Expect(ReadRawText(target) == beforeShareLock, "original bytes intact after real replace failure");
        Expect(DirNames(fix.UserDir) == namesBeforeLock, "no temp leftovers after real replace failure");

        Expect(fix.Repo.Load(target).HasValue() && fix.Repo.Load(target).Value() == GenerationRecipe{},
            "target still loads original recipe after all failed saves");
    }

    void TestInterfacePolymorphismAndSettingsRoundTrip()
    {
        Fixture fix;
        IRecipeRepository* base = &fix.Repo;
        const std::filesystem::path path = fix.UserDir / "poly.recipe.json";

        GenerationRecipe recipe{};
        recipe.Settings.Seed = 2026;
        recipe.Settings.ColorSaturation = 1.75F;
        const auto s1 = base->Save(path, recipe);
        Expect(s1.HasValue() && !s1.Value().Overwritten, "polymorphic Save new target with default overwrite");
        recipe.Settings.Seed = 2027;
        const auto s2 = base->Save(path, recipe);
        Expect(s2.HasValue() && s2.Value().Overwritten, "polymorphic Save default overwrite=true replaces existing");
        const auto l = base->Load(path);
        Expect(l.HasValue() && l.Value() == recipe, "polymorphic Load matches");
    }
}

int main(int argc, char** argv)
{
    if (argc > 1)
    {
        g_repoRoot = std::filesystem::path(argv[1]);
    }
    else
    {
#ifdef STARRYSKIES_SOURCE_DIR
        g_repoRoot = std::filesystem::path(STARRYSKIES_SOURCE_DIR);
#else
        g_repoRoot = std::filesystem::current_path();
#endif
    }

    std::cout << "C11 JsonRecipeRepositoryTests root: " << g_repoRoot.string() << '\n';

    RunCase("DefaultAssetAndSchemaAll22Keys", &TestDefaultAssetAndSchema);
    RunCase("PerFieldMappingAndJsonTypes", &TestPerFieldMappingAndJsonTypes);
    RunCase("DeterministicRepeatAndDefaultByteIdentity", &TestDeterministicRepeatAndDefaultByteIdentity);
    RunCase("CommentsAndDuplicateKeysParity", &TestCommentsAndDuplicateKeysParity);
    RunCase("MalformedJsonAndConfinement", &TestMalformedJsonAndConfinement);
    RunCase("VersionRejections", &TestVersionRejections);
    RunCase("MissingAndExtraKeys", &TestMissingAndExtraKeys);
    RunCase("MagnitudeHeroAndRangeRules", &TestMagnitudeHeroAndRangeRules);
    RunCase("SaveRefusalAndOverwritePolicy", &TestSaveRefusalAndOverwritePolicy);
    RunCase("ReadOnlyRootAndBuiltInProtection", &TestReadOnlyRootAndBuiltInProtection);
    RunCase("AtomicFaultInjectionAndTempCleanup", &TestAtomicFaultInjectionAndTempCleanup);
    RunCase("InterfacePolymorphismAndSettingsRoundTrip", &TestInterfacePolymorphismAndSettingsRoundTrip);

    std::cout << "SUMMARY: cases=" << g_casesPassed << "/" << g_casesRun
              << " checks=" << (g_checks - g_failures) << "/" << g_checks
              << " failures=" << g_failures << '\n';
    return g_failures == 0 ? 0 : 1;
}
