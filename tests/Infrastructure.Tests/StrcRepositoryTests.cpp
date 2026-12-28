#include "Application/Catalog/ICatalogRepository.h"
#include "Application/Persistence/IAtomicFileWriter.h"
#include "Application/Persistence/IFileSystem.h"
#include "Application/Persistence/Result.h"
#include "Infrastructure/Catalog/StrcCatalogRepository.h"
#include "Infrastructure/Persistence/AtomicFileWriter.h"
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

#include <array>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
    using namespace StarrySkies;

    static_assert(std::is_base_of_v<ICatalogRepository, StrcCatalogRepository>);
    static_assert(std::is_same_v<decltype(&ICatalogRepository::Load), Result<Catalog> (ICatalogRepository::*)(const std::filesystem::path&) const>);
    static_assert(std::is_same_v<decltype(&ICatalogRepository::Save), Result<SaveReceipt> (ICatalogRepository::*)(const std::filesystem::path&, const Catalog&, bool) const>);
    static_assert(std::is_same_v<decltype(&ICatalogRepository::Enumerate), Result<CatalogSummaryList> (ICatalogRepository::*)(const std::filesystem::path&) const>);
    static_assert(std::is_same_v<decltype(&ICatalogRepository::Delete), Result<Unit> (ICatalogRepository::*)(const std::filesystem::path&)>);
    static_assert(std::is_same_v<CatalogSummaryList, std::vector<CatalogMetadataEntry>>);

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

    struct TempTree
    {
        std::filesystem::path Path;

        TempTree()
        {
            static unsigned long long sequence = 0;
            const auto id = static_cast<unsigned long long>(::GetCurrentProcessId()) * 10000ULL +
                (++sequence % 10000ULL) + static_cast<unsigned long long>(
                    std::chrono::steady_clock::now().time_since_epoch().count() % 9973);
            Path = std::filesystem::temp_directory_path() / ("StarrySkiesC09_" + std::to_string(id));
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

    std::filesystem::path SourceRoot()
    {
#ifdef STARRYSKIES_SOURCE_DIR
        return std::filesystem::path(STARRYSKIES_SOURCE_DIR);
#else
        return std::filesystem::path(".");
#endif
    }

    std::vector<std::byte> ReadAllBytes(const std::filesystem::path& path)
    {
        std::ifstream stream(path, std::ios::binary | std::ios::ate);
        if (!stream)
        {
            return {};
        }
        const std::streamoff size = static_cast<std::streamoff>(stream.tellg());
        if (size <= 0)
        {
            return {};
        }
        std::vector<std::byte> bytes(static_cast<std::size_t>(size));
        stream.seekg(0, std::ios::beg);
        stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size));
        if (stream.gcount() != static_cast<std::streamsize>(size))
        {
            return {};
        }
        return bytes;
    }

    bool WriteRawBytes(const std::filesystem::path& path, const std::vector<std::byte>& bytes)
    {
        std::ofstream stream(path, std::ios::binary | std::ios::trunc);
        if (!stream)
        {
            return false;
        }
        stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        stream.flush();
        return stream.good();
    }

    std::size_t DirectoryEntryCount(const std::filesystem::path& dir)
    {
        std::size_t count = 0;
        std::error_code ec;
        for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        {
            ++count;
        }
        return count;
    }

    std::size_t TempFileCount(const std::filesystem::path& dir)
    {
        std::size_t count = 0;
        std::error_code ec;
        for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        {
            if (it->path().extension() == L".tmp")
            {
                ++count;
            }
        }
        return count;
    }

    void PutU16(std::vector<std::byte>& out, std::size_t offset, std::uint16_t value)
    {
        out[offset] = static_cast<std::byte>(value & 0xFFu);
        out[offset + 1] = static_cast<std::byte>((value >> 8) & 0xFFu);
    }

    void PutU32(std::vector<std::byte>& out, std::size_t offset, std::uint32_t value)
    {
        out[offset] = static_cast<std::byte>(value & 0xFFu);
        out[offset + 1] = static_cast<std::byte>((value >> 8) & 0xFFu);
        out[offset + 2] = static_cast<std::byte>((value >> 16) & 0xFFu);
        out[offset + 3] = static_cast<std::byte>((value >> 24) & 0xFFu);
    }

    void PutI32(std::vector<std::byte>& out, std::size_t offset, std::int32_t value)
    {
        PutU32(out, offset, static_cast<std::uint32_t>(value));
    }

    void PutF32(std::vector<std::byte>& out, std::size_t offset, float value)
    {
        PutU32(out, offset, std::bit_cast<std::uint32_t>(value));
    }

    std::uint16_t GetU16(const std::vector<std::byte>& data, std::size_t offset)
    {
        return static_cast<std::uint16_t>(
            std::to_integer<std::uint32_t>(data[offset]) |
            (std::to_integer<std::uint32_t>(data[offset + 1]) << 8));
    }

    struct FixtureStar
    {
        std::int32_t Hip = 100;
        float Distance = 10.0F;
        std::int32_t Spectral = 2;
        std::uint32_t Flags = 0;
        float DirX = 1.0F;
        float DirY = 0.0F;
        float DirZ = 0.0F;
        float Magnitude = 1.0F;
        float R = 1.0F;
        float G = 0.9F;
        float B = 0.8F;
        float Temperature = 5000.0F;
    };

    std::vector<std::byte> BuildStrcBytes(
        std::uint16_t version,
        std::uint16_t headerFlags,
        EulerDegrees rotation,
        const std::string& name,
        const std::string& date,
        std::int32_t seed,
        const std::array<float, 8>& params,
        const std::vector<FixtureStar>& stars,
        std::optional<std::int32_t> heroCountOverride = std::nullopt)
    {
        const std::size_t headerSize = 256;
        const std::size_t recordSize = 48;
        std::vector<std::byte> out(headerSize + stars.size() * recordSize, std::byte{0});

        PutU32(out, 0, 0x53545243u);
        PutU16(out, 4, version);
        PutU16(out, 6, headerFlags);
        PutI32(out, 8, static_cast<std::int32_t>(stars.size()));
        std::uint32_t heroes = 0;
        for (const auto& star : stars)
        {
            if ((star.Flags & 1u) != 0u)
            {
                ++heroes;
            }
        }
        const std::int32_t heroCount = heroCountOverride.value_or(static_cast<std::int32_t>(heroes));
        PutI32(out, 12, heroCount);
        PutI32(out, 16, seed);
        for (std::size_t i = 0; i < 8; ++i)
        {
            PutF32(out, 20 + i * 4, params[i]);
        }

        std::size_t nameOffset = 52;
        std::size_t dateOffset = 116;
        if (version >= 5)
        {
            PutF32(out, 52, rotation.X);
            PutF32(out, 56, rotation.Y);
            PutF32(out, 60, rotation.Z);
            nameOffset = 64;
            dateOffset = 128;
        }

        for (std::size_t i = 0; i < name.size() && i < 63; ++i)
        {
            out[nameOffset + i] = static_cast<std::byte>(static_cast<unsigned char>(name[i]));
        }
        for (std::size_t i = 0; i < date.size() && i < 31; ++i)
        {
            out[dateOffset + i] = static_cast<std::byte>(static_cast<unsigned char>(date[i]));
        }

        for (std::size_t i = 0; i < stars.size(); ++i)
        {
            const FixtureStar& star = stars[i];
            const std::size_t base = headerSize + i * recordSize;
            PutI32(out, base + 0, star.Hip);
            PutF32(out, base + 4, star.Distance);
            PutI32(out, base + 8, star.Spectral);
            PutU32(out, base + 12, star.Flags);
            PutF32(out, base + 16, star.DirX);
            PutF32(out, base + 20, star.DirY);
            PutF32(out, base + 24, star.DirZ);
            PutF32(out, base + 28, star.Magnitude);
            PutF32(out, base + 32, star.R);
            PutF32(out, base + 36, star.G);
            PutF32(out, base + 40, star.B);
            PutF32(out, base + 44, star.Temperature);
        }
        return out;
    }

    Catalog MakeSampleCatalog(CatalogOrigin origin = CatalogOrigin::Procedural)
    {
        Catalog catalog;
        catalog.Id = CatalogId{123456789ULL, 987654321ULL};
        catalog.Metadata.DisplayName = "Sample";
        catalog.Metadata.Origin = origin;
        catalog.Metadata.ReadOnly = false;
        catalog.Metadata.HasCustomName = true;
        catalog.Metadata.HeroCount = 1;
        catalog.Metadata.GenerationSeed = -777;
        catalog.Metadata.GenerationParams = {-2.0F, 12.0F, 0.3F, 0.4F, -0.2F, 0.9F, 0.1F, 0.8F};
        catalog.Metadata.Rotation = EulerDegrees{15.0F, 45.0F, 90.0F};
        catalog.Metadata.CreatedUtc = "2026-12-24T02:00:00Z";

        StarRecord s0;
        s0.Id = SourceRecordId{origin, 1001};
        s0.DistancePc = 12.5F;
        s0.Spectral = 4;
        s0.Hero = true;
        s0.Direction = Vector3{1.0F, 0.0F, 0.0F};
        s0.ApparentMagnitude = 0.5F;
        s0.Color = Color3{1.0F, 0.9F, 0.8F};
        s0.TemperatureK = 5800.0F;

        StarRecord s1;
        s1.Id = SourceRecordId{origin, 1002};
        s1.DistancePc = 0.0F;
        s1.Spectral = 5;
        s1.Hero = false;
        s1.Direction = Vector3{0.0F, 1.0F, 0.0F};
        s1.ApparentMagnitude = 3.25F;
        s1.Color = Color3{1.0F, 0.6F, 0.3F};
        s1.TemperatureK = 4100.0F;

        StarRecord s2;
        s2.Id = SourceRecordId{origin, 1003};
        s2.DistancePc = 42.0F;
        s2.Spectral = 255;
        s2.Hero = false;
        s2.Direction = Vector3{0.0F, 0.0F, 1.0F};
        s2.ApparentMagnitude = -1.0F;
        s2.Color = Color3{0.7F, 0.8F, 1.25F};
        s2.TemperatureK = 9000.0F;

        catalog.Stars = {s0, s1, s2};
        return catalog;
    }

    bool PersistedCatalogEquals(const Catalog& lhs, const Catalog& rhs)
    {
        const CatalogMetadata& a = lhs.Metadata;
        const CatalogMetadata& b = rhs.Metadata;
        const bool metadataEqual =
            a.DisplayName == b.DisplayName &&
            a.Origin == b.Origin &&
            a.ReadOnly == b.ReadOnly &&
            a.HasCustomName == b.HasCustomName &&
            a.HeroCount == b.HeroCount &&
            a.GenerationSeed == b.GenerationSeed &&
            a.GenerationParams == b.GenerationParams &&
            a.Rotation == b.Rotation &&
            a.CreatedUtc == b.CreatedUtc &&
            a.SourceName == b.SourceName &&
            a.SourceVersion == b.SourceVersion &&
            a.DataLicense == b.DataLicense;
        return metadataEqual && lhs.Stars == rhs.Stars;
    }

    struct RepoFixture
    {
        TempTree Tree;
        std::filesystem::path UserDir;
        std::filesystem::path BuiltInDir;
        std::filesystem::path OutsideDir;
        std::vector<ApprovedRoot> Roots;
        WindowsFileSystem FileSystem;
        AtomicFileWriter Writer;

        RepoFixture()
            : UserDir(Tree.Path / "user")
            , BuiltInDir(Tree.Path / "builtin")
            , OutsideDir(Tree.Path / "outside")
            , Roots({
                ApprovedRoot{Tree.Path / "builtin", FileRootKind::BuiltIn, true},
                ApprovedRoot{Tree.Path / "user", FileRootKind::UserCatalog, false}})
            , FileSystem(Roots)
            , Writer(Roots)
        {
            std::filesystem::create_directories(UserDir);
            std::filesystem::create_directories(BuiltInDir);
            std::filesystem::create_directories(OutsideDir);
        }

        StrcCatalogRepository Repo()
        {
            return StrcCatalogRepository(FileSystem, Writer);
        }

        bool WriteViaWriter(const std::filesystem::path& path, const std::vector<std::byte>& bytes, bool overwrite = false)
        {
            auto result = Writer.WriteAtomic(path, std::span<const std::byte>(bytes), overwrite);
            return result.HasValue();
        }
    };

    void ExpectInvalidLoad(
        StrcCatalogRepository& repo,
        AtomicFileWriter& writer,
        const std::filesystem::path& path,
        const std::vector<std::byte>& bytes,
        const std::string& expectedField)
    {
        auto writeResult = writer.WriteAtomic(path, std::span<const std::byte>(bytes), false);
        Expect(writeResult.HasValue(), "fixture atomic write succeeded for " + path.filename().string());
        if (!writeResult.HasValue())
        {
            return;
        }

        auto loaded = repo.Load(path);
        Expect(loaded.HasError(), "Load rejected invalid data: " + path.filename().string());
        if (!loaded.HasError())
        {
            return;
        }
        Expect(loaded.Error().Code == ErrorCode::InvalidArgument, "Load error maps to InvalidArgument");
        Expect(loaded.Error().Field.has_value(), "Load error has Field");
        Expect(loaded.Error().Path.has_value(), "Load error has Path");
        if (loaded.Error().Field.has_value())
        {
            Expect(loaded.Error().Field.value() == expectedField,
                "Load error Field matches (" + loaded.Error().Field.value() + " vs " + expectedField + ")");
        }

        auto again = repo.Load(path);
        Expect(again.HasError(), "Invalid Load never mutates source into valid state");
        Expect(ReadAllBytes(path) == bytes, "Invalid Load leaves source bytes unchanged");
    }

    void CaseInterfaceContract()
    {
        CatalogMetadataEntry entry{std::filesystem::path(L"a.bin"), CatalogMetadata{}};
        CatalogSummaryList list{entry};
        Expect(list.size() == 1 && list[0].Path == std::filesystem::path(L"a.bin"), "CatalogSummaryList holds CatalogMetadataEntry values");
        Expect(entry == list[0], "CatalogMetadataEntry default equality");
    }

    void CaseRealSkyLoadAndProtection()
    {
        TempTree temp;
        const std::filesystem::path userDir = temp.Path / "user";
        const std::filesystem::path builtInDir = SourceRoot() / "assets" / "catalogs";
        std::filesystem::create_directories(userDir);
        const std::filesystem::path canonicalBuiltIn = std::filesystem::canonical(builtInDir);

        std::vector<ApprovedRoot> roots = {
            ApprovedRoot{canonicalBuiltIn, FileRootKind::BuiltIn, true},
            ApprovedRoot{userDir, FileRootKind::UserCatalog, false}};
        WindowsFileSystem fs(roots);
        AtomicFileWriter writer(roots);
        StrcCatalogRepository repo(fs, writer);

        const std::filesystem::path realSkyPath = canonicalBuiltIn / "RealSky.bin";
        const std::vector<std::byte> originalBytes = ReadAllBytes(realSkyPath);
        Expect(originalBytes.size() == 5251456u, "RealSky pin byte size is 5251456");

        auto loaded = repo.Load(realSkyPath);
        Expect(loaded.HasValue(), "RealSky pin loads successfully");
        if (!loaded.HasValue())
        {
            return;
        }
        const Catalog& catalog = loaded.Value();
        Expect(catalog.Stars.size() == 109400u, "RealSky has 109400 star records");
        Expect(catalog.Metadata.HeroCount == 492u, "RealSky metadata HeroCount is 492");
        std::size_t heroes = 0;
        for (const auto& star : catalog.Stars)
        {
            if (star.Hero)
            {
                ++heroes;
            }
        }
        Expect(heroes == 492u, "RealSky has 492 hero-flagged star records");
        Expect(catalog.Metadata.Origin == CatalogOrigin::Hyg, "RealSky Origin is Hyg");
        Expect(catalog.Metadata.ReadOnly, "RealSky ReadOnly flag is set");
        Expect(catalog.Metadata.HasCustomName, "RealSky HasCustomName flag is set");
        Expect(catalog.Metadata.DisplayName == "HYG v42 Full Catalog (Real Sky)", "RealSky display name matches pin");
        Expect(catalog.Metadata.CreatedUtc == "2026-12-24T00:00:00Z", "RealSky CreatedUtc matches pin");
        Expect(catalog.Metadata.GenerationSeed == 42, "RealSky GenerationSeed is 42");
        Expect(catalog.Metadata.Rotation == EulerDegrees{359.46727375040643F, 8.302044244657578F, 301.2155628133704F},
            "RealSky aligned rotation matches the sky-aware proper Stellarium fit");
        const auto sirius = std::find_if(catalog.Stars.begin(), catalog.Stars.end(), [](const StarRecord& star) {
            return star.Id.Origin == CatalogOrigin::Hyg && star.Id.Value == 32349;
        });
        Expect(sirius != catalog.Stars.end() && sirius->Direction == Vector3{-0.18745547533035278F, 0.9392174482345581F, -0.2876300811767578F},
            "RealSky restores the original HYG handedness for Sirius");
        Expect(catalog.Metadata.SourceName.empty() && catalog.Metadata.SourceVersion.empty() && catalog.Metadata.DataLicense.empty(),
            "RealSky non-STRC attribution metadata fields are empty on load");
        Expect(catalog.Id == CatalogId{0, 0}, "RealSky runtime CatalogId is {0,0}");
        Expect(catalog.SourcePath == fs.Canonical(realSkyPath).Value().Path, "RealSky SourcePath set to canonical path");

        auto deleteBuiltIn = repo.Delete(realSkyPath);
        Expect(deleteBuiltIn.HasError(), "BuiltIn RealSky deletion is refused");
        if (deleteBuiltIn.HasError())
        {
            Expect(deleteBuiltIn.Error().Code == ErrorCode::PermissionDenied || deleteBuiltIn.Error().Code == ErrorCode::ReadOnlyRoot,
                "BuiltIn RealSky deletion refused with PermissionDenied or ReadOnlyRoot");
        }
        Expect(ReadAllBytes(realSkyPath) == originalBytes, "RealSky bytes unchanged after refused Delete");

        const std::filesystem::path saveAsPath = userDir / "RealSkyCopy.bin";
        auto savedAs = repo.Save(saveAsPath, catalog);
        Expect(savedAs.HasValue(), "Save As of RealSky to new user path is allowed despite ReadOnly metadata");
        if (savedAs.HasValue())
        {
            Expect(savedAs.Value().BytesWritten == 5251456u && !savedAs.Value().Overwritten, "Save As receipt size/Overwritten correct");
            auto reloaded = repo.Load(saveAsPath);
            Expect(reloaded.HasValue(), "Saved RealSky copy reloads");
            if (reloaded.HasValue())
            {
                Expect(PersistedCatalogEquals(catalog, reloaded.Value()), "RealSky stars and persisted metadata round-trip byte-identically");
                Expect(reloaded.Value().SourcePath == fs.Canonical(saveAsPath).Value().Path, "Reloaded copy SourcePath is its own path");
            }

            const std::vector<std::byte> copyBytesBefore = ReadAllBytes(saveAsPath);
            auto overwriteProtected = repo.Save(saveAsPath, MakeSampleCatalog(CatalogOrigin::Hyg), true);
            Expect(overwriteProtected.HasError(), "Overwrite of ReadOnly-protected copy is refused");
            if (overwriteProtected.HasError())
            {
                Expect(overwriteProtected.Error().Code == ErrorCode::PermissionDenied, "Protected overwrite returns PermissionDenied");
            }
            Expect(ReadAllBytes(saveAsPath) == copyBytesBefore, "Protected target bytes preserved after refused overwrite");

            auto deleteProtected = repo.Delete(saveAsPath);
            Expect(deleteProtected.HasError(), "Delete of ReadOnly-protected user catalog is refused");
            if (deleteProtected.HasError())
            {
                Expect(deleteProtected.Error().Code == ErrorCode::PermissionDenied, "Protected Delete returns PermissionDenied");
            }
            Expect(ReadAllBytes(saveAsPath) == copyBytesBefore, "Protected copy bytes unchanged after refused Delete");
        }

        auto saveIntoBuiltIn = repo.Save(canonicalBuiltIn / "ShouldNeverExistC09.bin", catalog);
        Expect(saveIntoBuiltIn.HasError(), "Save into BuiltIn root is refused");
        Expect(!fs.Exists(canonicalBuiltIn / "ShouldNeverExistC09.bin"), "Refused BuiltIn save created no file");
        Expect(ReadAllBytes(realSkyPath) == originalBytes, "RealSky asset still byte-identical at end of test");
    }

    void CaseV4V5V6RoundTrip()
    {
        RepoFixture fixture;
        StrcCatalogRepository repo = fixture.Repo();

        const std::array<float, 8> params{-3.0F, 11.0F, 0.25F, 0.5F, -0.75F, 1.5F, 0.125F, 0.75F};
        std::vector<FixtureStar> starsV4 = {
            FixtureStar{101, 0.0F, 2, 1, 1.0F, 0.0F, 0.0F, 0.5F, 1.0F, 0.9F, 0.8F, 5800.0F},
            FixtureStar{0, 25.0F, 5, 0, 0.0F, 1.0F, 0.0F, 2.0F, 1.0F, 0.7F, 0.4F, 4500.0F},
            FixtureStar{103, 50.0F, 255, 0, 0.0F, 0.0F, 1.0F, 4.0F, 0.5F, 0.6F, 1.0F, 8000.0F}};
        auto v4Bytes = BuildStrcBytes(4, 2, EulerDegrees{99.0F, 88.0F, 77.0F}, "V4 Catalog", "2026-12-20T01:02:03Z", 77, params, starsV4);
        const std::filesystem::path v4Path = fixture.UserDir / "v4.bin";
        Expect(fixture.WriteViaWriter(v4Path, v4Bytes), "v4 fixture written");
        auto v4Loaded = repo.Load(v4Path);
        Expect(v4Loaded.HasValue(), "v4 catalog loads");
        if (v4Loaded.HasValue())
        {
            Expect(v4Loaded.Value().Metadata.Rotation == EulerDegrees{0.0F, 0.0F, 0.0F}, "v4 decodes rotation to (0,0,0)");
            Expect(v4Loaded.Value().Metadata.Origin == CatalogOrigin::Hyg, "v4 decodes Origin Hyg");
            Expect(v4Loaded.Value().Metadata.HasCustomName && !v4Loaded.Value().Metadata.ReadOnly, "v4 flags decoded");
            Expect(v4Loaded.Value().Metadata.HeroCount == 1, "v4 hero count decoded");
            Expect(v4Loaded.Value().Stars.size() == 3 && v4Loaded.Value().Stars[1].Id.Value == (std::uint64_t{1} << 63 | 1ULL),
                "v4 zero-HIP record gets synthesized ordinal SourceRecordId");
            Expect(v4Loaded.Value().Stars[0].DistancePc == 0.0F && v4Loaded.Value().Stars[1].DistancePc == 25.0F &&
                   v4Loaded.Value().Stars[1].Spectral == 5, "v4 unknown distance maps to 0");

            const std::filesystem::path v4Out = fixture.UserDir / "v4_saved.bin";
            auto saved = repo.Save(v4Out, v4Loaded.Value());
            Expect(saved.HasValue(), "v4-loaded catalog saves as v6");
            if (saved.HasValue())
            {
                Expect(saved.Value().BytesWritten == 256u + 3u * 48u, "v4 saved byte count matches header+records");
                const auto raw = ReadAllBytes(v4Out);
                Expect(GetU16(raw, 4) == 6, "Saved output header version is 6");
                auto v6Again = repo.Load(v4Out);
                Expect(v6Again.HasValue() && PersistedCatalogEquals(v4Loaded.Value(), v6Again.Value()),
                    "v4 fixture -> v6 Save -> Load preserves all persisted fields");
            }

            auto savedAgain = repo.Save(v4Path, v4Loaded.Value(), true);
            Expect(savedAgain.HasValue() && savedAgain.Value().Overwritten, "Explicit overwrite=true replaces non-protected target");
            const auto replacedRaw = ReadAllBytes(v4Path);
            Expect(GetU16(replacedRaw, 4) == 6, "Overwritten v4 file on disk is now version 6");
            Expect(savedAgain.HasValue() && savedAgain.Value().BytesWritten == 256u + 3u * 48u, "Replacement receipt BytesWritten exact");
        }

        std::vector<FixtureStar> starsV5 = {
            FixtureStar{201, 15.0F, 0, 1, 0.0F, 0.0F, 1.0F, -0.5F, 1.1F, 1.2F, 1.3F, 12000.0F},
            FixtureStar{202, 30.0F, 7, 0, 1.0F, 0.0F, 0.0F, 5.5F, 0.9F, 0.7F, 0.5F, 3500.0F}};
        auto v5Bytes = BuildStrcBytes(5, 1, EulerDegrees{12.5F, 33.25F, 77.0F}, "V5 Catalog", "2026-12-21T04:05:06Z", -55, params, starsV5);
        const std::filesystem::path v5Path = fixture.UserDir / "v5.bin";
        Expect(fixture.WriteViaWriter(v5Path, v5Bytes), "v5 fixture written");
        auto v5Loaded = repo.Load(v5Path);
        Expect(v5Loaded.HasValue(), "v5 catalog loads");
        if (v5Loaded.HasValue())
        {
            Expect(v5Loaded.Value().Metadata.Rotation == EulerDegrees{12.5F, 33.25F, 77.0F}, "v5 rotation decoded");
            Expect(v5Loaded.Value().Metadata.ReadOnly && !v5Loaded.Value().Metadata.HasCustomName, "v5 ReadOnly flag decoded");
            Expect(v5Loaded.Value().Stars[0].Color.R == 1.1F && v5Loaded.Value().Stars[0].Color.B == 1.3F, "v5 HDR color preserved");
            const std::filesystem::path v5Out = fixture.UserDir / "v5_saved.bin";
            auto saved = repo.Save(v5Out, v5Loaded.Value());
            Expect(saved.HasValue(), "v5-loaded catalog saves as v6");
            if (saved.HasValue())
            {
                Expect(GetU16(ReadAllBytes(v5Out), 4) == 6, "v5 saved output is version 6");
                auto v6Again = repo.Load(v5Out);
                Expect(v6Again.HasValue() && PersistedCatalogEquals(v5Loaded.Value(), v6Again.Value()),
                    "v5 fixture -> v6 Save -> Load preserves persisted fields (ReadOnly metadata round-trips to new file)");
            }
        }

        std::vector<FixtureStar> starsV6 = {
            FixtureStar{0, 0.0F, 255, 1, 1.0F, 0.0F, 0.0F, 1.5F, 1.0F, 0.8F, 0.7F, 6000.0F},
            FixtureStar{0, 9.0F, 3, 0, 0.0F, 1.0F, 0.0F, 2.5F, 0.8F, 0.9F, 1.0F, 7000.0F}};
        auto v6Bytes = BuildStrcBytes(6, 4, EulerDegrees{5.0F, 6.0F, 7.0F}, "V6 Proc", "", 12345, params, starsV6);
        const std::filesystem::path v6Path = fixture.UserDir / "v6proc.bin";
        Expect(fixture.WriteViaWriter(v6Path, v6Bytes), "v6 procedural fixture written");
        auto v6Loaded = repo.Load(v6Path);
        Expect(v6Loaded.HasValue(), "v6 procedural catalog loads");
        if (v6Loaded.HasValue())
        {
            Expect(v6Loaded.Value().Metadata.Origin == CatalogOrigin::Procedural, "v6 IsProcedural flag decodes Origin Procedural");
            Expect(v6Loaded.Value().Stars[0].Id.Value == (std::uint64_t{1} << 63), "First zero-HIP ID gets bit63|0");
            Expect(v6Loaded.Value().Stars[1].Id.Value == ((std::uint64_t{1} << 63) | 1ULL), "Second zero-HIP ID gets bit63|1");
            const std::filesystem::path v6Out = fixture.UserDir / "v6proc_saved.bin";
            auto saved = repo.Save(v6Out, v6Loaded.Value());
            Expect(saved.HasValue(), "v6 procedural catalog saves");
            if (saved.HasValue())
            {
                auto v6Again = repo.Load(v6Out);
                Expect(v6Again.HasValue() && PersistedCatalogEquals(v6Loaded.Value(), v6Again.Value()),
                    "v6 zero-HIP IDs, order, and metadata round-trip identically");
            }
        }
    }

    void CaseLossyStrcSemantics()
    {
        RepoFixture fixture;
        StrcCatalogRepository repo = fixture.Repo();

        Catalog catalog = MakeSampleCatalog(CatalogOrigin::Procedural);
        catalog.Metadata.SourceName = "Custom Source";
        catalog.Metadata.SourceVersion = "v9.9";
        catalog.Metadata.DataLicense = "Custom License";
        catalog.Stars[0].Id = SourceRecordId{CatalogOrigin::Procedural, (std::uint64_t{1} << 63) | 0ULL};

        const std::filesystem::path path = fixture.UserDir / "lossy.bin";
        auto saved = repo.Save(path, catalog);
        Expect(saved.HasValue(), "Save catalog with lossy-only fields succeeds");
        auto loaded = repo.Load(path);
        Expect(loaded.HasValue(), "Reload lossy-field catalog succeeds");
        if (loaded.HasValue())
        {
            Expect(loaded.Value().Id == CatalogId{0, 0}, "Runtime CatalogId resets to {0,0} on STRC load");
            Expect(loaded.Value().Metadata.SourceName.empty() && loaded.Value().Metadata.SourceVersion.empty() &&
                   loaded.Value().Metadata.DataLicense.empty(), "SourceName/SourceVersion/DataLicense intentionally not persisted");
            Expect(loaded.Value().Metadata.Rotation == catalog.Metadata.Rotation &&
                   loaded.Value().Metadata.GenerationParams == catalog.Metadata.GenerationParams &&
                   loaded.Value().Metadata.GenerationSeed == catalog.Metadata.GenerationSeed &&
                   loaded.Value().Metadata.CreatedUtc == catalog.Metadata.CreatedUtc, "Persisted metadata fields match input");
            Expect(loaded.Value().Stars[0].Id.Value == ((std::uint64_t{1} << 63) | 0ULL), "Zero-HIP marker star 0 ID round-trips");
        }

        for (CatalogOrigin origin : {CatalogOrigin::Legacy, CatalogOrigin::Synthetic})
        {
            Catalog originCatalog = MakeSampleCatalog(origin);
            const std::filesystem::path originPath = fixture.UserDir / ("origin_" + std::to_string(static_cast<int>(origin)) + ".bin");
            auto originSaved = repo.Save(originPath, originCatalog);
            Expect(originSaved.HasValue(), "Save Legacy/Synthetic origin succeeds");
            auto originLoaded = repo.Load(originPath);
            Expect(originLoaded.HasValue() && originLoaded.Value().Metadata.Origin == CatalogOrigin::Hyg,
                "Legacy/Synthetic origin intentionally reloads as Hyg");
        }
    }

    void CaseMalformedAndUnsupportedRejected()
    {
        RepoFixture fixture;
        StrcCatalogRepository repo = fixture.Repo();
        int counter = 0;
        auto nextPath = [&](const char* tag)
        {
            return fixture.UserDir / (std::string(tag) + "_" + std::to_string(++counter) + ".bin");
        };

        const std::vector<FixtureStar> validStars = {FixtureStar{}};
        const std::array<float, 8> params{};
        auto base = [&]() { return BuildStrcBytes(6, 0, EulerDegrees{}, "Ok", "", 1, params, validStars); };

        ExpectInvalidLoad(repo, fixture.Writer, nextPath("short"), std::vector<std::byte>(100, std::byte{0}), "file_size");
        auto badMagic = base();
        badMagic[0] = std::byte{'X'};
        ExpectInvalidLoad(repo, fixture.Writer, nextPath("magic"), badMagic, "magic");
        auto v3 = base();
        PutU16(v3, 4, 3);
        ExpectInvalidLoad(repo, fixture.Writer, nextPath("v3"), v3, "version");
        auto v7 = base();
        PutU16(v7, 4, 7);
        ExpectInvalidLoad(repo, fixture.Writer, nextPath("v7"), v7, "version");

        auto badV5Flags = BuildStrcBytes(5, 4, EulerDegrees{}, "F", "", 1, params, validStars);
        ExpectInvalidLoad(repo, fixture.Writer, nextPath("v5mask"), badV5Flags, "header.flags");
        auto badV6Flags = BuildStrcBytes(6, 8, EulerDegrees{}, "F", "", 1, params, validStars);
        ExpectInvalidLoad(repo, fixture.Writer, nextPath("v6mask"), badV6Flags, "header.flags");

        auto negCount = base();
        PutI32(negCount, 8, -1);
        ExpectInvalidLoad(repo, fixture.Writer, nextPath("negcount"), negCount, "star_count");
        auto negHero = base();
        PutI32(negHero, 12, -1);
        ExpectInvalidLoad(repo, fixture.Writer, nextPath("neghero"), negHero, "hero_count");
        auto heroMismatch = base();
        PutI32(heroMismatch, 12, 1);
        ExpectInvalidLoad(repo, fixture.Writer, nextPath("heromismatch"), heroMismatch, "hero_count");
        auto shortData = base();
        shortData.pop_back();
        ExpectInvalidLoad(repo, fixture.Writer, nextPath("shortdata"), shortData, "file_size");
        auto trailing = base();
        trailing.push_back(std::byte{0});
        ExpectInvalidLoad(repo, fixture.Writer, nextPath("trailing"), trailing, "file_size");

        auto nanParam = base();
        PutF32(nanParam, 20 + 12, std::numeric_limits<float>::quiet_NaN());
        ExpectInvalidLoad(repo, fixture.Writer, nextPath("nanparam"), nanParam, "header.gen_params");
        auto badRot = base();
        PutF32(badRot, 52, -0.5F);
        ExpectInvalidLoad(repo, fixture.Writer, nextPath("badrot"), badRot, "header.rotation");
        auto badRot2 = base();
        PutF32(badRot2, 56, 360.5F);
        ExpectInvalidLoad(repo, fixture.Writer, nextPath("badrot2"), badRot2, "header.rotation");
        auto badUtf8 = base();
        badUtf8[64] = static_cast<std::byte>(0xFF);
        ExpectInvalidLoad(repo, fixture.Writer, nextPath("badutf8"), badUtf8, "header.display_name");
        auto badDateUtf8 = base();
        badDateUtf8[128] = static_cast<std::byte>(0xC0);
        badDateUtf8[129] = static_cast<std::byte>(0xAF);
        ExpectInvalidLoad(repo, fixture.Writer, nextPath("baddate"), badDateUtf8, "header.date");

        const std::size_t rec = 256;
        auto badDist = base();
        PutF32(badDist, rec + 4, -5.0F);
        ExpectInvalidLoad(repo, fixture.Writer, nextPath("negdist"), badDist, "stars[0].distance_pc");
        auto infDist = base();
        PutF32(infDist, rec + 4, std::numeric_limits<float>::infinity());
        ExpectInvalidLoad(repo, fixture.Writer, nextPath("infdist"), infDist, "stars[0].distance_pc");
        auto badSpec = base();
        PutI32(badSpec, rec + 8, 8);
        ExpectInvalidLoad(repo, fixture.Writer, nextPath("spec8"), badSpec, "stars[0].spectral_type");
        auto badFlags = base();
        PutU32(badFlags, rec + 12, 2u);
        ExpectInvalidLoad(repo, fixture.Writer, nextPath("starflags"), badFlags, "stars[0].flags");
        auto nonUnit = base();
        PutF32(nonUnit, rec + 16, 2.0F);
        ExpectInvalidLoad(repo, fixture.Writer, nextPath("nonunit"), nonUnit, "stars[0].direction");
        auto nanMag = base();
        PutF32(nanMag, rec + 28, std::numeric_limits<float>::quiet_NaN());
        ExpectInvalidLoad(repo, fixture.Writer, nextPath("nanmag"), nanMag, "stars[0].apparent_magnitude");
        auto negColor = base();
        PutF32(negColor, rec + 32, -0.01F);
        ExpectInvalidLoad(repo, fixture.Writer, nextPath("negcolor"), negColor, "stars[0].color");
        auto zeroTemp = base();
        PutF32(zeroTemp, rec + 44, 0.0F);
        ExpectInvalidLoad(repo, fixture.Writer, nextPath("zerotemp"), zeroTemp, "stars[0].temperature_k");

        std::vector<FixtureStar> duplicateHip = {FixtureStar{500, 10.0F}, FixtureStar{500, 20.0F, 3}};
        auto dupBytes = BuildStrcBytes(6, 0, EulerDegrees{}, "Dup", "", 1, params, duplicateHip);
        ExpectInvalidLoad(repo, fixture.Writer, nextPath("dupid"), dupBytes, "stars[1].id");

        auto missing = repo.Load(fixture.UserDir / "does_not_exist.bin");
        Expect(missing.HasError() && missing.Error().Code == ErrorCode::NotFound && missing.Error().Path.has_value(),
            "Missing file Load returns NotFound with Path");
        auto dirLoad = repo.Load(fixture.UserDir);
        Expect(dirLoad.HasError() && dirLoad.Error().Code == ErrorCode::Unknown, "Directory path Load returns Unknown read error");
        auto outsideLoad = repo.Load(fixture.OutsideDir / "x.bin");
        Expect(outsideLoad.HasError() && outsideLoad.Error().Code == ErrorCode::OutsideRoot, "Outside-root Load returns OutsideRoot");
        Expect(fixture.OutsideDir.filename() == "outside", "Outside directory untouched by refused loads");
    }

    void CaseEnumerationAndDeletePolicy()
    {
        RepoFixture fixture;
        StrcCatalogRepository repo = fixture.Repo();

        auto catalogB = MakeSampleCatalog();
        catalogB.Metadata.DisplayName = "Bravo";
        auto catalogA = MakeSampleCatalog();
        catalogA.Metadata.DisplayName = "Alpha";
        Expect(repo.Save(fixture.UserDir / "b.bin", catalogB).HasValue(), "Saved b.bin");
        Expect(repo.Save(fixture.UserDir / "a.bin", catalogA).HasValue(), "Saved a.bin");

        const auto validBytes = ReadAllBytes(fixture.UserDir / "a.bin");
        Expect(fixture.WriteViaWriter(fixture.UserDir / "broken.bin", std::vector<std::byte>(300, std::byte{0x11})), "Wrote broken.bin");
        Expect(fixture.WriteViaWriter(fixture.UserDir / "ignored.txt", validBytes), "Wrote ignored.txt");
        std::filesystem::create_directories(fixture.UserDir / "subdir.bin");
        std::filesystem::create_directories(fixture.UserDir / "nested");
        Expect(fixture.WriteViaWriter(fixture.UserDir / "nested" / "inner.bin", validBytes), "Wrote nested/inner.bin");

        auto enumerated = repo.Enumerate(fixture.UserDir);
        Expect(enumerated.HasValue(), "Enumerate user directory succeeds");
        if (enumerated.HasValue())
        {
            Expect(enumerated.Value().size() == 2u, "Enumerate returns only valid top-level .bin files");
            if (enumerated.Value().size() == 2u)
            {
                Expect(enumerated.Value()[0].Path.filename() == L"a.bin" && enumerated.Value()[1].Path.filename() == L"b.bin",
                    "Enumerate entries sorted by path");
                Expect(enumerated.Value()[0].Metadata.DisplayName == "Alpha" &&
                       enumerated.Value()[1].Metadata.DisplayName == "Bravo", "Enumerate entries carry decoded Metadata");
            }
        }

        const std::filesystem::path emptyDir = fixture.UserDir / "empty";
        std::filesystem::create_directories(emptyDir);
        auto emptyEnum = repo.Enumerate(emptyDir);
        Expect(emptyEnum.HasValue() && emptyEnum.Value().empty(), "Enumerate empty directory returns empty list");
        auto missingEnum = repo.Enumerate(fixture.UserDir / "missing_folder");
        Expect(missingEnum.HasError() && missingEnum.Error().Code == ErrorCode::NotFound, "Enumerate missing folder returns NotFound");
        auto fileEnum = repo.Enumerate(fixture.UserDir / "a.bin");
        Expect(fileEnum.HasError() && fileEnum.Error().Code == ErrorCode::NotDirectory, "Enumerate file path returns NotDirectory");
        auto outsideEnum = repo.Enumerate(fixture.OutsideDir);
        Expect(outsideEnum.HasError() && outsideEnum.Error().Code == ErrorCode::OutsideRoot, "Enumerate outside-root returns OutsideRoot");

        const auto bytesBeforeFailedDeletes = ReadAllBytes(fixture.UserDir / "a.bin");
        auto deleteDir = repo.Delete(fixture.UserDir);
        Expect(deleteDir.HasError(), "Delete on user root directory is refused");
        auto deleteDir2 = repo.Delete(fixture.UserDir / "nested");
        Expect(deleteDir2.HasError(), "Delete on subdirectory is refused");
        auto deleteMissing = repo.Delete(fixture.UserDir / "missing.bin");
        Expect(deleteMissing.HasError(), "Delete missing file returns error");
        auto deleteOutside = repo.Delete(fixture.OutsideDir);
        Expect(deleteOutside.HasError(), "Delete outside root is refused");
        auto deleteBuiltInDir = repo.Delete(fixture.BuiltInDir);
        Expect(deleteBuiltInDir.HasError(), "Delete BuiltIn root is refused");
        Expect(ReadAllBytes(fixture.UserDir / "a.bin") == bytesBeforeFailedDeletes, "a.bin unchanged after refused deletes");

        auto deleted = repo.Delete(fixture.UserDir / "b.bin");
        Expect(deleted.HasValue(), "Delete eligible user catalog succeeds");
        Expect(!fixture.FileSystem.Exists(fixture.UserDir / "b.bin"), "Deleted file no longer exists");
        auto afterDelete = repo.Enumerate(fixture.UserDir);
        Expect(afterDelete.HasValue() && afterDelete.Value().size() == 1u, "Enumerate reflects deletion");
        auto deleteAgain = repo.Delete(fixture.UserDir / "b.bin");
        Expect(deleteAgain.HasError(), "Second Delete of same file fails");
    }

    struct FaultState
    {
        bool FailCreate = false;
        bool FailWrite = false;
        bool FailFlush = false;
        bool FailMove = false;
    };

    FaultState g_faults;

    HANDLE WINAPI FaultCreateFileW(
        LPCWSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security,
        DWORD disposition, DWORD flags, HANDLE templateFile)
    {
        if (g_faults.FailCreate && disposition == CREATE_NEW)
        {
            ::SetLastError(ERROR_ACCESS_DENIED);
            return INVALID_HANDLE_VALUE;
        }
        return ::CreateFileW(name, access, share, security, disposition, flags, templateFile);
    }

    BOOL WINAPI FaultWriteFile(HANDLE file, LPCVOID buffer, DWORD toWrite, LPDWORD written, LPOVERLAPPED overlapped)
    {
        if (g_faults.FailWrite)
        {
            ::SetLastError(ERROR_DISK_FULL);
            return FALSE;
        }
        return ::WriteFile(file, buffer, toWrite, written, overlapped);
    }

    BOOL WINAPI FaultFlushFileBuffers(HANDLE file)
    {
        if (g_faults.FailFlush)
        {
            ::SetLastError(ERROR_IO_DEVICE);
            return FALSE;
        }
        return ::FlushFileBuffers(file);
    }

    BOOL WINAPI FaultMoveFileExW(LPCWSTR from, LPCWSTR to, DWORD flags)
    {
        if (g_faults.FailMove)
        {
            ::SetLastError(ERROR_SHARING_VIOLATION);
            return FALSE;
        }
        return ::MoveFileExW(from, to, flags);
    }

    void CaseSaveRefusalAndBytePreservation()
    {
        RepoFixture fixture;
        StrcCatalogRepository repo = fixture.Repo();

        Catalog initial = MakeSampleCatalog();
        const std::filesystem::path target = fixture.UserDir / "target.bin";
        Expect(repo.Save(target, initial, false).HasValue(), "Initial non-overwrite save succeeds");
        const std::vector<std::byte> originalBytes = ReadAllBytes(target);
        const std::size_t entriesBefore = DirectoryEntryCount(fixture.UserDir);

        auto overwriteFalse = repo.Save(target, MakeSampleCatalog(CatalogOrigin::Hyg), false);
        Expect(overwriteFalse.HasError() && overwriteFalse.Error().Code == ErrorCode::OverwriteRefused,
            "Save overwrite=false refuses existing target with OverwriteRefused");
        Expect(ReadAllBytes(target) == originalBytes, "overwrite=false refusal preserves original bytes");

        auto defaultOverwrite = repo.Save(target, initial);
        Expect(defaultOverwrite.HasValue() && defaultOverwrite.Value().Overwritten, "Default Save overwrite argument is true");
        Expect(ReadAllBytes(target) == originalBytes, "Re-saving identical model yields identical STRC bytes");

        std::vector<Catalog> invalidCatalogs;
        Catalog badHero = initial;
        badHero.Metadata.HeroCount = 0;
        invalidCatalogs.push_back(badHero);
        Catalog badTemp = initial;
        badTemp.Stars[1].TemperatureK = 0.0F;
        invalidCatalogs.push_back(badTemp);
        Catalog longName = initial;
        longName.Metadata.DisplayName = std::string(64, 'A');
        invalidCatalogs.push_back(longName);
        Catalog dupId = initial;
        dupId.Stars[1].Id.Value = dupId.Stars[0].Id.Value;
        invalidCatalogs.push_back(dupId);
        Catalog nulDate = initial;
        nulDate.Metadata.CreatedUtc = std::string("2026\0bad", 8);
        invalidCatalogs.push_back(nulDate);
        Catalog negDist = initial;
        negDist.Stars[0].DistancePc = -1.0F;
        invalidCatalogs.push_back(negDist);

        for (std::size_t i = 0; i < invalidCatalogs.size(); ++i)
        {
            auto refused = repo.Save(target, invalidCatalogs[i], true);
            Expect(refused.HasError() && refused.Error().Code == ErrorCode::InvalidArgument,
                "Invalid model Save fails with InvalidArgument (" + std::to_string(i) + ")");
            if (refused.HasError())
            {
                Expect(refused.Error().Field.has_value() && refused.Error().Path.has_value(), "Invalid model Save error carries Field and Path");
            }
            Expect(ReadAllBytes(target) == originalBytes, "Invalid model Save preserves original target bytes (" + std::to_string(i) + ")");
            Expect(TempFileCount(fixture.UserDir) == 0u, "Invalid model Save leaves no temp files");
        }

        auto outsideSave = repo.Save(fixture.OutsideDir / "outside.bin", initial);
        Expect(outsideSave.HasError() && outsideSave.Error().Code == ErrorCode::OutsideRoot, "Save outside approved roots refused");
        Expect(!fixture.FileSystem.Exists(fixture.OutsideDir / "outside.bin"), "Outside-root Save created no file");

        const std::filesystem::path builtInTarget = fixture.BuiltInDir / "builtin_nonflag.bin";
        const auto validBytes = ReadAllBytes(target);
        Expect(WriteRawBytes(builtInTarget, validBytes), "Prepared non-flagged file inside BuiltIn root via fixture setup");
        auto builtInDelete = repo.Delete(builtInTarget);
        Expect(builtInDelete.HasError() && builtInDelete.Error().Code == ErrorCode::ReadOnlyRoot,
            "BuiltIn root Delete refused even without STRC ReadOnly header flag");
        auto builtInOverwrite = repo.Save(builtInTarget, MakeSampleCatalog(CatalogOrigin::Hyg), true);
        Expect(builtInOverwrite.HasError() && builtInOverwrite.Error().Code == ErrorCode::ReadOnlyRoot,
            "BuiltIn root overwrite Save refused with ReadOnlyRoot");
        Expect(ReadAllBytes(builtInTarget) == validBytes, "BuiltIn target bytes preserved");

        // Replaced corrupt (non-ReadOnly) target is allowed via atomic overwrite.
        const std::filesystem::path corruptTarget = fixture.UserDir / "corrupt.bin";
        Expect(fixture.WriteViaWriter(corruptTarget, std::vector<std::byte>(64, std::byte{0x7F})), "Wrote corrupt target");
        auto replaceCorrupt = repo.Save(corruptTarget, initial, true);
        Expect(replaceCorrupt.HasValue(), "Save overwrite=true replaces corrupt non-protected file");
        auto reloadedAfterReplace = repo.Load(corruptTarget);
        Expect(reloadedAfterReplace.HasValue() && PersistedCatalogEquals(initial, reloadedAfterReplace.Value()),
            "Replaced corrupt target now loads expected catalog");

        AtomicFileOps ops;
        ops.CreateFileW = &FaultCreateFileW;
        ops.WriteFile = &FaultWriteFile;
        ops.FlushFileBuffers = &FaultFlushFileBuffers;
        ops.MoveFileExW = &FaultMoveFileExW;
        AtomicFileWriter faultWriter(fixture.Roots, ops);
        StrcCatalogRepository faultRepo(fixture.FileSystem, faultWriter);

        const std::vector<std::byte> faultBaseline = ReadAllBytes(target);

        auto runFault = [&](bool FaultState::*member, ErrorCode expectedCode, const char* label)
        {
            g_faults = FaultState{};
            g_faults.*member = true;
            Catalog modified = initial;
            modified.Metadata.DisplayName = "ChangedName";
            auto result = faultRepo.Save(target, modified, true);
            g_faults = FaultState{};
            Expect(result.HasError() && result.Error().Code == expectedCode, std::string("Fault Save fails with expected code: ") + label);
            Expect(ReadAllBytes(target) == faultBaseline, std::string("Fault Save preserves original bytes: ") + label);
            Expect(TempFileCount(fixture.UserDir) == 0u, std::string("Fault Save cleans temp files: ") + label);
            Expect(DirectoryEntryCount(fixture.UserDir) >= entriesBefore, std::string("No unexpected entries removed: ") + label);
        };

        runFault(&FaultState::FailCreate, ErrorCode::TempCreateFailed, "failed temp create");
        runFault(&FaultState::FailWrite, ErrorCode::WriteFailed, "failed write");
        runFault(&FaultState::FailFlush, ErrorCode::FlushFailed, "failed flush");
        runFault(&FaultState::FailMove, ErrorCode::ReplaceFailed, "failed replace");

        auto nonAsciiLoad = repo.Load(target);
        Expect(nonAsciiLoad.HasValue(), "Final target still loads cleanly after all fault-injected saves");
    }
}

int main()
{
    RunCase("interface_contract_signatures", &CaseInterfaceContract);
    RunCase("realsky_109400_492_pin_and_protection", &CaseRealSkyLoadAndProtection);
    RunCase("v4_v5_v6_roundtrip_and_metadata", &CaseV4V5V6RoundTrip);
    RunCase("lossy_strc_fields_and_origin_rules", &CaseLossyStrcSemantics);
    RunCase("malformed_and_unsupported_rejected", &CaseMalformedAndUnsupportedRejected);
    RunCase("enumeration_and_deletion_policy", &CaseEnumerationAndDeletePolicy);
    RunCase("save_refusal_and_original_byte_preservation", &CaseSaveRefusalAndBytePreservation);

    std::cout << "SUMMARY: cases " << g_casesPassed << "/" << g_casesRun
              << " checks " << (g_checks - g_failures) << "/" << g_checks
              << " failures " << g_failures << '\n';
    return g_failures == 0 ? 0 : 1;
}
